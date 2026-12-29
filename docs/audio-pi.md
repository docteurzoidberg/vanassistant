# Audio sur le Raspberry Pi Zero W — TTS SAM + miniaudio

État des lieux et prérequis pour faire parler VanAssistant sur la cible
Buildroot. Diagnostic établi le 2026-09-14 (cross-compilation + exécution
sous `qemu-arm-static` contre le rootfs généré). Référencé depuis
`.github/prompts/vanassistant.prompt.md` (§1, §12, §13).

**Résumé** : SAM synthétise sur ARM sans rien changer ; le TTS est **câblé
dans l'app depuis le 2026-09-14** (`src/tts/SamMiniaudio`, §1). Depuis le
2026-09-15 l'image a `alsa-lib` (§4.1 fait) et **la voix a été entendue sous
QEMU** à travers ALSA et une carte USB émulée (§7) — sur le Pi, il reste à
charger le module de la sortie choisie avant l'app (§4.3, décision D2 de
`plan-pi.md`) et la sortie physique elle-même (§4.4, décision D3) : le Zero W
n'a pas de sortie audio.

## 1. Ce qui existe dans le code

| Où | Quoi | État |
| --- | --- | --- |
| `drzengine/include/IDrzSam.h` | `Say()`, `IsSpeaking()`, `GetLevel()`, `GetCurrentText()`, `GetUtteranceId()`, `Hold()` | interface seule ; l'implémentation est dans l'app (ci-dessous) |
| `drzengine/include/DrzSam.h` | singleton `DrzSam::Get()/Set()` | `main.cpp` enregistre `SamMiniaudio` (ou `nullptr` si même le backend `Null` échoue) |
| `src/tts/SamMiniaudio.{h,cpp}` | **implémentation `IDrzSam`** : SAM synthétise dans le thread appelant, file de phrases (`std::deque`) vidée par le callback miniaudio (u8 mono 22 050 Hz), 150 ms de silence entre phrases, `GetLevel()` = pic sur 40 ms en avance de lecture, `Hold()` = bail de 500 ms | câblé le 2026-09-14 (`e1899f0`, `f5e798c`, `3cf4fe7`) ; hors de `src/vanassistant/` pour que `widgetbench` (GLOB) ne l'embarque pas ; **non validé sur la cible** (backend `Null`, §2) |
| `src/vanassistant/PageAssistant.{h,cpp}` | ctor `PageAssistant(IDrzSam*)` (nullable), `Say()` | `Say()` → `IDrzSam::Say()` ; la mâchoire du Scout suit `GetLevel()`, le sous-titre `TTSTextAnimator` suit `GetCurrentText()`/`GetUtteranceId()` et retient la voix par `Hold()` jusqu'à ce qu'il soit tapé et lu ; `BeforeSayCallback()` supprimé |
| `lib/sam/src/*.c` + `include/sam/*.h` | port SAM « C++-friendly » (`extern "C"`, `unsigned char*`) | **compilé** dans l'exécutable (`CMakeLists.txt`, `SAM_SOURCES`) ; `SamMiniaudio.cpp` définit le `int debug` attendu par la lib ; `lib/sam/include` reste dans `include_directories` sans exister (inoffensif) |
| `include/miniaudio.h` | v0.11.21 (2023-11) | `MINIAUDIO_IMPLEMENTATION` dans `SamMiniaudio.cpp` ; `-ldl` ajouté par plateforme dans le CMake |
| `test_projects/test_samminiaudio/` | **démo standalone qui parle** (commit `2b9a0f5`, 2025-08-03) : `Drz_Miniaudio_Sam.h` implémente `drz::IDrzSam::Say()`, PGE + touche ESPACE | sa propre copie de SAM (signatures `char*`, `EnableDebug()`) et miniaudio v0.11.22 — **diverge fortement** de `lib/sam` (plusieurs milliers de lignes, pas que du formatage) |
| `samlibs/` | SAM upstream (`SAM-master`) et `ESP8266SAM-master` | référence, jamais compilés dans l'app |

Historique : port initial juin 2024 (`05e1a4f`…`e86ffed`, SDL → miniaudio),
`Drz_Sam_Miniaudio.{h,cpp}` dans l'ancien `lib/drzengine` (`c225253`),
**supprimés lors du refacto moteur** (`c48d205`, `0c0c043`, août 2024) et
jamais recréés dans le drzengine séparé. Dernier travail : la démo du
2025-08-03. Côté moteur, `IDrzSam::Setup()` → `Say(std::string)` le
2026-08-11 (`c579c16`), interface seulement.

Pipeline de la démo : texte → `TextToPhonemes(input)` (reciter) →
`SetInput()` + `SAMMain()` → buffer **u8 mono 22 050 Hz** lu par le
`data_callback` miniaudio, dans un `std::thread` détaché par `Say()`.

**`Say()` bloque-t-il le rendu ?** La démo est un banc d'essai pour ça
(`./sam_demo --auto 15`, ou ESPACE/1/2/3 à la main) : animation continue,
graphe du temps de frame, chrono autour de `Say()`. Mesuré le 2026-09-14 sur
le desktop : la synthèse (`TextToPhonemes` + `SAMMain`) est **synchrone dans
le thread appelant** mais ne coûte que 0,3 ms (6 caractères) à 1,1 ms
(95 caractères) ; la lecture est asynchrone ; aucune frame > 40 ms. Sur le
Pi Zero W (ARM11 ~10× plus lent) compter ~5-15 ms par phrase — acceptable en
une frame, mais à mesurer avec le même banc (`--auto` fonctionne sans
clavier, `--dump f.ppm` enregistre une frame).

## 2. Vérification du 2026-09-14 (reproductible)

Toolchain Buildroot (`arm-buildroot-linux-gnueabihf-g++` 13.3, C++17), SAM de
la démo + miniaudio + un `main` de test qui synthétise une phrase et la joue :

```bash
S=/tmp/samtest && mkdir -p $S && cd $S
cp -r ~/dev/vanassistant/test_projects/test_samminiaudio/{sam,miniaudio.h} .
CC=~/sdk/buildroot/output/host/bin/arm-buildroot-linux-gnueabihf-gcc
CXX=~/sdk/buildroot/output/host/bin/arm-buildroot-linux-gnueabihf-g++
for f in sam reciter render debug; do $CC -O2 -w -c sam/$f.c -o $f.o; done
# main.cpp : #define MINIAUDIO_IMPLEMENTATION, extern "C" { int debug = 0; }, TextToPhonemes → SAMMain → ma_device u8/1/22050
$CXX -std=c++17 -O2 -w -c main.cpp && $CXX main.o sam.o reciter.o render.o debug.o -o samtest_arm -lpthread -ldl -lm
qemu-arm-static -L ~/sdk/buildroot/output/target ./samtest_arm "Hello, I am your assistant"
```

Résultat :

```
SAM: 47082 samples (2.14s @22050Hz)     ← synthèse OK
backend miniaudio: Null                  ← pas de libasound.so.2 dans le rootfs
device: NULL Playback Device
OK
```

`readelf -d` : le binaire ne dépend que de `libstdc++`, `libm`, `libgcc_s`,
`libc` — toutes déjà dans le rootfs. `qemu-arm-static` est dans
`/usr/bin` sur la machine de dev.

## 3. Chaîne audio cible : présent / manquant

| Composant | Compile sur ARM | Sur l'image actuelle | Manque |
| --- | --- | --- | --- |
| SAM (C pur, aucune dépendance, écrit pour un C64) | ✅ | ✅ synthèse OK | rien — l'ARM11 à 1 GHz suffit largement |
| miniaudio | ✅ zéro dépendance à la compilation : il `dlopen("libasound.so.2")` à l'exécution et n'inclut `<alsa/asoundlib.h>` que sous `MA_NO_RUNTIME_LINKING` | ✅ depuis le 2026-09-15 : `libasound.so.2`, `alsa.conf`, `cards/*.conf` dans le rootfs (§4.1), backend `ALSA` vu sous QEMU | rien — sans carte au démarrage de l'app il retombe sur `Null` (§4.3) |
| Kernel (`output/build/linux-custom/.config`, 6.1.93+) | — | ✅ `CONFIG_SND=m`, `CONFIG_SND_BCM2835=m` (`snd-bcm2835.ko` dans `vanassistant_overlay/lib/modules/`), `CONFIG_SND_USB_AUDIO=m`, `CONFIG_SND_BCM2835_SOC_I2S=m`, `CONFIG_SND_SOC_PCM5102A=m` | rien à recompiler, mais **aucun module son n'est chargé au boot** : devtmpfs sans mdev hotplug, `S01a_vanassistant` ne fait aucun `modprobe` |
| Firmware Pi (`board/vanassistant-rpi0w/config.txt`) | — | ❌ pas de `dtparam=audio=on` | les overlays `audremap.dtbo`, `hifiberry-dac.dtbo`, `audioinjector-bare-i2s.dtbo` sont déjà dans `output/images/rpi-firmware/overlays/` |
| Sortie physique | — | ❌ le Zero W n'a **ni jack ni DAC** | voir §4.4 |

Le defconfig `vanassistant_rpi0w_defconfig` contient `alsa-lib` et
`alsa-utils` (`aplay`, `amixer`, `speaker-test`) depuis le 2026-09-15 ; il a
été resynchronisé au passage avec le `.config` effectif (libpng, rootfs
128 MiB, CPIO, pas de getty), qui divergeait depuis août 2025.

## 4. Ce qu'il faut pour entendre du son (tout côté `~/sdk/buildroot`)

Rien de tout cela ne touche au dépôt `vanassistant`.

### 4.1 Buildroot — ✅ fait le 2026-09-15

- `BR2_PACKAGE_ALSA_LIB=y` → `libasound.so.2` + `/usr/share/alsa/alsa.conf`
  et `cards/*.conf` (~1,5 Mo dans un rootfs de 128 Mo). Sans `alsa.conf`,
  libasound se charge mais n'ouvre aucun device.
- `BR2_PACKAGE_ALSA_UTILS=y` + `APLAY`, `AMIXER`, `SPEAKER_TEST` (`aplay -l`,
  `speaker-test`) pour tester à la main ; `alsamixer`/`alsactl` (défauts du
  paquet) tirent `ncurses`.
- Fait dans le defconfig puis `make vanassistant_rpi0w_defconfig && make`
  (`va_buildroot.sh build-image`, ~2 min) — `rootfs.ext2` et `sdcard.img`
  régénérés. **Pas encore flashé sur le Pi.**

### 4.2 `config.txt`

- `dtparam=audio=on` (charge le DT node bcm2835-audio).
- Plus l'overlay de la sortie choisie (§4.4).

### 4.3 Chargement des modules

Pas de mdev/udev : ajouter dans `S01a_vanassistant` (ou un `S02modules`)
avant de lancer l'app, selon la sortie. **Attention à l'ordre** : miniaudio
choisit son device dans `ma_device_init()` au démarrage de l'app et ne
réessaie jamais — si la carte n'existe pas encore (module pas chargé, USB
pas énuméré), c'est le backend `Null` pour toute la session. Le lanceur QEMU
(§7) fait `modprobe` puis attend `/dev/snd/pcmC0D0p` avant de lancer l'app ;
le lanceur du Pi devra faire pareil (le PWM/I2S sont là dès le boot, un DAC
USB s'énumère plus tard).

```sh
modprobe snd-bcm2835          # PWM / HDMI
modprobe snd-soc-pcm5102a     # DAC I2S (+ snd-soc-bcm2835-i2s, tirés par dépendance)
modprobe snd-usb-audio        # DAC USB
```

Vérifier avec `cat /proc/asound/cards` puis `aplay -l`.

### 4.4 Sortie physique — la décision à prendre

| Option | `config.txt` | Matériel | Remarques |
| --- | --- | --- | --- |
| **PWM sur GPIO18/19** | `dtoverlay=audremap,pins_18_19` | filtre RC passe-bas + petit ampli (PAM8403…) | zéro composant numérique, qualité « radio AM » — largement suffisant pour SAM, et raccord avec sa voix |
| **DAC I2S** (PCM5102A, « HiFiBerry DAC ») | `dtoverlay=hifiberry-dac` | module ~3 €, 5 GPIO (BCK 18, LRCK 19, DIN 21 + alim) | propre, drivers déjà compilés en modules |
| **DAC USB** | — | dongle USB + câble/hub OTG | drivers présents ; le Zero W n'a qu'un micro-USB data (la série est sur l'UART GPIO `ttyAMA0`, pas sur l'USB) |
| HDMI | — | écran HDMI avec HP | sans objet : l'écran 320×240 est en framebuffer, pas en HDMI |

PWM `pins_18_19` et I2S partagent GPIO18/19 : pour garder les deux, remapper
le PWM sur `dtoverlay=audremap,pins_12_13`.

### 4.5 Test sans l'app

Copier `samtest_arm` (§2) sur la carte SD et le lancer : il affiche le backend
et le device trouvés par miniaudio. Attendu après §4.1-4.3 : `backend: ALSA`,
`device: bcm2835 Headphones` (ou le nom du DAC).

## 5. Intégration côté app (à faire, dans l'ordre)

1. ~~**Une seule copie de SAM.**~~ Tranché le 2026-09-14 dans l'autre sens
   que prévu : c'est `lib/sam` + `include/sam` qui est compilé et qui parle
   (desktop). La copie de `test_projects/test_samminiaudio/sam/` et son
   miniaudio 0.11.22 restent comme démo historique ; à supprimer un jour
   pour ne pas retomber dessus.
2. ~~**Où vit `Drz_Miniaudio_Sam`.**~~ Fait : `src/tts/SamMiniaudio`, dans
   l'app, injecté par `DrzSam::Set()` et le ctor `PageAssistant(IDrzSam*)`
   (nullable, ce qui tient lieu d'`IDrzSam` nul pour les bancs).
3. ~~**File d'attente + callback.**~~ Fait, sans callback : `SamMiniaudio`
   tient une file vidée par l'unique callback audio (jamais de thread par
   `Say()`), et le sous-titre lit la phrase en cours par
   `GetCurrentText()`/`GetUtteranceId()` puis retient la voix par `Hold()`
   tant qu'elle n'est pas tapée et lue (`TTSTextAnimator`).
4. ~~`J7_SAY_TEXT` → `Say()`~~ fait le 2026-09-14 sur le protocole v1
   (`VanAssistantApp::ProcessJ7SayTextPacketData()`). La version CAN
   (`docs/plan-migration-canbus.md`, décision D7 « Texte TTS », flag
   `tts_busy` ← `IDrzSam::IsSpeaking()`) reste au plan.
5. Buildroot : §4.1 ✅ (2026-09-15, image régénérée, à flasher) ; §4.2-4.4
   attendent D2/D3 (`plan-pi.md`).

## 6. Pièges connus de la lib SAM (copie de la démo)

- **Tout l'état est global et non réentrant** (`input[256]`, `pitches[]`,
  `frequency*[]`, `SampleBuffer[22050]`, `speed/pitch/mouth/throat`) : un seul
  `SAMMain()` à la fois, jamais depuis deux threads.
- **`SAMMain()` fait `buffer = malloc(22050*10)` à chaque appel et ne libère
  jamais** (`sam.c` l. 94-95, « TODO check for free the memory ») : 220 Ko de
  fuite par phrase. À corriger dans l'intégration (allouer une fois, ou
  `free()` avant le prochain `Say()`). Plafond : 10 s de parole par phrase.
- **`bufferpos` est en 1/50 d'échantillon** : le nombre d'échantillons
  produits est `GetBufferLength() / 50` (d'où le `/ 50` dans la démo).
- La lib attend un `int debug` défini par l'appelant (`Drz_Miniaudio_Sam.h`
  le fournit dans son `extern "C"`) ; sans lui, erreur de link
  « undefined reference to `debug` ».
- Le texte doit se terminer par `[` (fin de phrase pour le reciter) — la démo
  fait `strcat(input, "[")` ; SAM ne lit que de l'ASCII (pas d'UTF-8, cf.
  plan CAN §D7).
- Format de sortie fixe : u8 mono 22 050 Hz, silence = `0x80`.
- miniaudio sur Linux : linker `-lpthread -ldl -lm` ; `MA_NO_RUNTIME_LINKING`
  obligerait à avoir les en-têtes ALSA dans le sysroot — ne pas le définir.

## 7. Son sous QEMU (2026-09-15) — la chaîne ALSA validée sans le Pi

`va_qemu.sh` (skill `vanassistant-qemu`) ajoute une carte USB émulée
(`-device usb-audio`, derrière le `dwc_otg` comme le clavier ; les transferts
isochrones passent malgré le FIQ désactivé), un lanceur qui fait `modprobe
snd-usb-audio` et attend la carte (elle s'énumère ~4 s après le boot), et une
sortie hôte : PulseAudio de WSLg (`play`, `run`) ou un WAV
(`build.qemu/audio.wav`, `headless`, avec la durée non silencieuse imprimée).
Résultat, avec `libasound` dans l'image :

```
ALSA:  0 [Audio          ]: USB-Audio - QEMU USB Audio (after 4s)
SamMiniaudio: ALSA backend, device "Default Audio Device"
audio : 64.6 s enregistrées (44100 Hz, 2 canaux, 16 bits), 0.5 s non silencieuses
```

et le WAV contient la voix SAM (« hell » tapé dans la console PGE : souffle
du « h », voyelle voisée, « ll » — tracé et vérifié). Ce qui est prouvé :
SAM → file → callback miniaudio → libasound (`default` → `plug`/`dmix` de
`cards/USB-Audio.conf`) → `snd-usb-audio` → sortie, sur ARM, dans le vrai
rootfs. Ce qui ne l'est pas : la sortie du Pi (§4.4) et sa cadence réelle
(TCG hache le son, aucune mesure de latence).
