#!/usr/bin/env bash
# va_qemu.sh — tester la version framebuffer (BUILDROOT / PI_FB) sans le Pi :
# l'image Buildroot complète (noyau, DTB, rootfs, lanceur) démarre sous
# `qemu-system-arm -M raspi0`, où le pilote bcm2708_fb du noyau enregistre un
# framebuffer 320x240 16 bpp RGB565 identique à celui du Pi. Le binaire du
# jour est injecté dans une COPIE du rootfs (jamais dans output/images), et
# l'écran émulé se capture par le moniteur QEMU sans afficher de fenêtre.
#
#   va_qemu.sh play [--stats]        — POUR TESTER À LA MAIN : build (flags de prod, ou stats), vérifie que le
#                                      binaire est à jour par rapport aux sources des deux dépôts, image, puis
#                                      QEMU avec fenêtre en arrière-plan (console série → build.qemu/serial.log)
#   va_qemu.sh stop                  — arrête le QEMU lancé par `play`
#   va_qemu.sh build [--stats]       — cross-compile (toolchain Buildroot) dans build.qemu/app ; --stats = DRZENGINE_FRAME_STATS=ON
#   va_qemu.sh check-binary          — le binaire de build.qemu/app est-il plus récent que toutes les sources ? + état git des deux dépôts
#   va_qemu.sh image [binaire]       — prépare build.qemu/rootfs.img avec ce binaire (défaut : celui de `build`)
#   va_qemu.sh headless [sec] [n]    — boot sans fenêtre pendant `sec` s (60), `n` captures PNG (2) à la fin, console dans build.qemu/serial.log
#   va_qemu.sh run                   — boot avec fenêtre (WSLg) et console série sur le terminal ; Ctrl-A X pour quitter
#   va_qemu.sh all [sec] [n]         — build --stats + image + headless (validation automatique avec captures)
#
# Ce que ça vaut : un test FONCTIONNEL (l'image s'affiche-t-elle, l'app
# vit-elle, quelle disposition de framebuffer a été choisie). Aucune valeur
# de performance : c'est de l'émulation TCG avec horloge -icount, les ms de
# la ligne `drzengine frame stats` n'ont pas de sens absolu.
#
# Particularités connues de QEMU raspi0 (toutes gérées ici) :
#   - pas de firmware, donc config.txt est ignoré : la taille du fb passe par
#     bcm2708_fb.fbwidth/fbheight/fbdepth sur la ligne de commande noyau ;
#   - le pilote bcm2835-power lit des registres ASB non émulés et plante le
#     noyau à 1,9 s : initcall_blacklist=bcm2835_power_driver_init ;
#   - la PL011 est enregistrée ttyAMA1 (l'alias serial0 est le mini-UART, qui
#     ne s'initialise pas) : console=ttyAMA1 ;
#   - sans -icount, le system timer émulé perd un tick au premier décrochage
#     de l'hôte et l'invité s'endort pour toujours dans cpu_v6_do_idle
#     (observé avec l'ancien binaire comme avec le nouveau) : -icount shift=auto ;
#   - l'image SD doit avoir une taille en puissance de 2 : rootfs.ext2 fait
#     128 MiB et sert directement de carte non partitionnée (root=/dev/mmcblk0).
set -euo pipefail

VA_REPO="${VA_REPO:-$HOME/dev/vanassistant}"
BR_ROOT="${BR_ROOT:-$HOME/sdk/buildroot}"
BR_IMAGES="${BR_IMAGES:-$BR_ROOT/output/images}"
BR_TOOLCHAINFILE="${BR_TOOLCHAINFILE:-$BR_ROOT/output/host/share/buildroot/toolchainfile.cmake}"
QEMU_DIR="${QEMU_DIR:-$VA_REPO/build.qemu}"
QEMU_APP_DIR="$QEMU_DIR/app"
QEMU_ROOTFS="$QEMU_DIR/rootfs.img"
QEMU_BIN="${QEMU_BIN:-qemu-system-arm}"
KERNEL="$BR_IMAGES/zImage"
DTB="$BR_IMAGES/bcm2708-rpi-zero-w.dtb"
APPEND="console=ttyAMA1,115200 root=/dev/mmcblk0 rootwait rw loglevel=4 initcall_blacklist=bcm2835_power_driver_init bcm2708_fb.fbwidth=320 bcm2708_fb.fbheight=240 bcm2708_fb.fbdepth=16"

log()  { printf '\033[1;36m▸\033[0m %s\n' "$*" >&2; }
warn() { printf '\033[1;33m⚠\033[0m %s\n' "$*" >&2; }
err()  { printf '\033[1;31m✖\033[0m %s\n' "$*" >&2; exit 1; }
ok()   { printf '\033[1;32m✓\033[0m %s\n' "$*" >&2; }
require_file() { [ -e "$1" ] || err "chemin introuvable : $1"; }
nproc_safe() { command -v nproc >/dev/null 2>&1 && nproc || echo 4; }

# Arguments communs (tableau : la ligne de commande noyau contient des espaces).
QEMU_ARGS=()
set_qemu_args() {
    QEMU_ARGS=(-M raspi0 -kernel "$KERNEL" -dtb "$DTB"
               -drive "file=$QEMU_ROOTFS,format=raw,if=sd" -append "$APPEND"
               -icount shift=auto,sleep=on -no-reboot)
}

cmd_check() {
    command -v "$QEMU_BIN" >/dev/null 2>&1 || err "$QEMU_BIN absent (apt install qemu-system-arm)"
    "$QEMU_BIN" -M help | grep -q '^raspi0 ' || err "cette version de QEMU n'a pas la machine raspi0"
    command -v debugfs >/dev/null 2>&1 || err "debugfs absent (e2fsprogs)"
    require_file "$KERNEL"; require_file "$DTB"; require_file "$BR_IMAGES/rootfs.ext2"
}

cmd_build() {
    require_file "$BR_TOOLCHAINFILE"
    local stats=OFF
    [ "${1:-}" = "--stats" ] && stats=ON
    log "Cross-compile BUILDROOT (DRZENGINE_FRAME_STATS=$stats) dans $QEMU_APP_DIR…"
    # VA_BUILDROOT_COPY_TO_OVERLAY=OFF : la plateforme BUILDROOT copie sinon
    # le binaire dans l'overlay Buildroot après chaque build, et ce binaire de
    # test (code peut-être non commité) n'a rien à y faire.
    cmake -S "$VA_REPO" -B "$QEMU_APP_DIR" -DPLATFORM=BUILDROOT \
          -DCMAKE_TOOLCHAIN_FILE="$BR_TOOLCHAINFILE" -DDRZENGINE_FRAME_STATS=$stats \
          -DVA_BUILDROOT_COPY_TO_OVERLAY=OFF >/dev/null
    local out
    out=$(cmake --build "$QEMU_APP_DIR" -j"$(nproc_safe)" 2>&1) || { echo "$out" | grep -E "error|Error" >&2; err "compilation échouée"; }
    echo "$out" | grep -E "warning: .*(vanassistant/src|drzengine/(src|include))" | grep -v olcPixelGameEngine.h || true
    require_file "$QEMU_APP_DIR/vanassistant.buildroot"
    ok "$QEMU_APP_DIR/vanassistant.buildroot (stats $stats)"
}

# Le binaire est-il plus récent que toutes les sources (app + moteur) ? Et
# quel code est-ce : SHA + propreté git des deux dépôts.
cmd_check_binary() {
    local bin="$QEMU_APP_DIR/vanassistant.buildroot"
    require_file "$bin"
    local drz="${DRZENGINE_DIR:-$HOME/dev/drzengine}"
    local newest
    newest=$(find "$VA_REPO/src" "$VA_REPO/include" "$VA_REPO/CMakeLists.txt" \
                  "$drz/src" "$drz/include" "$drz/CMakeLists.txt" \
                  -type f \( -name '*.cpp' -o -name '*.h' -o -name '*.c' -o -name 'CMakeLists.txt' \) \
                  -printf '%T@ %p\n' 2>/dev/null | sort -n | tail -1)
    local newest_t=${newest%% *} newest_f=${newest#* }
    local bin_t; bin_t=$(stat -c %Y "$bin")
    printf '  binaire  : %s  (%s)\n' "$(date -d @"$bin_t" '+%Y-%m-%d %H:%M:%S')" "$bin"
    printf '  source la plus récente : %s  (%s)\n' "$(date -d @"${newest_t%.*}" '+%Y-%m-%d %H:%M:%S')" "$newest_f"
    for r in "$VA_REPO" "$drz"; do
        local dirty; dirty=$(git -C "$r" status --porcelain 2>/dev/null | wc -l)
        printf '  %-12s %s %s\n' "$(basename "$r")" "$(git -C "$r" rev-parse --short HEAD 2>/dev/null)" \
               "$([ "$dirty" -gt 0 ] && echo "+ $dirty fichier(s) non commité(s)" || echo "(propre)")"
    done
    if [ "$bin_t" -ge "${newest_t%.*}" ]; then ok "binaire à jour"; else err "binaire plus ancien qu'une source : relancer build"; fi
}

# Lanceur remplaçant S01a_vanassistant : l'app en arrière-plan, sa sortie sur
# la console série, et son code de sortie s'il meurt.
launcher() {
    cat <<'SH'
#! /bin/sh
echo "Launching vanassistant (qemu harness)..."
cd /opt/vanassistant
( ./vanassistant > /dev/console 2>&1; echo "vanassistant exited with status $?" > /dev/console ) &
SH
}

cmd_image() {
    cmd_check
    local bin="${1:-$QEMU_APP_DIR/vanassistant.buildroot}"
    require_file "$bin"
    mkdir -p "$QEMU_DIR"
    log "Copie de rootfs.ext2 → $QEMU_ROOTFS et injection de $bin…"
    cp "$BR_IMAGES/rootfs.ext2" "$QEMU_ROOTFS"
    launcher > "$QEMU_DIR/S01a_vanassistant"
    local dbg="debugfs -w -R"
    $dbg "rm /opt/vanassistant/vanassistant" "$QEMU_ROOTFS" >/dev/null 2>&1 || true
    $dbg "write $bin /opt/vanassistant/vanassistant" "$QEMU_ROOTFS" >/dev/null 2>&1
    $dbg "sif /opt/vanassistant/vanassistant mode 0100755" "$QEMU_ROOTFS" >/dev/null 2>&1
    $dbg "rm /etc/init.d/S01a_vanassistant" "$QEMU_ROOTFS" >/dev/null 2>&1 || true
    $dbg "write $QEMU_DIR/S01a_vanassistant /etc/init.d/S01a_vanassistant" "$QEMU_ROOTFS" >/dev/null 2>&1
    $dbg "sif /etc/init.d/S01a_vanassistant mode 0100755" "$QEMU_ROOTFS" >/dev/null 2>&1
    local size
    size=$(debugfs -R "ls -l /opt/vanassistant" "$QEMU_ROOTFS" 2>/dev/null | awk '$NF == "vanassistant" {print $6}')
    [ "${size:-0}" -eq "$(stat -c %s "$bin")" ] || err "injection ratée (taille dans l'image : ${size:-aucune})"
    ok "image prête : $QEMU_ROOTFS"
}

# PPM (screendump QEMU) → PNG, en pur Python (pas de PIL sur cette machine).
ppm2png() {
    python3 - "$1" "$2" <<'PY'
import sys, zlib, struct
d = open(sys.argv[1], 'rb').read()
parts = d.split(b'\n', 3); w, h = map(int, parts[1].split()); px = parts[3]
raw = b''.join(b'\x00' + px[y*w*3:(y+1)*w*3] for y in range(h))
def chunk(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
open(sys.argv[2], 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                              + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
PY
}

cmd_headless() {
    cmd_check; require_file "$QEMU_ROOTFS"
    local secs="${1:-60}" shots="${2:-2}"
    local mon="$QEMU_DIR/monitor.sock" log="$QEMU_DIR/serial.log"
    rm -f "$mon" "$log" "$QEMU_DIR"/shot*.ppm "$QEMU_DIR"/shot*.png
    log "Boot headless ${secs}s, ${shots} capture(s) à la fin, console → $log"
    set_qemu_args
    "$QEMU_BIN" "${QEMU_ARGS[@]}" -display none -serial "file:$log" -monitor "unix:$mon,server,nowait" >"$QEMU_DIR/qemu.err" 2>&1 &
    local pid=$!
    sleep 2
    kill -0 "$pid" 2>/dev/null || { cat "$QEMU_DIR/qemu.err" >&2; err "QEMU n'a pas démarré"; }
    sleep "$((secs - 2))"
    python3 - "$mon" "$QEMU_DIR" "$shots" <<'PY'
import socket, sys, time
mon, out, n = sys.argv[1], sys.argv[2], int(sys.argv[3])
s = socket.socket(socket.AF_UNIX); s.connect(mon); s.settimeout(2)
def drain():
    try:
        while True: s.recv(65536)
    except Exception: pass
drain()
for i in range(n):
    s.send(f'screendump {out}/shot{i}.ppm\n'.encode()); time.sleep(3); drain()
s.send(b'quit\n'); time.sleep(1); s.close()
PY
    # `quit` par le moniteur n'est pas toujours pris en compte avant la
    # fermeture du socket : rien à préserver dans l'invité, on termine.
    sleep 2; kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    for p in "$QEMU_DIR"/shot*.ppm; do [ -e "$p" ] && ppm2png "$p" "${p%.ppm}.png"; done
    echo "── console (lignes utiles) ──"
    grep -a -E "PGE Framebuffer: [0-9]|fbg_fbdevSetup: '/dev" "$log" || warn "pas de ligne d'ouverture du framebuffer : l'app n'a pas démarré ?"
    grep -a -E "exited with status|Unhandled fault|Internal error|Segmentation|not supported" "$log" || true
    grep -a "frame stats" "$log" | tail -3 || true
    echo "── FPS : $(grep -a -c 'FPS:' "$log") lignes, dernière $(grep -a 'FPS:' "$log" | tail -1 | grep -o 'FPS: [0-9]*') ──"
    if [ "$shots" -ge 2 ] && cmp -s "$QEMU_DIR/shot0.ppm" "$QEMU_DIR/shot1.ppm"; then
        warn "les deux dernières captures sont identiques : app figée ou page statique"
    fi
    ok "captures : $(ls "$QEMU_DIR"/shot*.png 2>/dev/null | tr '\n' ' ')"
}

cmd_run() {
    cmd_check; require_file "$QEMU_ROOTFS"
    log "Boot avec fenêtre ; console série sur ce terminal (Ctrl-A X pour quitter QEMU)"
    set_qemu_args
    exec "$QEMU_BIN" "${QEMU_ARGS[@]}" -display gtk -serial mon:stdio
}

# Fenêtre en arrière-plan, détachée du terminal : pour tester à la main
# pendant qu'un agent ou un autre shell garde la main.
cmd_play() {
    cmd_check
    cmd_stop >/dev/null 2>&1 || true
    cmd_build "${1:-}"
    cmd_check_binary
    cmd_image
    local log="$QEMU_DIR/serial.log"
    rm -f "$log"
    set_qemu_args
    nohup "$QEMU_BIN" "${QEMU_ARGS[@]}" -display gtk -serial "file:$log" >"$QEMU_DIR/qemu.err" 2>&1 &
    echo $! > "$QEMU_DIR/qemu.pid"
    disown
    sleep 2
    kill -0 "$(cat "$QEMU_DIR/qemu.pid")" 2>/dev/null || { cat "$QEMU_DIR/qemu.err" >&2; err "QEMU n'a pas démarré"; }
    log "QEMU lancé (pid $(cat "$QEMU_DIR/qemu.pid")), fenêtre ouverte ; l'app démarre en ~10 s"
    for _ in $(seq 1 30); do
        grep -a -q "PGE Framebuffer: [0-9]" "$log" 2>/dev/null && break
        sleep 1
    done
    grep -a -E "PGE Framebuffer: [0-9]" "$log" || warn "pas encore de ligne d'ouverture du fb dans $log"
    ok "console série : $log — arrêter : va_qemu.sh stop (ou fermer la fenêtre)"
}

cmd_stop() {
    local pidf="$QEMU_DIR/qemu.pid"
    [ -f "$pidf" ] || { warn "aucun QEMU lancé par play"; return 0; }
    local pid; pid=$(cat "$pidf")
    if kill -0 "$pid" 2>/dev/null; then kill "$pid"; sleep 1; ok "QEMU $pid arrêté"; else warn "QEMU $pid déjà terminé"; fi
    rm -f "$pidf"
}

case "${1:-}" in
    check)        cmd_check; ok "prêt" ;;
    build)        cmd_build "${2:-}" ;;
    check-binary) cmd_check_binary ;;
    image)        cmd_image "${2:-}" ;;
    headless)     cmd_headless "${2:-60}" "${3:-2}" ;;
    run)          cmd_run ;;
    play)         cmd_play "${2:-}" ;;
    stop)         cmd_stop ;;
    all)          cmd_build --stats; cmd_image; cmd_headless "${2:-60}" "${3:-2}" ;;
    *)            sed -n '2,24p' "$0"; exit 1 ;;
esac
