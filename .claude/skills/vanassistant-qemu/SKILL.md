---
name: vanassistant-qemu
description: Teste la version framebuffer de VanAssistant (plateformes BUILDROOT / PI_FB, backend drzenginepgefb) sans le Raspberry Pi, en démarrant l'image Buildroot complète sous QEMU raspi0. Invoquée par l'utilisateur (/vanassistant-qemu) : compile le binaire de prod, vérifie qu'il est à jour, ouvre la fenêtre QEMU et lui laisse la main pour tester lui-même. En autonome : boot headless + captures PNG de l'écran émulé. À utiliser quand l'utilisateur demande "lance qemu", "tester la version FB sans le Pi", "le Pi n'est pas sur le réseau", "vérifier que ça s'affiche sur le framebuffer", "capture d'écran du rendu Pi", ou après toute modification de FramebufferPlatform.h, du chemin de présentation, ou d'une primitive 2D dont l'effet doit être vu sur le vrai pilote bcm2708_fb.
---

# Skill — Tester la version framebuffer sous QEMU

## Quand l'utilisateur invoque `/vanassistant-qemu` (test manuel)

Une seule commande, puis lui rendre la main :

```bash
.claude/scripts/va_qemu.sh play          # ou `play --stats` s'il veut la ligne `drzengine frame stats`
```

`play` enchaîne : cross-compile de prod (flags BUILDROOT, **sans** stats, sans
copie dans l'overlay) → `check-binary` (le binaire est-il plus récent que toute
source de vanassistant *et* de drzengine ; SHA et fichiers non commités des
deux dépôts) → `image` → QEMU **avec fenêtre, en arrière-plan** (console
série dans `build.qemu/serial.log`), et attend la ligne `PGE Framebuffer:` qui
prouve que l'app a ouvert le device. Relayer à l'utilisateur, tel quel : les
dates binaire/source, l'état git des deux dépôts, la ligne `PGE Framebuffer`,
et comment arrêter (`va_qemu.sh stop` ou fermer la fenêtre). Ne pas lancer
`headless` en plus, ne pas prendre de captures : il regarde lui-même.

Si `check-binary` dit « binaire plus ancien qu'une source », c'est que la
compilation a échoué (elle est incrémentale et fait foi) : montrer l'erreur.
S'il veut la console série interactive plutôt qu'un fichier :
`! .claude/scripts/va_qemu.sh run` dans le prompt (Ctrl-A X pour quitter).

`.claude/scripts/va_qemu.sh` démarre l'image Buildroot de production (noyau
`zImage`, DTB `bcm2708-rpi-zero-w.dtb`, `rootfs.ext2`, lanceur) sous
`qemu-system-arm -M raspi0`. Le pilote **`bcm2708_fb` du noyau** y enregistre
un framebuffer **320×240 16 bpp RGB565** (`5/11, 6/5, 5/0`, `line_length`
640) — exactement ce que le Pi expose — et l'app cross-compilée avec la
toolchain Buildroot tourne dessus. C'est un test **fonctionnel** : l'image
est-elle correcte, l'app vit-elle, quel convertisseur a été choisi.

## Ce que ça ne mesure pas

Aucune valeur de performance. TCG émule un ARM1176 avec une horloge
`-icount` synthétique : les millisecondes de la ligne `drzengine frame stats`
et le FPS n'ont **aucun sens absolu**, ni relatif entre deux runs. Pour les
chiffres : lot 0 de `drzengine/docs/plan-optimisation-pi-fb.md`, sur le Pi.

## Commandes

```bash
.claude/scripts/va_qemu.sh play [--stats]   # test manuel : build + check-binary + image + fenêtre en arrière-plan
.claude/scripts/va_qemu.sh stop             # arrête le QEMU de `play`
.claude/scripts/va_qemu.sh check            # qemu-system-arm avec raspi0, debugfs, images Buildroot
.claude/scripts/va_qemu.sh build [--stats]  # cross-compile BUILDROOT → build.qemu/app/ (--stats : DRZENGINE_FRAME_STATS=ON)
.claude/scripts/va_qemu.sh check-binary     # binaire plus récent que toutes les sources ? + état git des deux dépôts
.claude/scripts/va_qemu.sh image [binaire]  # build.qemu/rootfs.img = copie de rootfs.ext2 + binaire injecté (debugfs, sans root)
.claude/scripts/va_qemu.sh headless 60 2    # boot 60 s sans fenêtre, 2 captures PNG à la fin, console dans build.qemu/serial.log
.claude/scripts/va_qemu.sh run              # boot avec fenêtre (WSLg) + console série sur le terminal, Ctrl-A X pour sortir
.claude/scripts/va_qemu.sh all 60 2         # build --stats + image + headless (validation autonome avec captures)
```

`image` accepte n'importe quel binaire ARM, par exemple celui du flux de prod
(`va_buildroot.sh build-app` → `build.buildroot/vanassistant.buildroot`).

`build.qemu/` est ignoré par git. Côté Buildroot rien n'est écrit : même
plateforme `BUILDROOT`, mêmes `zImage`, DTB et `rootfs.ext2` de
`output/images` (lus seulement), binaire injecté dans une copie, et `build`
passe `-DVA_BUILDROOT_COPY_TO_OVERLAY=OFF` pour désactiver la copie
`POST_BUILD` du binaire dans `vanassistant_overlay/` que fait la plateforme
`BUILDROOT` en temps normal.

## Lire le résultat

- `PGE Framebuffer: 320x240 16 bpp, RGB565, line 640 bytes, vsync on` — le
  backend a ouvert le device et choisi le chemin RGB565 (celui du Pi).
- `drzengine frame stats: …` toutes les 5 s et des lignes `FPS:` chaque
  seconde jusqu'à la fin du run — l'app vit. Si elles s'arrêtent avant la fin,
  lire `build.qemu/serial.log` en entier : `exited with status N` (crash),
  `Unhandled fault` / `Internal error` (noyau).
- `build.qemu/shot0.png`, `shot1.png` — l'écran émulé, à regarder avec l'outil
  Read. Le script avertit si les deux captures sont identiques (app figée, ou
  page statique).
- Sans clavier ni série dans l'invité, l'app reste sur sa page de démarrage
  (`road`) : c'est la page qui exercice sprites `MASK`, spans `ALPHA`,
  boussole, chiffres et texte.

## Particularités de QEMU raspi0 (gérées par le script, à ne pas redécouvrir)

| Symptôme | Cause | Réglage dans le script |
| --- | --- | --- |
| fb 640×480 au lieu de 320×240 | pas de firmware, `config.txt` ignoré | `bcm2708_fb.fbwidth=320 bcm2708_fb.fbheight=240 bcm2708_fb.fbdepth=16` |
| oops noyau à 1,9 s, `external abort … 0x2000a020` | `bcm2835-power` lit des registres ASB non émulés | `initcall_blacklist=bcm2835_power_driver_init` |
| rien sur la console série | la PL011 est `ttyAMA1` (serial0 = mini-UART, qui ne s'initialise pas) | `console=ttyAMA1,115200` |
| l'invité s'endort au bout de 2–15 s, CPU dans `cpu_v6_do_idle` | tick du system timer perdu au premier décrochage TCG (ancien binaire comme nouveau) | `-icount shift=auto,sleep=on` |
| `Image size must be a power of 2` | émulation SD | `rootfs.ext2` (128 MiB) sert de carte non partitionnée, `root=/dev/mmcblk0` |
| `FBIO_WAITFORVSYNC` revient immédiatement | tag mailbox `SET_VSYNC` non émulé | rien ; sur le Pi il bloque jusqu'au vsync |

Historique : mis en place le 2026-09-15 pour valider le nouveau `DisplayFrame`
de drzengine sans le Pi (journal du plan d'optimisation PI_FB).
