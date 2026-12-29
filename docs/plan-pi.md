# Plan Pi — tout ce qui attend la cible

> **Objet.** La todo « cible » de VanAssistant : ce qui ne peut se faire, se
> régler ou se valider que sur le Raspberry Pi Zero W ou dans sa distribution
> Buildroot (`~/sdk/buildroot`, `~/sdk/rpi-zero`). Le détail technique vit
> dans les documents spécialisés (colonne « Détail ») ; ce fichier tient
> **l'état, l'ordre et les décisions**, et sert d'index quand le Pi revient
> sur le réseau. Ce qui se valide sans le Pi (x86, bancs, QEMU) n'est pas ici.
>
> **Règles.** Même conventions que les autres plans : checkpoint dans les
> deux dépôts avant un lot, l'utilisateur valide sur la cible, chaque session
> sur le sujet met à jour « Progression », les décisions (§8) et le journal
> (§9). Ce qui touche `~/sdk/buildroot/**` se note dans `CHANGELOG.md`
> (rubrique *Validé* ou *Modifié*, portée en tête du fichier) ; un fichier
> d'overlay ou de config n'a d'effet qu'après `make` (prompt §13.6).

---

## Progression

| #   | Élément                                                              | Détail                                      | État        |
| --- | -------------------------------------------------------------------- | ------------------------------------------- | ----------- |
| **Entrées** | | | |
| I1  | Les 4 boutons GPIO en `gpio-keys` (`KEY_1`..`KEY_4`), overlay `config.txt` | §1 ci-dessous                          | ⏳ à faire, dépend de D1 |
| I2  | Pilote `gpio_keys` chargé avant l'app (module ou en dur)             | §2 ci-dessous                               | ⏳ décision D2 |
| I3  | Validation sur le Pi : `/dev/input/eventN`, ligne `PGE Framebuffer: keyboard`, menu | §1.3                              | ⏳ après I1/I2 |
| I4  | Clavier USB de debug sur l'OTG (optionnel)                           | §1.4                                        | ⏳ optionnel |
| **Affichage / performance** (plan drzengine `docs/plan-optimisation-pi-fb.md`) | | | |
| P1  | Lot 0 : `DRZENGINE_FRAME_STATS` exécuté sur le Pi, premiers chiffres  | plan PI_FB §0.1, §11                        | ⏳ à faire |
| P2  | Lot 0 : `widgetbench` / `gfx3dbench` cross-compilés et lancés sur le Pi | plan PI_FB §0.2, §4 ci-dessous           | 🔧 binaires prêts, validés sous QEMU (rendu ARM = x86) ; à lancer sur le Pi |
| P3  | Lot 0 : micro-banc `fb-present-bench`                                | plan PI_FB §0.3, §4 ci-dessous              | 🔧 écrit, 6 passes validées sous QEMU ; à lancer sur le Pi |
| P4  | Lot 0 : relevé système (gouverneur, fréquence, `fbset -i`, vsync)     | plan PI_FB §0.4                             | ⏳ à faire |
| P5  | Validation visuelle du lot 1 (`DisplayFrame` direct, vsync) sur le vrai `bcm2708_fb` | plan PI_FB §5 ; sous QEMU : ✅       | ⏳ à faire |
| P6  | Lot 3 : baseline `gfx3dbench` sur le Pi                              | plan PI_FB §3.1                             | ⏳ après P2 |
| P7  | Lot 4 : gouverneur `performance`, `framebuffer_depth`, cadence, drapeaux ARM | plan PI_FB §4.x                       | ⏳ après P1..P4 |
| **Audio / TTS** (`docs/audio-pi.md`) | | | |
| A1  | `BR2_PACKAGE_ALSA_LIB` (+ `alsa-utils` pour tester)                  | audio-pi §4.1                               | ✅ 2026-09-15 dans le defconfig, image régénérée, chaîne ALSA validée sous QEMU (audio-pi §7) ; à flasher |
| A2  | `dtparam=audio=on` + overlay de la sortie choisie                    | audio-pi §4.2, §4.4                         | ⏳ décision D3 |
| A3  | Modules `snd-*` chargés avant l'app                                  | audio-pi §4.3 — même mécanisme que I2 (D2)  | ⏳ après D2 — sous QEMU le lanceur injecté fait `modprobe snd-usb-audio` + attente de la carte (l'app choisit son device au démarrage) |
| A4  | Sortie physique (PWM + filtre, DAC I2S, DAC USB)                     | audio-pi §4.4                               | ⏳ décision D3 |
| A5  | `samtest_arm` puis TTS de l'app entendu sur la cible (`--say`, `J7_SAY_TEXT`) | audio-pi §4.5, CLAUDE.md « TTS SAM »   | 🔧 entendu sous QEMU (console PGE → `SamMiniaudio: ALSA backend`, voix dans `build.qemu/audio.wav`) ; sur le Pi après A2..A4 |
| **Série** | | | |
| S1  | `S01a_vanassistant` lance l'app avec `--serial /dev/ttyAMA0 --bauds …` | §3 ci-dessous                             | ⏳ à faire, dépend du plan CAN (palier série) |
| S2  | Cibles CMake `deploy` (`PI_FB` / `PI_X11`) : port série positionnel, mauvais binaire | CLAUDE.md « État du code », `docs/plan_bugfixes.md` | ⏳ bug connu |
| S3  | Bring-up CAN sur le Pi (`can0` au boot, modules)                     | `docs/plan-migration-canbus.md` T8          | ⏸ après gel de la spec v2 |
| **Distribution** | | | |
| D-1 | Choix `testpgefb` / `vanassistant` au boot (todo historique)          | prompt §13.7, `~/sdk/rpi-zero/todo.md`      | ⏳ à faire |
| D-2 | Kernel custom (bootlogo) vs kernel Buildroot : un seul `zImage`       | prompt §13.6                                | ⏳ décision |
| D-3 | `vanassistant_overlay/lib/modules/6.1.93+` vide dans un rootfs qui tourne en 6.6.28 | §2.3                             | ⏳ nettoyage |

État : ⏳ à faire · 🔧 appliqué (non validé sur cible) · ✅ validé sur le Pi · ⏸ bloqué · ❌ abandonné

---

## 1. Entrées — les 4 boutons GPIO (I1, I3, I4)

### 1.1 Où on en est

Depuis le 2026-09-15 la plateforme framebuffer de drzengine
(`include/FramebufferPlatform.h`, classe `EvdevKeyboard`) lit **evdev** :
tout `/dev/input/event*` qui déclare au moins une touche connue est ouvert,
saisi (`EVIOCGRAB` : la console virtuelle ne voit plus les touches), lu sans
bloquer à chaque frame, et `/dev/input` est rescanné chaque seconde
(apparition tardive, débranchement). Les codes `KEY_*` du noyau deviennent les
`olc::Key` de PGE (`KEY_1`..`KEY_4` → `K1`..`K4`), donc l'app ne change pas :
`GetKey(Key::K1)` marche pareil que sur desktop. Validé sous QEMU avec un
clavier USB émulé (`va_qemu.sh headless 40 2 1` → page menu).

**Il manque le périphérique** : rien ne transforme aujourd'hui les 4 boutons
en événements evdev. Le noyau a ce qu'il faut (`CONFIG_INPUT_EVDEV=y`,
`CONFIG_KEYBOARD_GPIO=m`, `gpio-key.dtbo` livré dans `overlays/` de la
partition de boot par le paquet `rpi-firmware`).

### 1.2 Ce qu'il faut faire (I1)

Dans `~/sdk/buildroot/board/vanassistant-rpi0w/config.txt`, une ligne par
bouton (l'overlay `gpio-key` crée un nœud `gpio-keys` à une touche ; on aura
donc `event0`..`event3`, ce que l'app gère) :

```ini
# Boutons K1..K4 : contact entre le GPIO et GND, pull-up interne, actif bas.
# keycode : KEY_1=2, KEY_2=3, KEY_3=4, KEY_4=5 (linux/input-event-codes.h)
dtoverlay=gpio-key,gpio=17,keycode=2,label=K1
dtoverlay=gpio-key,gpio=22,keycode=3,label=K2
dtoverlay=gpio-key,gpio=23,keycode=4,label=K3
dtoverlay=gpio-key,gpio=24,keycode=5,label=K4
```

Les numéros de GPIO ci-dessus sont un **placeholder** (décision D1) : à
remplacer par le câblage réel. Paramètres par défaut de l'overlay :
`active_low=1`, `gpio_pull=up` — les passer explicitement si le câblage est
en pull-down. À éviter : GPIO 14/15 (UART de la série), 18/19 (PWM audio ou
I2S, audio-pi §4.4), 2/3 (pull-ups I2C fixes), 12/13 si le PWM y est remappé.

Puis I2 (le pilote), puis `make` Buildroot (`va_buildroot.sh quick`), flash,
I3.

### 1.3 Validation (I3)

Sur le Pi, avant de lancer l'app (arrêter `S01a` ou tester sur une carte
sans launcher) :

```sh
ls /dev/input/                                   # event0..event3 attendus
for e in /sys/class/input/event*/device/name; do cat $e; done   # K1 K2 K3 K4
hexdump -C /dev/input/event0 | head             # appuyer sur K1 : type 0001, code 0002, value 1 puis 0
```

Puis l'app : sa sortie standard (là où le launcher l'envoie — `/dev/console`
= `tty3` avec le `cmdline.txt` actuel ; la rediriger vers un fichier pour
lire) doit montrer une ligne par bouton,
`PGE Framebuffer: keyboard "K1" on /dev/input/event0` … et un appui sur
n'importe quel bouton depuis la page `road` doit ouvrir le menu (`BACK IN n`).
Si l'overlay est bien appliqué mais qu'il n'y a pas de `eventN` : c'est I2
(pilote absent). `evtest` (`BR2_PACKAGE_EVTEST=y`) est plus lisible que
`hexdump` mais n'est pas dans l'image.

### 1.4 Clavier USB de debug (I4, optionnel)

Le noyau du Pi a `dwc_otg` en dur et `usbhid` ; un clavier USB sur le port
micro-USB « USB » (adaptateur OTG, pas le port PWR) apparaît en
`/dev/input/eventN` et l'app le lit comme les boutons — `1`..`4` = K1..K4,
`F1` console PGE, `Q` quitte. Rien à faire côté distribution ; utile pour la
page `assistant` (touche `R`) et la console. Le Zero W n'a qu'un port data :
incompatible avec un DAC USB (A4) sans hub.

---

## 2. Chargement des modules sans mdev/udev (I2, A3 — décision D2)

L'image n'a ni `mdev` ni `udev` (`inittab` + `rcS` seulement) et
`S01a_vanassistant` lance l'app **en avant-plan** dès le début de `rcS` :
rien ne charge un module tout seul, et tout ce qui doit exister avant l'app
doit être chargé **dans `S01a` avant l'`exec`** ou être **en dur dans le
noyau**. Le besoin est le même pour `gpio_keys` (I2) et les `snd-*` (A3) ;
trancher une fois.

| Option | Comment | Pour | Contre |
| --- | --- | --- | --- |
| **(a) en dur** | fragment de config kernel `CONFIG_KEYBOARD_GPIO=y` (et `CONFIG_SND_BCM2835=y`…) ajouté au build Buildroot (`BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES`, à côté de `linux-4k-page-size.fragment`, qui n'est référencé nulle part et dont le contenu, `CONFIG_ARM64_4K_PAGES`, ne concerne pas l'ARMv6 du Zero W) | le périphérique existe avant l'app, aucune dépendance à l'ordre d'init ni au rescan | rebuild du noyau (`va_buildroot.sh build-kernel` / `make` complet) |
| (b) `modprobe` dans `S01a` | `modprobe gpio_keys` (et `snd-bcm2835`…) avant de lancer le binaire ; `kmod` est dans l'image, `modules.dep` aussi | pas de rebuild kernel, test rapide | `event0` arrive après le début de l'app (le rescan d'1 s couvre) ; un launcher qui grossit à chaque périphérique |
| (c) mdev | `BR2_ROOTFS_DEVICE_CREATION_DYNAMIC_MDEV`, autoload par `modalias` | générique | +temps de boot, +un service à démarrer avant `S01a` ; surdimensionné pour 5 modules |

Recommandation : **(a)** pour la prod, **(b)** pour le premier essai sur la
carte (deux lignes dans `S01a`, sans rebuild).

### 2.3 Nettoyage (D-3)

`vanassistant_overlay/lib/modules/6.1.93+/` est vide et correspond au kernel
custom (`~/sdk/rpi-zero`, 6.1.93+) alors que l'image boote le kernel
Buildroot 6.6.28 (`kernel=zImage`) dont les modules sont dans
`/lib/modules/6.6.28`. À supprimer de l'overlay quand D-2 est tranchée.

---

## 3. Série (S1)

Le launcher lance `/opt/vanassistant/vanassistant` sans argument : l'UART
n'est jamais lu en prod (CLAUDE.md « Série »). `cmdline.txt` met la console
noyau sur `tty3`, donc `ttyAMA0` (PL011 sur GPIO 14/15, `dtoverlay=disable-bt`
+ `enable_uart=1`) est libre pour l'app : `--serial /dev/ttyAMA0 --bauds
<débit du hub>`. À faire quand le palier série du plan CAN est fixé (le
protocole change ; ne pas régler deux fois). Le débit et le port sont dans
`main.cpp` (`--serial`, `--bauds`).

---

## 4. Bancs de mesure sur le Pi (P2, P3)

### 4.1 Binaires

`va_qemu.sh build-bench` (toolchain Buildroot, saveur framebuffer
`BENCH_FB=ON`) produit dans `build.qemu/bench/bin/` : `widgetbench`,
`gfx3dbench`, `fbpresentbench` — ARMv6 / VFPv2, liés dynamiquement contre le
sysroot Buildroot : ils tournent tels quels sur **l'image de prod**. Pour
`pizerodev` (Raspberry Pi OS), même CMake avec
`-DCMAKE_TOOLCHAIN_FILE=~/sdk/crosspigcc/toolchain.cmake -DBENCH_FB=ON
-DBENCH_OUTPUT_DIR=…` (compile ; glibc du sysroot Buildroot ≠ celle de
Raspberry Pi OS, ne pas mélanger les deux jeux de binaires).

`va_qemu.sh bench` a déjà prouvé sous QEMU que les trois tournent sur ARM,
que `widgetbench` (`menu | road | park`) et `gfx3dbench` (`J7_body.obj`)
rendent **bit-identiques à x86**, et que les six passes de `fbpresentbench`
s'exécutent sur `bcm2708_fb`. Il ne manque que les chiffres.

### 4.2 Sur la carte

Copier les trois binaires et `models/J7_body.obj` dans `/opt/vanassistant/`
(carte SD montée sur le PC, ou `scp` sur `pizerodev`), arrêter l'app
(`killall vanassistant`), puis, en `performance` (P7/4.1, sinon le noter) :

```sh
cd /opt/vanassistant
echo performance > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
# P2 — trois passes pour connaître le bruit du Pi, --json pour §11 du plan PI_FB
for i in 1 2 3; do ./widgetbench --frames 1000 --json widget_$i.json --label "pi run $i"; done
for i in 1 2 3; do ./gfx3dbench J7_body.obj --frames 1000 --json gfx3d_$i.json --label "pi run $i"; done
# P3 — vsync on puis off ; --hold 5 pour vérifier la mire à l'œil (couleurs, texte)
./fbpresentbench --frames 300 --hold 5 --json present_vsync.json
./fbpresentbench --frames 300 --no-vsync --json present_novsync.json
```

Lire : `widgetbench` donne le coût CPU par page hors présentation ;
`fbpresentbench` donne ce que la présentation coûte en plus (`current`), la
part de la conversion (`convert-ram`) contre celle de l'écriture dans le fb
(`memcpy-fb`, `convert-fb`), et tranche 1.3 (`flip` vs `ram+memcpy` vs
`current`). Avec vsync, `current` ≈ 16,7 ms quoi qu'il arrive (attente) :
c'est `--no-vsync` qui donne le coût CPU, la version vsync donne la latence
réelle. Rapporter les JSON dans `drzengine/docs/plan-optimisation-pi-fb.md`
§11 (baselines datées), puis `--compare` pour chaque optimisation suivante.
Note : après `fbpresentbench` (passe `flip`), l'écran reste noir jusqu'au
prochain programme qui écrit dans le fb — normal.

---

## 8. Décisions

| # | Question | Options | Décision | État |
| --- | --- | --- | --- | --- |
| D1 | GPIO des 4 boutons | selon le câblage réel (voir contraintes §1.2) | — | ⏳ |
| D2 | Chargement des modules avant l'app | (a) en dur (b) `modprobe` dans `S01a` (c) mdev — §2 | — (recommandé : (a) prod, (b) essai) | ⏳ |
| D3 | Sortie audio physique | PWM 18/19 + filtre · DAC I2S · DAC USB — audio-pi §4.4 | — | ⏳ |

---

## 9. Journal

- **2026-09-15 (soir)** — A1 fait : `alsa-lib` + `alsa-utils` dans
  `vanassistant_rpi0w_defconfig` (resynchronisé avec le `.config` effectif :
  libpng, 128 MiB, CPIO), image régénérée. Son sous QEMU : carte USB émulée,
  lanceur injecté qui charge `snd-usb-audio` et attend la carte, sortie
  PulseAudio (WSLg) ou WAV ; la voix SAM sort par ALSA sur ARM dans le vrai
  rootfs (audio-pi §7). Leçon pour A3 : miniaudio choisit son device au
  démarrage de l'app, le module et la carte doivent être là avant. Curseur
  fbcon éteint sous QEMU comme sur le Pi (`vt.global_cursor_default=0`).
- **2026-09-15 (suite)** — P2/P3 préparés : bancs cross-compilés
  (`BENCH_FB=ON`, `va_qemu.sh build-bench`), `fb-present-bench` écrit, les
  trois validés sous QEMU (`va_qemu.sh bench` : rendu ARM bit-identique à
  x86, six passes de présentation exécutées, mire capturée). Procédure Pi en
  §4.
- **2026-09-15** — Création. Constat : la cible framebuffer n'avait aucune
  gestion d'entrées (`HandleSystemEvent` vide) — l'app était figée sur `road`
  sur le Pi comme sous QEMU. Corrigé côté moteur (evdev dans
  `FramebufferPlatform.h`) et validé sous QEMU (clavier USB émulé, touche `1`
  → menu). Reste côté Pi : déclarer les boutons (I1), charger le pilote (I2),
  valider (I3). Rassemblé ici tout ce qui attend le Pi : lot 0 du plan PI_FB,
  audio, série, todo historique de la distribution.
