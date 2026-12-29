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
#                                      QEMU avec fenêtre en arrière-plan (console série → build.qemu/serial.log,
#                                      son → PulseAudio de WSLg)
#   va_qemu.sh stop                  — arrête le QEMU lancé par `play`
#   va_qemu.sh build [--stats]       — cross-compile (toolchain Buildroot) dans build.qemu/app ; --stats = DRZENGINE_FRAME_STATS=ON
#   va_qemu.sh check-binary          — le binaire de build.qemu/app est-il plus récent que toutes les sources ? + état git des deux dépôts
#   va_qemu.sh image [binaire]       — prépare build.qemu/rootfs.img avec ce binaire (défaut : celui de `build`)
#   va_qemu.sh headless [sec] [n] [touches]
#                                    — boot sans fenêtre pendant `sec` s (60), puis `touches` (noms `sendkey` du
#                                      moniteur QEMU, séparés par des espaces, ex. "1" ou "2 esc") envoyées au
#                                      clavier USB émulé, puis `n` captures PNG (2), console dans build.qemu/serial.log,
#                                      son de l'invité enregistré dans build.qemu/audio.wav (durée non silencieuse imprimée)
#   va_qemu.sh run                   — boot avec fenêtre (WSLg) et console série sur le terminal ; Ctrl-A X pour quitter
#   va_qemu.sh all [sec] [n] [touches] — build --stats + image + headless (validation automatique avec captures)
#   va_qemu.sh build-bench           — widgetbench + gfx3dbench (saveur framebuffer, BENCH_FB=ON) + fbpresentbench :
#                                      cross-compilés (toolchain Buildroot) → build.qemu/bench/bin/, les binaires à
#                                      copier sur le Pi, et en x86 → build.qemu/bench/x86bin/ (enregistrements de référence)
#   va_qemu.sh bench [frames]        — build-bench, enregistrements x86 (--dump : menu, road, park, 3D), image où le
#                                      lanceur exécute les trois bancs à la place de l'app (--verify contre ces
#                                      enregistrements), boot headless, capture de la mire de fbpresentbench à la fin
#                                      (build.qemu/bench_shot.png). Prouve que les bancs tournent sur ARM et que
#                                      l'ARM (VFPv2) rend la même image que x86 ; AUCUNE valeur de perf (TCG)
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
#     128 MiB et sert directement de carte non partitionnée (root=/dev/mmcblk0) ;
#   - le clavier : la fenêtre QEMU (ou `sendkey` du moniteur) alimente un
#     clavier USB émulé (-device usb-kbd) derrière le contrôleur DWC OTG de
#     la machine ; le pilote dwc_otg du noyau (celui du Pi, en dur) se bloque
#     à l'énumération dès qu'il utilise le FIQ, non émulé : dwc_otg.fiq_enable=0
#     dwc_otg.fiq_fsm_enable=0 dwc_otg.nak_holdoff=0. Le clavier apparaît en
#     /dev/input/event0 ~1 s APRÈS le démarrage de l'app (S01a_vanassistant
#     précède tout), d'où le rescan périodique de /dev/input dans
#     FramebufferPlatform.h ;
#   - le son : raspi0 n'émule ni le PWM ni l'audio par mailbox, la seule carte
#     possible est une carte USB émulée (-device usb-audio) derrière le même
#     contrôleur ; son pilote snd-usb-audio est en module et rien ne le charge
#     (pas de mdev), donc le lanceur injecté fait le modprobe et attend la
#     carte avant de lancer l'app (miniaudio choisit son device au démarrage,
#     sans carte il tombe sur le backend Null). Côté hôte : PulseAudio de WSLg
#     (/mnt/wslg/PulseServer) pour `play` / `run`, un fichier WAV
#     (build.qemu/audio.wav) pour `headless`, dont le script mesure la part
#     non silencieuse ;
#   - le curseur de la console virtuelle clignote sur le framebuffer :
#     vt.global_cursor_default=0, comme dans le cmdline.txt du Pi.
set -euo pipefail

VA_REPO="${VA_REPO:-$HOME/dev/vanassistant}"
BR_ROOT="${BR_ROOT:-$HOME/sdk/buildroot}"
BR_IMAGES="${BR_IMAGES:-$BR_ROOT/output/images}"
BR_TOOLCHAINFILE="${BR_TOOLCHAINFILE:-$BR_ROOT/output/host/share/buildroot/toolchainfile.cmake}"
QEMU_DIR="${QEMU_DIR:-$VA_REPO/build.qemu}"
QEMU_APP_DIR="$QEMU_DIR/app"
QEMU_BENCH_DIR="$QEMU_DIR/bench"
QEMU_ROOTFS="$QEMU_DIR/rootfs.img"
QEMU_BIN="${QEMU_BIN:-qemu-system-arm}"
KERNEL="$BR_IMAGES/zImage"
DTB="$BR_IMAGES/bcm2708-rpi-zero-w.dtb"
APPEND="console=ttyAMA1,115200 root=/dev/mmcblk0 rootwait rw loglevel=4 initcall_blacklist=bcm2835_power_driver_init bcm2708_fb.fbwidth=320 bcm2708_fb.fbheight=240 bcm2708_fb.fbdepth=16 dwc_otg.fiq_enable=0 dwc_otg.fiq_fsm_enable=0 dwc_otg.nak_holdoff=0 vt.global_cursor_default=0"

log()  { printf '\033[1;36m▸\033[0m %s\n' "$*" >&2; }
warn() { printf '\033[1;33m⚠\033[0m %s\n' "$*" >&2; }
err()  { printf '\033[1;31m✖\033[0m %s\n' "$*" >&2; exit 1; }
ok()   { printf '\033[1;32m✓\033[0m %s\n' "$*" >&2; }
require_file() { [ -e "$1" ] || err "chemin introuvable : $1"; }
nproc_safe() { command -v nproc >/dev/null 2>&1 && nproc || echo 4; }

# Arguments communs (tableau : la ligne de commande noyau contient des espaces).
# $1 : sortie audio de la carte USB émulée — pa (PulseAudio de WSLg, pour
# écouter), wav (enregistrée dans $QEMU_WAV, pour vérifier sans écouter),
# none (défaut : la carte existe, le son est jeté). La variable QEMU_AUDIO
# force la sortie quelle que soit la commande (QEMU_AUDIO=pa … headless).
QEMU_ARGS=()
QEMU_WAV="$QEMU_DIR/audio.wav"
PULSE_SOCK="${PULSE_SOCK:-/mnt/wslg/PulseServer}"
set_qemu_args() {
    local audio="${QEMU_AUDIO:-${1:-none}}" audiodev
    case "$audio" in
        pa)  if [ -S "$PULSE_SOCK" ]; then audiodev="pa,id=snd0,server=unix:$PULSE_SOCK"
             else warn "pas de serveur PulseAudio ($PULSE_SOCK) : son jeté"; audiodev="none,id=snd0"; fi ;;
        wav) rm -f "$QEMU_WAV"; audiodev="wav,id=snd0,path=$QEMU_WAV" ;;
        *)   audiodev="none,id=snd0" ;;
    esac
    QEMU_ARGS=(-M raspi0 -kernel "$KERNEL" -dtb "$DTB"
               -drive "file=$QEMU_ROOTFS,format=raw,if=sd" -append "$APPEND"
               -device usb-kbd -device usb-audio,audiodev=snd0 -audiodev "$audiodev"
               -icount shift=auto,sleep=on -no-reboot)
}

# Le WAV enregistré par `headless` : durée et part non silencieuse (le
# backend wav de QEMU écrit du s16 ; le silence de SAM y est 0).
report_wav() {
    [ -s "$QEMU_WAV" ] || { warn "aucun son enregistré ($QEMU_WAV absent ou vide)"; return 0; }
    python3 - "$QEMU_WAV" <<'PY'
import struct, sys
d = open(sys.argv[1], 'rb').read()
if d[:4] != b'RIFF' or d[8:12] != b'WAVE': sys.exit(f"pas un WAV : {sys.argv[1]}")
pos, fmt, data = 12, None, b''
while pos + 8 <= len(d):
    tag, size = d[pos:pos+4], struct.unpack('<I', d[pos+4:pos+8])[0]
    body = d[pos+8:pos+8+size]
    if tag == b'fmt ': fmt = struct.unpack('<HHIIHH', body[:16])
    elif tag == b'data': data = body
    pos += 8 + size + (size & 1)
if not fmt: sys.exit("WAV sans bloc fmt")
_, ch, rate, _, _, bits = fmt
n = len(data) // (ch * bits // 8)
loud = 0
if bits == 16 and n:
    samples = struct.unpack('<%dh' % (n * ch), data[:n * ch * 2])
    frames_per_10ms = rate * ch // 100
    for i in range(0, len(samples), frames_per_10ms):
        if max((abs(v) for v in samples[i:i + frames_per_10ms]), default=0) > 512: loud += 1
print(f"audio : {n / rate:.1f} s enregistrées ({rate} Hz, {ch} canaux, {bits} bits), {loud / 100:.1f} s non silencieuses")
PY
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
# Les deux bancs headless (tools/widget-bench, tools/gfx3d-bench) en saveur
# framebuffer : BENCH_FB=ON lie drzenginepgefb (pas de X11/GL dans le sysroot
# Buildroot), BENCH_OUTPUT_DIR évite d'écraser les binaires x86 de tools/.
# Ce sont les binaires du lot 0.2 du plan PI_FB, à copier tels quels sur le Pi.
cmd_build_bench() {
    require_file "$BR_TOOLCHAINFILE"
    local bin="$QEMU_BENCH_DIR/bin" x86="$QEMU_BENCH_DIR/x86bin" name out
    mkdir -p "$bin" "$x86"
    for name in widget-bench gfx3d-bench fb-present-bench; do
        log "Cross-compile tools/$name (BENCH_FB=ON) dans $QEMU_BENCH_DIR/$name…"
        cmake -S "$VA_REPO/tools/$name" -B "$QEMU_BENCH_DIR/$name" \
              -DCMAKE_TOOLCHAIN_FILE="$BR_TOOLCHAINFILE" -DCMAKE_BUILD_TYPE=Release \
              -DBENCH_FB=ON -DBENCH_OUTPUT_DIR="$bin" >/dev/null
        out=$(cmake --build "$QEMU_BENCH_DIR/$name" -j"$(nproc_safe)" 2>&1) || { echo "$out" | grep -E "error|Error" >&2; err "compilation de $name échouée"; }
        # La même source en x86 (saveur X11 habituelle des bancs) : c'est elle
        # qui produit les enregistrements de référence de `bench`.
        cmake -S "$VA_REPO/tools/$name" -B "$QEMU_BENCH_DIR/x86-$name" -DBENCH_OUTPUT_DIR="$x86" >/dev/null
        out=$(cmake --build "$QEMU_BENCH_DIR/x86-$name" -j"$(nproc_safe)" 2>&1) || { echo "$out" | grep -E "error|Error" >&2; err "compilation x86 de $name échouée"; }
    done
    require_file "$bin/widgetbench"; require_file "$bin/gfx3dbench"; require_file "$bin/fbpresentbench"
    require_file "$x86/widgetbench"; require_file "$x86/gfx3dbench"
    file "$bin/widgetbench" | grep -q "ARM" || warn "$bin/widgetbench n'est pas un binaire ARM ?"
    ok "ARM : $bin/{widgetbench,gfx3dbench,fbpresentbench} ($(file -b "$bin/gfx3dbench" | cut -d, -f1-2)) ; x86 : $x86/"
}

# Lanceur de remplacement : les bancs à la place de l'app, page par page avec
# --verify contre l'enregistrement x86 de la même page (sauf `assistant`, non
# reproductible : std::random_device dans Scout.h), résultats sur la console
# série, un marqueur de fin par passe que cmd_bench attend (6 au total) ;
# fbpresentbench en dernier, avec --hold : sa mire reste 8 s à l'écran, le
# temps de la capture (sa passe `flip` réalloue le fb et laisse l'écran noir).
bench_launcher() {
    local frames="$1"
    cat <<SH
#! /bin/sh
echo "Launching benches (qemu harness, $frames frames/page)..."
cd /opt/vanassistant
(
  for p in menu road park; do
    ./widgetbench --page \$p --frames $frames --warmup 5 --no-breakdown --verify ref_\$p.img > /dev/console 2>&1
    echo "widgetbench \$p exited with status \$?" > /dev/console
  done
  ./widgetbench --page assistant --frames $frames --warmup 5 --no-breakdown > /dev/console 2>&1
  echo "widgetbench assistant exited with status \$?" > /dev/console
  ./gfx3dbench J7_body.obj --frames $frames --warmup 5 --verify ref_3d.img > /dev/console 2>&1
  echo "gfx3dbench exited with status \$?" > /dev/console
  ./fbpresentbench --frames $frames --warmup 5 --hold 8 > /dev/console 2>&1
  echo "fbpresentbench exited with status \$?" > /dev/console
) &
SH
}

cmd_bench() {
    cmd_check
    local frames="${1:-30}" log="$QEMU_DIR/serial.log" mon="$QEMU_DIR/monitor.sock" x86="$QEMU_BENCH_DIR/x86bin" p
    cmd_build_bench
    log "Enregistrements de référence x86 ($frames frames)…"
    for p in menu road park; do
        "$x86/widgetbench" --page "$p" --frames "$frames" --warmup 5 --no-breakdown --dump "$QEMU_BENCH_DIR/ref_$p.img" >/dev/null 2>&1 \
            || err "widgetbench x86 --dump $p a échoué"
    done
    "$x86/gfx3dbench" "$VA_REPO/models/J7_body.obj" --frames "$frames" --warmup 5 --dump "$QEMU_BENCH_DIR/ref_3d.img" >/dev/null 2>&1 \
        || err "gfx3dbench x86 --dump a échoué"
    log "Copie de rootfs.ext2 → $QEMU_ROOTFS et injection des bancs et des références…"
    cp "$BR_IMAGES/rootfs.ext2" "$QEMU_ROOTFS"
    bench_launcher "$frames" > "$QEMU_DIR/S01a_bench"
    inject "$QEMU_BENCH_DIR/bin/widgetbench" /opt/vanassistant/widgetbench 0100755
    inject "$QEMU_BENCH_DIR/bin/gfx3dbench"  /opt/vanassistant/gfx3dbench  0100755
    inject "$QEMU_BENCH_DIR/bin/fbpresentbench" /opt/vanassistant/fbpresentbench 0100755
    inject "$VA_REPO/models/J7_body.obj"     /opt/vanassistant/J7_body.obj 0100644
    for p in menu road park 3d; do inject "$QEMU_BENCH_DIR/ref_$p.img" "/opt/vanassistant/ref_$p.img" 0100644; done
    inject "$QEMU_DIR/S01a_bench"            /etc/init.d/S01a_vanassistant 0100755
    rm -f "$mon" "$log" "$QEMU_DIR/bench_shot.ppm" "$QEMU_DIR/bench_shot.png"
    log "Boot headless, bancs à $frames frames/page avec --verify (sous TCG : plusieurs minutes possibles)…"
    set_qemu_args
    "$QEMU_BIN" "${QEMU_ARGS[@]}" -display none -serial "file:$log" -monitor "unix:$mon,server,nowait" >"$QEMU_DIR/qemu.err" 2>&1 &
    local pid=$! i
    sleep 2
    kill -0 "$pid" 2>/dev/null || { cat "$QEMU_DIR/qemu.err" >&2; err "QEMU n'a pas démarré"; }
    local shot=0
    for i in $(seq 1 900); do
        if [ "$shot" = 0 ] && grep -a -q "hold: test card on screen" "$log" 2>/dev/null; then
            # La mire de fbpresentbench est à l'écran pour 8 s : capture.
            python3 - "$mon" "$QEMU_DIR/bench_shot.ppm" <<'PY'
import socket, sys, time
s = socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); s.settimeout(2)
try:
    while True: s.recv(65536)
except Exception: pass
s.send(f'screendump {sys.argv[2]}\n'.encode()); time.sleep(2); s.close()
PY
            shot=1
        fi
        [ "$(grep -a -c "exited with status" "$log" 2>/dev/null)" -ge 6 ] && break
        sleep 1
    done
    kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true
    [ -e "$QEMU_DIR/bench_shot.ppm" ] && ppm2png "$QEMU_DIR/bench_shot.ppm" "$QEMU_DIR/bench_shot.png"
    echo "── console des bancs (build.qemu/serial.log) ──"
    sed -n '/Launching benches/,$p' "$log" | grep -a -E "^  (menu|road|park|assistant|frame time|triangles|verify|  identical|  CHANGED|  sampled|  delta|  a delta|device|frame |convert-|memcpy-|current|ram\+|flip)|exited with status|not supported" || true
    echo "── bilan ──"
    for p in menu road park assistant; do
        grep -a -q "widgetbench $p exited with status 0" "$log" && ok "widgetbench $p : terminé$( [ "$p" = assistant ] && echo " (pas de --verify : page non reproductible)" || echo ", image identique à x86")" \
            || warn "widgetbench $p : $(grep -a -o "widgetbench $p exited with status [0-9]*" "$log" || echo "pas terminé") — statut 2 = image différente de x86 (voir CHANGED), 1 = enregistrement illisible"
    done
    grep -a -q "gfx3dbench exited with status 0" "$log" && ok "gfx3dbench : terminé, image identique à x86" \
        || warn "gfx3dbench : $(grep -a -o "gfx3dbench exited with status [0-9]*" "$log" || echo "pas terminé")"
    grep -a -q "fbpresentbench exited with status 0" "$log" && ok "fbpresentbench : terminé, mire dans $QEMU_DIR/bench_shot.png (à regarder)" \
        || warn "fbpresentbench : $(grep -a -o "fbpresentbench exited with status [0-9]*" "$log" || echo "pas terminé")"
    warn "chiffres sans valeur (émulation TCG) : seuls comptent la fin propre des passes et le --verify"
}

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
# Le lanceur injecté à la place de S01a_vanassistant : charge snd-usb-audio
# (module, rien ne le charge sinon) et attend la carte USB émulée, qui
# s'énumère ~1 s après ce script — miniaudio choisit son device au démarrage
# de l'app, sans carte il tombe sur le backend Null pour toute la session.
launcher() {
    cat <<'SH'
#! /bin/sh
echo "Launching vanassistant (qemu harness)..."
modprobe snd-usb-audio 2> /dev/console || echo "modprobe snd-usb-audio failed" > /dev/console
i=0
while [ ! -e /dev/snd/pcmC0D0p ] && [ $i -lt 15 ]; do sleep 1; i=$((i + 1)); done
if [ -e /dev/snd/pcmC0D0p ]; then
    echo "ALSA: $(sed -n 1p /proc/asound/cards) (after ${i}s)" > /dev/console
else
    echo "ALSA: no sound card after ${i}s, the app will use the Null backend" > /dev/console
fi
cd /opt/vanassistant
( ./vanassistant > /dev/console 2>&1; echo "vanassistant exited with status $?" > /dev/console ) &
SH
}

# inject <fichier hôte> <chemin dans l'image> <mode> : écrit (remplace) un
# fichier dans la copie du rootfs par debugfs, sans root, et vérifie la taille.
inject() {
    local src="$1" dst="$2" mode="$3" dbg="debugfs -w -R" size
    require_file "$src"
    $dbg "rm $dst" "$QEMU_ROOTFS" >/dev/null 2>&1 || true
    $dbg "write $src $dst" "$QEMU_ROOTFS" >/dev/null 2>&1
    $dbg "sif $dst mode $mode" "$QEMU_ROOTFS" >/dev/null 2>&1
    size=$(debugfs -R "ls -l $(dirname "$dst")" "$QEMU_ROOTFS" 2>/dev/null | awk -v n="$(basename "$dst")" '$NF == n {print $6}')
    [ "${size:-0}" -eq "$(stat -c %s "$src")" ] || err "injection de $dst ratée (taille dans l'image : ${size:-aucune})"
}

cmd_image() {
    cmd_check
    local bin="${1:-$QEMU_APP_DIR/vanassistant.buildroot}"
    require_file "$bin"
    mkdir -p "$QEMU_DIR"
    log "Copie de rootfs.ext2 → $QEMU_ROOTFS et injection de $bin…"
    cp "$BR_IMAGES/rootfs.ext2" "$QEMU_ROOTFS"
    launcher > "$QEMU_DIR/S01a_vanassistant"
    inject "$bin" /opt/vanassistant/vanassistant 0100755
    inject "$QEMU_DIR/S01a_vanassistant" /etc/init.d/S01a_vanassistant 0100755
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
    local secs="${1:-60}" shots="${2:-2}" keys="${3:-}"
    local mon="$QEMU_DIR/monitor.sock" log="$QEMU_DIR/serial.log"
    rm -f "$mon" "$log" "$QEMU_DIR"/shot*.ppm "$QEMU_DIR"/shot*.png
    log "Boot headless ${secs}s${keys:+, touches « $keys »}, ${shots} capture(s) à la fin, console → $log, son → $QEMU_WAV"
    set_qemu_args wav
    "$QEMU_BIN" "${QEMU_ARGS[@]}" -display none -serial "file:$log" -monitor "unix:$mon,server,nowait" >"$QEMU_DIR/qemu.err" 2>&1 &
    local pid=$!
    sleep 2
    kill -0 "$pid" 2>/dev/null || { cat "$QEMU_DIR/qemu.err" >&2; err "QEMU n'a pas démarré"; }
    sleep "$((secs - 2))"
    python3 - "$mon" "$QEMU_DIR" "$shots" "$keys" <<'PY'
import socket, sys, time
mon, out, n, keys = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4].split()
s = socket.socket(socket.AF_UNIX); s.connect(mon); s.settimeout(2)
def drain():
    try:
        while True: s.recv(65536)
    except Exception: pass
drain()
# Touches sur le clavier USB émulé, 1 s d'écart : la page menu revient toute
# seule après 5 s, les captures qui suivent doivent tomber dans ce délai.
# Maintenues 700 ms (défaut 100) : l'invité tourne à 3-4 FPS sous TCG (moins
# encore avec le fil audio) et PGE ne voit une touche que si elle est encore
# enfoncée à la fin d'une frame.
for k in keys:
    s.send(f'sendkey {k} 700\n'.encode()); time.sleep(1); drain()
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
    grep -a "PGE Framebuffer: keyboard" "$log" || warn "l'app n'a pas ouvert le clavier USB émulé (/dev/input/event*)"
    grep -a -E "^ALSA:|SamMiniaudio:|modprobe" "$log" || true
    grep -a -E "exited with status|Unhandled fault|Internal error|Segmentation|not supported" "$log" || true
    grep -a "frame stats" "$log" | tail -3 || true
    echo "── FPS : $(grep -a -c 'FPS:' "$log") lignes, dernière $(grep -a 'FPS:' "$log" | tail -1 | grep -o 'FPS: [0-9]*') ──"
    if [ "$shots" -ge 2 ] && cmp -s "$QEMU_DIR/shot0.ppm" "$QEMU_DIR/shot1.ppm"; then
        warn "les deux dernières captures sont identiques : app figée ou page statique"
    fi
    report_wav
    ok "captures : $(ls "$QEMU_DIR"/shot*.png 2>/dev/null | tr '\n' ' ')"
}

cmd_run() {
    cmd_check; require_file "$QEMU_ROOTFS"
    log "Boot avec fenêtre ; console série sur ce terminal (Ctrl-A X pour quitter QEMU)"
    set_qemu_args pa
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
    set_qemu_args pa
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
    grep -a -E "^ALSA:|SamMiniaudio:" "$log" || true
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
    headless)     cmd_headless "${2:-60}" "${3:-2}" "${4:-}" ;;
    run)          cmd_run ;;
    play)         cmd_play "${2:-}" ;;
    stop)         cmd_stop ;;
    all)          cmd_build --stats; cmd_image; cmd_headless "${2:-60}" "${3:-2}" "${4:-}" ;;
    build-bench)  cmd_build_bench ;;
    bench)        cmd_bench "${2:-30}" ;;
    *)            sed -n '2,30p' "$0"; exit 1 ;;
esac
