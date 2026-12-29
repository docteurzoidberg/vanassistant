# Changelog

Toutes les modifications notables du projet VanAssistant sont documentées
dans ce fichier.

Format inspiré de [Keep a Changelog](https://keepachangelog.com/fr/1.1.0/).
Les entrées sont datées par session (format `YYYY-MM-DD`) plutôt que
versionnées, faute de cycle de release formalisé.

Portée : couvre le code de l'app, la config CMake, les outils (`tools/`),
les skills et scripts d'automatisation Claude (`.claude/`), les prompts
projet (`.github/prompts/`), et les artefacts de la distribution Buildroot
qui vivent hors repo (`~/sdk/buildroot/**`, `~/sdk/rpi-zero/**`) quand ils
sont modifiés dans le cadre du projet.

Hors portée : builds locaux (`build.*/`), fichiers générés, modifications
d'environnement personnel (dotfiles, PATH…).

---

## [Non publié]

<!-- Ajouter ici les changements en cours avant la prochaine "session close" -->

### Corrigé
- **Firmwares IMU ESP32-S3 (`esp32-s3-va-imu-sender`,
  `esp32-s3-va-imu-calibration`) : `platform` fixée à `espressif32@6.8.1`.**
  Le framework Arduino était fixé en 3.0.1 mais pas la plateforme :
  PlatformIO installait espressif32 9.0.0, dont l'`esptool` est un programme
  compilé que le script d'Arduino 3.0.1 lance avec Python (`SyntaxError:
  source code cannot contain null bytes` en créant `bootloader.bin`).
  Compilation des deux firmwares constatée depuis la session
  `uconsole-nixos` ; pas essayé sur une vraie carte.

## 2026-12-30

### Ajouté
- **`hardware/j7_dashboard_ioboard/`** : projet KiCad 10 de la carte
  d'interface tableau de bord rev2 (hub d'acquisition ATmega2560 : 8
  voyants + 2 impulsions + 2 jauges 12 V via PhotoMOS, 4 UART 3,3 V
  configurables entrée/sortie par DIP, CAN MCP2515/TJA1050, RTC DS3231,
  EEPROM, IMU, DC/DC Traco), copié depuis le poste Windows et converti au
  format KiCad 10. `README.md` du dossier : architecture, brochages,
  affectation des voyants (indexée à partir de 0), adresses I2C,
  bibliothèques `drz` requises et points ouverts de la revue ERC/DRC
  (alias d'empreintes `drz-lib` manquant sous KiCad 10, DIP SW1 sans
  pull-down, AREF sur +5 V, DRC 170 violations). Règles `.gitignore` KiCad
  (backups, caches, `.kicad_prl`, verrous, sorties de fab). Les modèles 3D
  `drz` passent par la variable KiCad `DRZ_3DMODEL_DIR` au lieu d'un chemin
  absolu Windows. Carte pas encore fabriquée.
- **`alsa-lib` + `alsa-utils` dans l'image Buildroot** (A1 de
  `docs/plan-pi.md`, `docs/audio-pi.md` §4.1) : `BR2_PACKAGE_ALSA_LIB`,
  `ALSA_UTILS` (+ `aplay`, `amixer`, `speaker-test`) dans
  `vanassistant_rpi0w_defconfig`, image régénérée (`va_buildroot.sh
  build-image`, rootfs 128 MiB + `sdcard.img`), pas encore flashée. Le
  defconfig a été **resynchronisé avec le `.config` effectif** au passage
  (`make savedefconfig`) : depuis août 2025 il lui manquait `libpng` (loader
  PNG de PGE — le régénérer tel quel aurait cassé l'app), le rootfs 128 MiB,
  le CPIO et l'absence de getty. Pièges §13.6 du prompt mis à jour.
- **Son dans le harnais QEMU** (`va_qemu.sh`, skill `vanassistant-qemu`
  « Son ») : carte USB émulée (`-device usb-audio`, seul matériel audio
  possible sur `raspi0`), lanceur injecté qui fait `modprobe snd-usb-audio`
  et attend `/dev/snd/pcmC0D0p` (≤ 15 s ; miniaudio choisit son device au
  démarrage de l'app, sans carte c'est `Null` pour toute la session), sortie
  hôte PulseAudio de WSLg pour `play` / `run` (`PULSE_SOCK`, son jeté avec
  avertissement si absent) ou WAV `build.qemu/audio.wav` pour `headless` /
  `all`, dont le script imprime la durée non silencieuse. Les lignes
  `ALSA:` et `SamMiniaudio:` sont relayées.
- **`docs/plan-pi.md` — la todo « cible »** : tout ce qui ne peut se faire ou
  se valider que sur le Pi ou dans sa distribution Buildroot, en un seul
  tableau « Progression » (entrées, lot 0 du plan PI_FB, audio, série,
  distribution) avec renvois vers les documents de détail, décisions (D1
  GPIO des boutons, D2 chargement des modules sans mdev, D3 sortie audio) et
  journal. Le détail des boutons y est : overlay `gpio-key` × 4 dans
  `config.txt` (`KEY_1`..`KEY_4`), pilote `gpio_keys` (module aujourd'hui,
  rien ne le charge : `S01a` lance l'app en avant-plan sans mdev/udev),
  validation sur la carte.
- **Clavier dans le harnais QEMU** (`va_qemu.sh`) : `-device usb-kbd`
  derrière le contrôleur DWC OTG de `raspi0`, plus `dwc_otg.fiq_enable=0
  dwc_otg.fiq_fsm_enable=0 dwc_otg.nak_holdoff=0` sur la ligne de commande
  noyau — sans quoi le pilote `dwc_otg` du Pi (en dur dans le noyau) bloque
  le boot à l'énumération du premier périphérique (FIQ non émulé). La
  fenêtre de `play` alimente ce clavier (`1`..`4` = K1..K4, `F1`, `Q`) ;
  `headless` / `all` prennent un 3ᵉ argument, des noms `sendkey` du moniteur
  envoyés avant les captures (`headless 40 2 1` → page menu), et avertissent
  si l'app n'a pas trouvé le clavier. Skill et `/qemu-fb` (drzengine) mis à
  jour.

- `widgetbench` signale les pixels non opaques du draw target
  (`! N pixels with alpha < 255 …` par page, total en fin de run) : c'est la
  signature du bug B14 (sprite à transparence en mode `NORMAL`), invisible
  sous X11 et visible sur le framebuffer — désormais détecté sur x86.
- **Bancs de mesure pour le Pi (lot 0 du plan PI_FB, points 0.2 et 0.3)** :
  - `tools/widget-bench` et `tools/gfx3d-bench` : option CMake `BENCH_FB=ON`
    (saveur framebuffer : lie `drzenginepgefb`, sans X11/GL — le code 2D/3D
    que l'app exécute sur la cible) et `BENCH_OUTPUT_DIR` (un build croisé
    n'écrase plus le binaire x86 de `tools/`). Défauts inchangés.
  - **`tools/fb-present-bench`** (`fbpresentbench`) : micro-banc du chemin de
    présentation, six passes sur une mire fixe — conversion seule en RAM,
    conversion directe dans le fb, `memcpy` brut vers le fb,
    `DisplayFrame()` tel quel, tampon intermédiaire + `memcpy` (candidat (b)
    du plan), page flipping `FBIOPAN_DISPLAY` (candidat (a), en dernier :
    `FBIOPUT_VSCREENINFO` fait réallouer le fb). `--no-vsync`, `--pass`,
    `--hold`, `--json` / `--compare` comme les autres bancs. Instancie
    lui-même `LinuxFBGPlatform` / `LinuxFBGRenderer` (les instances de PGE
    sont `static` à portée de namespace, privées à l'unité de compilation de
    la bibliothèque). Vrai `/dev/fb0` obligatoire ; pas dans le CMake racine
    de `tools/`.
  - `va_qemu.sh build-bench` (les trois bancs cross-compilés avec la toolchain
    Buildroot → `build.qemu/bench/bin/`, à copier sur le Pi, plus les mêmes
    en x86 → `x86bin/`) et `va_qemu.sh bench [frames]` : enregistrements x86
    (`--dump`), lanceur de remplacement dans l'image qui exécute les bancs
    avec `--verify`, capture de la mire pendant `--hold`, bilan. Procédure
    Pi dans `docs/plan-pi.md` §4.

### Corrigé
- **Curseur de la console virtuelle qui clignotait sur le framebuffer sous
  QEMU** : fbcon prend `/dev/fb0` (tty1) même avec la console sur la série.
  `vt.global_cursor_default=0` sur la ligne de commande noyau de
  `va_qemu.sh`, comme dans le `cmdline.txt` du Pi.
- **`va_qemu.sh headless … touches` perdait des touches** : `sendkey` du
  moniteur maintient une touche 100 ms, l'invité tourne à 3-4 FPS sous TCG et
  PGE ne voit un appui que s'il est encore enfoncé à la fin d'une frame —
  appui et relâchement dans la même frame, rien ne remonte (`headless 40 2
  1` marchait par chance). Le script maintient désormais chaque touche
  700 ms. Même mécanisme dans `FramebufferPlatform.h` sur le Pi : un appui
  plus court qu'une frame (bouton GPIO tapé sec sur une page lente) sera
  perdu tant que le drain evdev ne diffère pas le relâchement à la frame
  suivante — non corrigé côté moteur.
- **Carrés blancs sur la page `road` en framebuffer** (flèche de cap de la
  boussole, icônes Σ / » du widget distance ; signalé sur le Pi) — B14 de
  `docs/plan_bugfixes.md`. Les sprites `compassarrow`, `compassdir` et
  `distanceback2` ont des pixels blancs à alpha 0 et étaient dessinés en
  mode `NORMAL`, qui copie l'alpha dans le draw target : les backends GL
  compositent sur du noir et les cachent, le backend framebuffer ignore
  l'alpha et affiche leur RGB. Tracés passés en `MASK` (`CompassWidget`,
  `DistanceWidget`) : image X11 inchangée au pixel près, hors 54 pixels
  d'étoiles sur 8 frames que le `NORMAL` écrasait ; capture QEMU propre.
  Validation visuelle sur le Pi à faire.
- **Aucune entrée ne fonctionnait sur la cible framebuffer** (`PI_FB`,
  `BUILDROOT`) : `LinuxFBGPlatform::HandleSystemEvent()` était vide, aucun
  lecteur `/dev/input` ni GPIO nulle part — sur le Pi comme sous QEMU l'app
  restait figée sur `road`, et la phrase « 4 boutons GPIO » du prompt (§8)
  décrivait une intention. Correctif côté moteur (evdev dans
  `FramebufferPlatform.h`, changelog drzengine) ; ici : prompt §8 réécrit,
  CLAUDE.md « État du code », et le câblage des boutons planifié dans
  `docs/plan-pi.md` (I1–I3).

### Validé
- **La voix SAM sort par ALSA sur ARM, dans le vrai rootfs** (sous QEMU,
  `docs/audio-pi.md` §7) : `va_qemu.sh headless 50 2 "f1 h e l l o ret"` →
  `ALSA: 0 [Audio]: USB-Audio - QEMU USB Audio (after 4s)`, `SamMiniaudio:
  ALSA backend, device "Default Audio Device"`, `Command: hell` (une touche
  perdue, d'où le passage à 700 ms), et `build.qemu/audio.wav` contient la
  voix (souffle du « h », voyelle voisée, « ll » — tracé). Les transferts
  isochrones passent par le modèle dwc2 de QEMU malgré le FIQ désactivé.
  Chaîne prouvée : SAM → file → callback miniaudio → libasound (`plug`/`dmix`)
  → `snd-usb-audio`. Non prouvé : la sortie physique du Pi (D3) et la cadence
  réelle (TCG hache le son).
- **La console PGE (F1) s'affiche sur le framebuffer** (drzengine :
  `DrawDecal` logiciel dans `LinuxFBGRenderer`, la console de PGE ne se
  dessine qu'en decals) : `va_qemu.sh headless 45 2 "f1 h i ret esc"` →
  fond bleu translucide, invite `>hi` et curseur par-dessus la page `road`,
  `Command: hi` sur la console série, page intacte après ESC. Fonctionnel
  seulement, pas encore vu sur le Pi.
- **Le rendu ARM est bit-identique à x86** (sous QEMU `raspi0`, VFPv2
  émulé) : `va_qemu.sh bench 30` → `widgetbench --verify` identique sur
  `menu | road | park` (30 frames hashées, 8 entières comparées) et
  `gfx3dbench --verify` identique sur `J7_body.obj` ; `fbpresentbench`
  exécute ses six passes sur `bcm2708_fb` (le fb émulé accepte le page
  flipping) et sa mire (`build.qemu/bench_shot.png`) est juste en RGB565.
  Aucun chiffre retenu (TCG). À confirmer sur le vrai VFP.
- Entrées sur la cible framebuffer sous QEMU `raspi0` : `va_qemu.sh headless
  40 2 1` → `PGE Framebuffer: keyboard "QEMU QEMU USB Keyboard" on
  /dev/input/event0` (le clavier s'énumère ~1 s après le démarrage de l'app,
  le rescan périodique le rattrape) puis page menu (`BACK IN 3`) sur la
  capture. Non validé sur le Pi (pas de périphérique `gpio-keys` encore).
- **Harnais QEMU pour tester la version framebuffer sans le Pi** — skill
  `vanassistant-qemu`, `.claude/scripts/va_qemu.sh` : démarre l'image
  Buildroot complète (`zImage`, DTB, copie de `rootfs.ext2` avec le binaire
  du jour injecté par `debugfs`) sous `qemu-system-arm -M raspi0`, où le
  vrai pilote `bcm2708_fb` expose un fb 320×240 RGB565 comme sur le Pi.
  Rien n'est ajouté ni modifié côté Buildroot (même plateforme `BUILDROOT`,
  mêmes `zImage`, DTB et `rootfs.ext2` de `output/images`, lus seulement).
  Test fonctionnel uniquement (TCG + `-icount`, aucune valeur de perf). Les
  pièges de `raspi0` (fb 640×480 sans firmware, oops `bcm2835-power`,
  console sur `ttyAMA1`, tick timer perdu sans `-icount`, taille SD en
  puissance de 2) sont documentés dans la skill.
  - `play` (ce que lance `/vanassistant-qemu`) : build de prod sans stats,
    `check-binary` (binaire plus récent que toutes les sources des deux
    dépôts, SHA + fichiers non commités), image, fenêtre QEMU en
    arrière-plan avec la console série dans `build.qemu/serial.log` ; `stop`
    l'arrête ; `run` pour la console série interactive.
  - `headless` / `all` : boot sans fenêtre, captures PNG de l'écran émulé par
    le moniteur QEMU et résumé de la console (disposition fb choisie,
    `drzengine frame stats`, crash). A servi à valider le nouveau
    `DisplayFrame` de drzengine (plan PI_FB, lot 1) : page `road` correcte,
    chemin RGB565 sélectionné, app vivante 60 s.
- Option CMake `VA_BUILDROOT_COPY_TO_OVERLAY` (défaut ON, comportement
  inchangé) : la plateforme `BUILDROOT` copie le binaire dans l'overlay
  Buildroot après chaque build ; le harnais QEMU la passe à OFF pour que son
  binaire de test n'y atterrisse pas. Un premier build de test l'y avait
  copié ; l'overlay a été remis à l'identique (fichier extrait de
  `rootfs.ext2`, même contenu, même date), aucune image n'avait été
  régénérée.
- **TTS SAM câblé + lip-sync du Scout** (non validé visuellement — checkpoint
  `71852c9` ici, `4c29334` dans drzengine) :
  - `src/tts/SamMiniaudio.{h,cpp}` : `IDrzSam` sur `lib/sam` (enfin compilé,
    `CMakeLists.txt`) + miniaudio (u8 mono 22 050 Hz). `Say()` synthétise dans
    le thread appelant (quelques ms) et empile les échantillons dans une file
    que le callback audio vide ; plusieurs `Say()` s'enchaînent ; le buffer
    `malloc` de `SAMMain()` est libéré après copie ; texte non-ASCII → espace.
    Sans backend son, miniaudio retombe sur son device `Null` qui consomme la
    file en temps réel : `IsSpeaking()`/`GetLevel()` et donc la bouche
    fonctionnent même muets (cas du Pi aujourd'hui, `docs/audio-pi.md`).
    Hors de `src/vanassistant/` pour que `widgetbench` ne l'embarque pas.
  - `main.cpp` : instancie `SamMiniaudio`, `DrzSam::Set()` ; option
    `--say "texte"` (parlé après `Setup()`, même chemin que la console) ; le
    binding emscripten `Say()` passe par `DrzEngine::AppCommand()`.
  - `VanAssistantApp::Command()` (console PGE, F1) → `PageAssistant::Say()`
    → `IDrzSam::Say()`. `PageAssistant` n'a plus qu'un ctor `(IDrzSam*)`,
    nullable (bench) ; `BeforeSayCallback()` et le vieux code de test `MySam`
    supprimés.
  - Sous-titre : le `TextAnimator` du bas de page (bandeau noir, `solidmono8`)
    est enfin mis à jour et rendu ; `Say()` y empile le texte, qui se tape à
    l'écran pendant que la voix le dit. Les deux salutations pré-empilées dans
    `Load()` (« Hello, I am your assistant. » / « I am here to help you. »)
    sont retirées : elles n'étaient pas dites et auraient retardé de ~5 s
    l'affichage du premier `Say()`. Le widget démarre caché et ne dépile plus
    une file vide au premier `Update()` (c'était un `front()` sur une
    `std::queue` vide, indéfini, jusque-là masqué par ces salutations).
  - **`TTSTextAnimator`** (`pages/assistant/widgets/`, copie de `TextAnimator`
    qui reste dans l'arbre mais n'est plus utilisé) : le sous-titre n'a plus
    de file à lui, il affiche la phrase que le TTS est en train de jouer
    (`IDrzSam::GetCurrentText()` / `GetUtteranceId()`, la file du TTS est la
    seule) et **retient le TTS** sur cette phrase (`IDrzSam::Hold()`) tant
    qu'elle n'est pas entièrement tapée (même vitesse, 0,1 s/caractère) puis
    affichée 1,5 s : le texte ne s'efface jamais pendant la lecture, la
    phrase suivante ne démarre qu'ensuite, et les deux ne dérivent plus.
    File vide → le bandeau se cache. Le `Hold` est un bail de 500 ms renouvelé
    à chaque frame (`SamMiniaudio::HOLD_LEASE_MS`) : si on quitte la page
    assistant pendant une phrase, le TTS enchaîne quand même (vérifié : phrase
    envoyée depuis la page route, jouée pendant l'absence). `PageAssistant::Say()`
    ne nourrit plus le widget. `SamMiniaudio` garde une file de phrases
    (texte + échantillons + 150 ms de blanc) au lieu d'un seul tampon.
  - Série : `VanAssistantApp::ProcessJ7SayTextPacketData()` (handler vide
    jusque-là) appelle `assistantPage->Say()` — copie bornée par `len` et
    `strnlen`, le texte n'étant pas forcément terminé par NUL sur le fil.
    Avec la console, c'est la seule source de parole : plus aucun texte codé
    en dur. Protocole v1 uniquement ; la version CAN reste au plan.
  - Au repos, la bouche du Scout n'est pas fermée : elle erre doucement, au
    hasard, entre 5 % et 20 % d'ouverture (`Scout::_updateIdleJaw()`,
    `IDLE_JAW_MIN/MAX`, un déplacement lissé de 0,4 à 1,2 s à chaque fois) —
    l'esprit de l'ancienne oscillation, en bien plus discret et basé sur le
    temps. La voix prend le dessus dès qu'elle ouvre plus que l'errance.
  - Lip-sync : `PageAssistant::Update()` passe `sam->GetLevel()` (pic des
    40 ms à venir, normalisé) à `Scout::SetVoiceLevel()` ; la mâchoire suit
    instantanément à l'ouverture et se referme à 6/s.

### Corrigé
- Curseur du sous-titre (`TextAnimator`) : `cursorHeight` passait 16 pour
  `Solid_Mono8pt7b` (ascent 13, capitales 11 rangs), il dépassait de 3 px
  au-dessus de la boîte de ligne. Passé à 11 : il couvre exactement les
  capitales (`y+2..y+12`), le calcul `y + GetFontAscent() - cursorHeight` de
  `DrawCursor` était déjà le bon.
- La page sous la console PGE (F1) réagissait aux lettres tapées dedans (et un
  « q » quittait l'app) — corrigé côté moteur (`DrzEngine_PGE::GetKey()` rend
  un bouton inactif tant que la console est ouverte, voir le changelog de
  drzengine).
- `ScoutJawModel` : le mapping de `SetOpening()` était inversé (0 donnait
  l'angle -0,2 rad, qui **ouvre** la bouche — pipeline en vecteurs-ligne,
  `y' = y·cos a + z·sin a`, +y vers le bas) et `Update()` faisait osciller la
  mâchoire toute seule de ±0,001 rad/frame (dépendant du framerate), ce qui
  masquait l'inversion. Désormais 0 = mesh au repos (fermée), 1 = -0,25 rad
  (grande ouverte), aucune animation propre.

### Ajouté
- **`docs/audio-pi.md`** — état des lieux du TTS SAM + miniaudio sur le
  Raspberry Pi Zero W, référencé depuis le prompt (§1, §4, §12, §13),
  `CLAUDE.md` et le README. Contenu : ce qui existe dans le code (interface
  `IDrzSam` seule, `PageAssistant` construit sans `IDrzSam`, deux copies
  divergentes de SAM — `lib/sam` non compilé et la démo
  `test_projects/test_samminiaudio` qui parle), l'historique git du sujet
  (port juin 2024, implémentation perdue au refacto moteur d'août 2024,
  démo du 2025-08-03), la chaîne audio cible et la marche à suivre.
  Vérification du jour : SAM + miniaudio cross-compilés avec la toolchain
  Buildroot et exécutés sous `qemu-arm-static` contre `output/target` —
  synthèse OK (47 082 échantillons pour « Hello, I am your assistant »),
  mais backend miniaudio `Null` faute de `libasound.so.2` dans le rootfs.
  Le kernel a déjà `snd-bcm2835`, `snd-usb-audio` et l'I2S PCM5102A en
  modules, aucun n'est chargé au boot, `config.txt` n'a pas
  `dtparam=audio=on`, et le Zero W n'a pas de sortie physique (PWM
  `audremap`, DAC I2S ou USB à choisir). Pièges relevés dans la lib :
  état global non réentrant, `malloc(220 Ko)` jamais libéré à chaque
  `SAMMain()`, `bufferpos` en 1/50 d'échantillon, `int debug` à fournir.
- **`test_projects/test_samminiaudio/main.cpp`** réécrit en banc d'essai
  « `Say()` bloque-t-il la boucle de rendu ? » : balle qui rebondit et
  spinner en continu, graphe du temps de frame (1 colonne par frame, ligne
  rouge à 33 ms), compteur de frames > 40 ms, chrono autour de `Say()`,
  mâchoire pilotée par la lecture audio réelle (`pos` vs
  `GetBufferLength()/50`), touches ESPACE/1/2/3 pour quatre longueurs de
  phrase, `--auto [s]` pour dérouler sans clavier et `--dump f.ppm` pour
  enregistrer une frame. Mesure sur le desktop (WSLg, backend PulseAudio) :
  la synthèse est synchrone mais coûte 0,3 à 1,1 ms selon la longueur du
  texte, la lecture est dans un thread — 0 frame > 40 ms sur 7 000 frames.
  À refaire sur le Pi Zero W (ARM11, sans FPU vectorielle) avant de conclure.
- **`CLAUDE.md`** à la racine — il n'y en avait pas : Claude Code ne charge
  pas `.github/prompts/*.prompt.md` (format Copilot), donc le contexte projet
  n'était atteint que via les skills, et les règles de travail convenues
  (changelog sous `[Non publié]`, tag `checkpoint` dans les deux dépôts avant
  un lot de modifs, plan CAN sans code tant que la spec n'est pas gelée,
  `widgetbench --dump` pour regarder une page sans X11) ne vivaient que dans
  la mémoire privée de l'agent. Le fichier porte ces règles, le renvoi au
  prompt et aux skills, le contrat `DrawText` (haut de ligne) et l'état réel
  du code (TTS non câblé, série partiellement décodée, `S01a_vanassistant`
  sans `--serial`, page `settings` inexistante, bugs des cibles `deploy`).

- **Revue de code de l'app (2026-09-14) → deux plans de suivi**, sans
  modification de code :
  - `docs/plan_bugfixes.md` : 13 bugs (B1-B13) avec fichier:ligne, symptôme,
    preuve, correctif et méthode de validation, répartis en lots A (image
    inchangée, `--verify`), B (rendu modifié, validation visuelle) et C
    (série, règle 3). Deux confirmés : `AsmText::GetLine` lit hors tampon sur
    les lignes ne contenant que des espaces (ASan, `AsmText.h:53`) ; le trip
    du compteur, accumulé en `float` et tronqué (`tripDistance*10`), affiche
    une valeur fausse dès la 24ᵉ incrémentation (`DistanceWidget.h:217`,
    `PageRoad.cpp:127`). Les autres à la lecture : `backTimer` en `uint8_t`
    (`PageMenu`), machine à états d'`AnimatedDigitalCounter`, cap 360,0 du
    compas, jauge sans clamp, `memcpy` série sans garde de longueur, yeux du
    Scout qui écrasent la pose de la tête, animation de tête saturée à
    0,03° (à trancher), double `Load()` latent de `WidgetScoutScene3d`,
    angles non bornés, log stdout par frame, couleur ignorée.
  - `docs/plan_refacto.md` : code mort (`speedmask.h` : 404 Ko de source et
    101 Ko de rodata pour un sprite jamais dessiné, 3 sprites et 8 fontes
    non inclus, `TextAnimator.h`, `WidgetMenuItem.h`/`WidgetSpeed.h` à
    include cassé, `Road.h`, `PagePark.cpp` vide, membres et fonctions
    inutilisés) ; avertissements `-Wall -Wextra` (24 `-Wreorder`,
    8 `-Wsign-compare`, 4 `-Wmissing-field-initializers`,
    2 `-Wclass-memaccess`) ; structure (`PageAssistant` n'enregistre pas ses
    widgets → `widgetbench` ne ventile rien, wrappers vides des `Scene3d`,
    `gfx` redéclaré dans 4 widgets, convention `Clear(BLACK)`) ; lisibilité
    (membres du menu nommés à l'envers de leur libellé, ctors à 13
    paramètres, 3 copies des animateurs texte, `#define` et `320/240` en
    dur, `using namespace` dans tous les headers) ; refactos à gain
    (template pour `SerialProtocol`, `Periodic` pour 7 compteurs, table des
    8 voyants, RNG du Scout, `unique_ptr`, CMake dédupliqué et `-O2` forcé
    en Debug) ; note C++20 sur les initialiseurs désignés.
  Ordre d'exécution et règles (checkpoint, `--verify`, règle 3) dans chaque
  plan ; `CLAUDE.md` et le prompt y renvoient.

### Modifié
- **`PageAssistant` nettoyée** : retrait du code de debug mort
  (`ToggleDebug`, `DbgNextTriangle` / `DbgPrevTriangle`, `DrawTitle` vide,
  `bShowDebug`, sans appelant) et des blocs commentés, fichier reformaté.
  Rendu inchangé ; compile en `linux_x11`, `linux_fb` et `buildroot`.
- **Documentation et prompts réalignés sur le code** (audit du 2026-09-14,
  doc seulement — les bugs de code relevés ne sont pas corrigés) :
  - `.github/prompts/vanassistant.prompt.md` : §1 le TTS SAM est « prévu,
    pas câblé » (`lib/sam` non compilé) ; §4 arborescence avec `CLAUDE.md`,
    `CHANGELOG.md`, `docs/`, `.claude/`, `tools/make_sprite_header.py` ; §5
    `DisplayPage` tel qu'il est (`Activate` pure, `AddWidget`/`GetWidgets`,
    dans `DisplayPageManager.h`), navigation réelle (K1..K4 → menu,
    `BACK_TIMER`, `GoToPage("settings")` vers une page inexistante) ; §6
    état réel du décodage série (`ReadSerial()` ne dispatche pas les Victron,
    handlers vides, pas de framing/CRC, renvoi au plan CAN) ; §7 contrat
    `DrawText` = haut de ligne + `GetFontAscent()`, J7 = caisse + 4 roues,
    `Model::color`, `Load()` jamais depuis un constructeur ; §9 WASM via
    `emcmake` sans toolchain file (contredisait le README et
    `va_build_all.sh`) ; §12 `find_package(PNG)` seulement sur 4 plateformes,
    variable morte `FBGRAPHICS_LIB_DIR`, bugs des cibles `deploy` (args
    positionnels, `PI_X11` copie `pi_fb`) ; §13 `S01a_vanassistant` lance
    l'app sans `--serial`, aucun getty ni console sur l'UART ; §14 les
    firmwares ont des copies divergentes du protocole (renvoi plan CAN
    §1.3) ; §15 table des outils avec `gfx3d-bench`, `widget-bench`,
    `common/`, `make_sprite_header.py` retrouvé dans `tools/` ; §16 vrais
    usages de `font2h` (`<ttf> <pt> <first> <last>`) et `png2h`, `AddWidget`
    dans `Load()`, re-configurer cmake après un nouveau `.cpp` ; §17 six
    interdits de plus (offsets `DrawText`, painter's algorithm, pages
    recréées dans widget-bench, code CAN, gains < 3 %).
  - `README.md` : `make deploy` ne configure pas le port série (args
    positionnels ignorés par `main.cpp`) et `PI_X11` copie le mauvais
    binaire ; binaires `gfx3dbench`/`widgetbench` dans la liste des outils,
    configure autonome des deux bancs, `--dump` pour voir une page sans
    fenêtre ; usage réel de `font2h` à la place du « #TODO » ; SAM non
    compilé ; nouvelle section *Documentation* qui recense `CLAUDE.md`, le
    prompt, le changelog, le plan CAN, les skills et les docs drzengine.
  - Skills : `vanassistant-widget-bench` — étape de configure manquante
    (`cmake -S tools/widget-bench -B tools/build.widgetbench`), options
    `--width/--height`/`--label`, section « Regarder une page sans X11 »
    (format `ImageRecord`, conversion PNG en pur Python, « BACK IN n » sur
    les premières frames de `menu`) ; `vanassistant-gfx3d-bench` — options
    `--dump`/`--verify`/`--direct`, profil de référence périmé (0,36 ms du
    2026-09-10) remplacé par l'historique 0,318 → 0,227 → 0,211 ms avec la
    décomposition géométrie/fill du changelog drzengine ;
    `vanassistant-build-all` et `vanassistant-buildroot` — numéros de ligne
    du `CMakeLists.txt` faux remplacés par les noms de blocs, et pour
    buildroot la vérification « le port série reçoit bien » retirée puisque
    l'app n'ouvre pas l'UART en production.
  - `.github/prompts/testprompt.prompt.md` marqué obsolète (cite `lib/fb` et
    `wasm/serve.py`, ignore les bancs, les skills et le plan CAN).
  - `drzengine/CLAUDE.md` (dépôt drzengine, hors changelog là-bas par
    règle) : README « tmp-refacto » et « pending diff » / `IDrzSam` « in the
    working tree » retirés, `GetPixelBuffer()` documenté dans l'architecture,
    baseline perf périmée remplacée par le même historique, état 0.1.0 et
    renvoi au plan CAN.
- **Docs réalignées sur le TTS câblé** (elles décrivaient encore l'état
  d'avant `e1899f0`) : `CLAUDE.md` « État du code » (SAM compilé,
  `src/tts/SamMiniaudio`, chemins d'entrée console/`--say`/`J7_SAY_TEXT`,
  lip-sync et sous-titre, backend `Null` sur le Pi) ; prompt projet §1, §4
  (arborescence : `src/tts/`, les deux plans), §6 (seul `J7_SAY_TEXT` est
  traité), §12 (où vit SAM et pourquoi hors de `src/vanassistant/`) ;
  `docs/audio-pi.md` résumé, tableau §1 (ligne `SamMiniaudio`, `IDrzSam`
  complet, `lib/sam` compilé, miniaudio compilé) et §5 étapes 1-3 barrées
  avec ce qui a été fait à la place (la copie de SAM retenue est `lib/sam`,
  pas celle de la démo ; file + `GetCurrentText()`/`Hold()` au lieu d'un
  callback) ; `README.md` section « Text-to-speech (SAM) » (`--say`, console
  F1, backend `Null` sur le Pi) à la place de « SAM is not compiled ».
- Page menu : le compte à rebours `BACK IN n` est centré horizontalement
  (`src/vanassistant/PageMenu.cpp`), via `GetTextBounds` comme les autres
  widgets, au lieu d'être collé en haut à gauche.
- Page menu : les vitres du J7 3D (pare-brise, lunette arrière, deux vitres
  de portière) sont en gris très foncé (`J7BodyModel::WINDOW_COLOR`,
  `src/vanassistant/pages/menu/models/J7Model.h`). `models/J7_body.obj` n'a
  ni matériaux ni groupes : les vitres sont des coques séparées du reste de
  la carrosserie, repérées par leur boîte englobante dans le repère du corps
  (même principe que la jante des roues). 344 triangles sur 1456.

---

## 2026-09-12

Sessions du 10 au 12 septembre 2026.

### Corrigé
- **`DrawText` : `y` est désormais le haut du texte, plus la ligne de base.**
  Le rastériseur de `DrzGraphics` (`drzengine/src/DrzGraphics.cpp`) est un
  portage d'Adafruit GFX où le curseur est la *baseline* : chaque glyphe est
  dessiné à `y + yOffset` avec `yOffset < 0` (−10 pour les majuscules de
  `Solid_Mono8pt7b`). `DrawText("BACK IN 5", 0, 0)` sur la page `menu`
  peignait donc les lignes −10..0 — une seule visible — et tous les autres
  appelants compensaient à la main (`+ bounds.h`, `+ 60`, `- 2`, `18`), de
  façon incohérente (`WidgetMenuItem`/`WidgetSpeed` traitaient déjà `y`
  comme le haut et dessinaient ~11 px trop haut). Prouvé par un harnais qui
  compile `DrzGraphics.cpp` contre un backend enregistreur : avant,
  189 pixels dont 32 visibles ; après, 189/189. Côté moteur, `DrawText` et
  `GetTextBounds` décalent le curseur de `GetFontAscent()` (nouveau, max de
  `-yOffset` sur la police, mis en cache) : la position verticale ne dépend
  que de la police, jamais de la chaîne, donc une valeur qui change
  (vitesse, compte à rebours) ne saute pas. Contrat documenté dans
  `drzengine/docs/text-rendering.md`. Appelants nettoyés :
  - `PageMenu` : « BACK IN n » enfin visible en haut de l'écran (lignes 2–12).
  - `MenuItemWidget` : `height/2 + h/2` → `(height - h)/2 - bounds.y` ;
    libellés 1 px plus haut et 1 px plus à gauche (encre centrée exactement).
  - `CompassWidget` : `+ bounds.h` → `- bounds.y` (encre calée sur
    `compassHeadingWidgetY`, 1 px plus haut).
  - `SpeedometerWidget` : les offsets `-19`/`+22` selon le nombre de chiffres
    sont remplacés par un calage à droite sur la position d'une vitesse à
    deux chiffres centrée (le chiffre des unités ne bouge pas en passant à
    100) — colonnes identiques à avant, 2 px plus haut (`+60` supprimé).
  - `VerticalTextAnimator` : la ligne *i* occupe la bande
    `[lineHeight·i, lineHeight·(i+1))` au lieu d'une baseline à
    `lineHeight·(i+1)` ; curseur posé sur la baseline via `GetFontAscent()`
    (bas du curseur aligné sur le bas des majuscules — la première version
    de `GetFontAscent()` comptait une ligne de moins et le curseur finissait
    1 px trop haut, corrigé côté moteur sans toucher aux appelants).
    Conséquence : le texte de la page `assistant` commence à `y = 0` (la marge
    de 4 px d'avant était un artefact de la sémantique baseline ; remettre
    `rectY = 4` dans `PageAssistant` si on la veut) et le curseur de 6 px
    dépasse d'1 px au-dessus de l'ascent de 5 px de `solidmono4`.
  - `TextAnimator` (non rendu aujourd'hui) : `xOffset`/`yOffset` n'étaient
    **jamais initialisés** ; ils le sont depuis `x`/`y`, `y` devient le haut
    de la ligne (`PageAssistant` passe `H - 20` au lieu de `H - 6`, même
    rendu).
  - `PageAssistant::DrawFPS` : `y = 18` → `y = 4` (même marge qu'en x).
  - `WidgetMenuItem`/`WidgetSpeed` (`pages/common/`, non compilés) : formule
    de centrage alignée sur `MenuItemWidget`.
  Deux bugs moteur corrigés au passage : `_drawChar(uint16_t x, uint16_t y)`
  faisait disparaître entièrement un texte à coordonnée négative (−1 →
  65535) au lieu de le clipper ; `GetTextBounds("")` renvoyait de la mémoire
  non initialisée (les animateurs l'appellent à chaque première frame de
  ligne).
- **La caisse du J7 était dessinée deux fois.** `WidgetJ7Scene3d` appelait
  `Load()` dans son constructeur, et `DisplayPageManager::Load()`
  (`drzengine/src/DisplayPageManager.cpp:24`) le rappelle sur chaque widget de
  chaque page : les cinq modèles étaient ajoutés deux fois à la scène, soit
  2912 triangles par frame au lieu de 1456. L'appel du constructeur est retiré
  et `Load()` fait `Clear()` d'abord. Résultat sur la page `menu`
  (`widgetbench --page menu --frames 1000 --dt 16.667`) : 0,367 → 0,305 ms
  **avec** les 656 triangles des roues en plus.
- **`tools/obj-viewer`** — l'outil est réparé pour servir de banc de test du
  pipeline 3D de drzengine, isolé de vanassistant :
  - La direction du soleil était passée en argument `pos` de
    `SetLightSource(slot, type, col, pos, dir, param)` au lieu de `dir`. Le
    chemin directionnel ne lit que `lights[i].dir`, qui gardait donc sa valeur
    par défaut `{0,0,1}` — orientée à l'opposé de la caméra, ce qui clampait à
    noir toutes les faces avant.
  - `RENDER_CULL_CW` ajouté à l'appel `Render()`, qui redéfinissait les flags
    sans reprendre le culling présent dans le défaut de la signature. Le viewer
    dessinait donc aussi l'intérieur du maillage.
  - Suppression du `std::cout << line` qui recrachait tout le fichier OBJ ligne
    par ligne au chargement.
- **Rendu 3D du J7 dans le menu** — `SceneWidget`
  (`src/vanassistant/pages/common/widgets/SceneWidget.h`) est réécrit pour
  déléguer à `GFX3D::PipeLine` de drzengine au lieu de rastériser lui-même.
  L'interface publique est inchangée : `WidgetJ7Scene3d` et
  `WidgetScoutScene3d` n'ont pas bougé.

  L'ancien rendu était un painter's algorithm **sans depth buffer** : tri des
  triangles par profondeur du centroïde puis `gfx->FillTriangle()` en aplat.
  Deux triangles qui s'interpénètrent n'ont aucun ordre correct, quel que soit
  le critère de tri. Mesuré en rastérisant le J7 des deux façons et en comptant
  les pixels divergents : **3,1 % du modèle mal rendu** (de 0,7 % à 4,0 % selon
  l'angle de vue, d'où le scintillement pendant la rotation). Le pipeline
  moteur fait le même travail avec test de profondeur par pixel, clipping
  near-plane et rastériseur scanline.

  L'export OBJ a été vérifié et mis hors de cause à deux niveaux : le fichier
  (`models/J7_body.obj`) a un winding uniforme — 0 arête incohérente sur 2302,
  volume signé positif donc normales sortantes — et sa conversion hardcodée
  (`pages/menu/models/J7Model.h`) correspond exactement au fichier : 857
  sommets identiques aux arrondis près, 1456 faces identiques en ordre et en
  winding, indices tous dans les bornes.

  Trois bugs corrigés au passage dans l'ancien rendu avant son remplacement
  (`dp` d'éclairage non clampé repassant en positif par wrap `uint8_t` et
  éclairant des faces qui devaient être noires, `vCamera` jamais initialisée
  donc test de backface sur mémoire indéterminée, tri sur le `z` post-division
  perspective au lieu du `z` view-space) sont sans objet désormais : le code
  concerné n'existe plus.

  Le rendu ne passe plus par `Matrix4x4::MultiplyVector` côté widget, ce qui
  contourne au passage l'incohérence de convention entre
  `CreateTranslationMatrix` (translation en colonne 3) et `MultiplyVector`
  (qui la lit en ligne 3).

### Modifié
- **Le curseur de `VerticalTextAnimator` clignote.** Le mécanisme existait
  (`cursorBlinkRate` = 0,2 s, `UpdateCursorBlink`) mais la garde
  `if (cursorVisible)` de `DrawCursor` était commentée. Réactivée, avec le
  comportement terminal : fixe pendant la frappe, clignotant pendant la pause
  de fin de ligne, en repartant de « visible ». Vérifié au bench (horloge
  virtuelle) : 12 frames allumé / 12 éteint à dt 16,667.
- **Widgets de la page `road` allégés** — 0,274 → 0,179 ms par frame
  (−35 %, `widgetbench --frames 1000 --compare`, x86 -O2, 320x240). Tout est
  vérifié bit-identique avec `--verify` sur `road` (1200 frames, dont le
  passage 9→0 du compteur) et `menu`, sauf le point 1 :
  1. `RoadWidget` (167 → 96 µs) : la barre de vitesse était 49 lignes 3D
     verticales par côté, blendées à alpha 64 ; là où la perspective les
     serrait, elles repassaient jusqu'à ~11 fois sur les mêmes pixels — c'est
     ce qui la faisait s'éclaircir vers l'horizon. Elle est maintenant dessinée
     ligne d'écran par ligne d'écran avec l'alpha qu'aurait laissé ce nombre de
     passages, recalculée seulement quand la vitesse change. Même traitement
     pour les lignes horizontales qui tombent sur la même ligne d'écran près de
     l'horizon. **Seul changement visible : le moiré des barres disparaît, le
     dégradé reste.** Le sprite J7 passe en `MASK` (son alpha est 0 ou 255).
  2. `SimpleVerticalGaugeWidget` (18 → 10 µs chacun) et les chiffres de
     `DistanceWidget` (38 → 29 µs) : masques et chiffres en `MASK` au lieu
     d'`ALPHA` — seul `counterdigitmask` a un vrai dégradé d'alpha et reste en
     `ALPHA`.
  3. `CompassWidget` et `DistanceWidget` : plus d'échantillonnage `PERIODIC`
     (deux modulos entiers par pixel — ~7000 divisions logicielles par frame
     sur ARM1176, qui n'a pas d'instruction de division). L'offset est replié
     une fois et la fenêtre dessinée en deux `DrawPartialSprite` normaux.
     Invisible sur x86, attendu sensible sur le Pi.
  4. `Starfield` : les étoiles hors écran (~92 % des 750) sont rejetées avant
     l'appel virtuel à `FillRect`, et la division `focalLength / z` n'est
     faite qu'une fois au lieu de trois. Le test de magnitude protège aussi
     la conversion `float → int` quand `z` approche 0.
  5. `SpeedometerWidget`, `MenuItemWidget`, `CompassWidget` : les mesures de
     texte (`GetTextBounds`, `std::to_string`) ne sont refaites que quand le
     texte change ; le speedometer en calculait une par frame sans la lire.
- **Pages 3D** : `DrzEngine_PGE::GetPixelBuffer()` implémenté côté drzengine
  (`5d25b9b`, voir son changelog) — `assistant` 0,162 → 0,110 ms (−32 %), `menu`
  0,306 → 0,280 ms (−8,5 %), image identique.
- **Documentation agent mise à jour** pour le nouveau pipeline et le banc de
  mesure :
  - `.github/prompts/vanassistant.prompt.md` §7 — la section 3D décrivait un
    rendu par « la classe `Model` de DrzEngine », ce qui n'est plus exact :
    elle documente maintenant le passage par `GFX3D::PipeLine`, le rôle
    d'adaptateur de `SceneWidget`, ses deux consommateurs, et la répartition
    `obj-viewer` (visuel) / `gfx3dbench` (perf). §4 — `gfx3d-bench` ajouté à
    l'arborescence.
  - `drzengine/CLAUDE.md` — nouvelle section *Performance* (outil, protocole,
    plancher de bruit, profil de référence). Corrections au passage : `gfx3d`
    n'est plus décrit comme « untracked in git », la section *The two 3D
    stacks* dit désormais que vanassistant a basculé sur `GFX3D`, et deux
    pièges sont documentés — l'incohérence de convention de `Matrix4x4`
    (`CreateTranslationMatrix` écrit en colonne 3, `MultiplyVector` lit en
    ligne 3) et l'absence d'initialiseurs de membres dans les structs valeur,
    à l'origine de quatre bugs de cette session.

### Validé
- Rendu 3D confirmé correct par l'utilisateur sur **LINUX_X11** après le
  portage sur `GFX3D::PipeLine` : page menu (J7, `WidgetJ7Scene3d`) et page
  assistant (Scout, `WidgetScoutScene3d`), les deux consommateurs de
  `SceneWidget`.
- Non revalidé à ce stade : `LINUX_FB`, `PI_X11`, `PI_FB`, `BUILDROOT`,
  `WASM`, `WIN`. Les binaires présents dans les `build.check.*/` datent d'avant
  ces modifications — relancer `vanassistant-build-all` avant de s'y fier.

### Ajouté
- **Couleur par modèle dans la scène 3D : pneus sombres, jantes claires.**
  `SceneWidget::AddModel()` écrivait `WHITE` en dur sur chaque triangle ; il
  prend maintenant la couleur du `triangleref` (`ref.color`), que
  `drz::Model` remplit depuis son nouveau membre `color` (drzengine,
  `DrzGraphics.h`). L'étage d'éclairage de GFX3D multiplie déjà la couleur
  de base par l'intensité, donc le contraste tient à tous les angles, et les
  trois sommets gardant la même valeur, le rastériseur reste sur son chemin
  plat — page `menu` mesurée à 0,308 ms, inchangée.
  - `J7WheelModel` pose `TYRE_COLOR = VERY_DARK_GREY` comme base, puis
    recolore en `RIM_COLOR = GREY` les triangles de la jante et du moyeu,
    reconnus dans la géométrie (face +x, rayon < 0,2 : les anneaux vont de
    0,048 à 0,195, le flanc du pneu monte à 0,246) — 82 triangles sur 164.
    Aucun fichier de modèle ni matériau ajouté.
  - La caisse et les modèles de Scout gardent le défaut `WHITE`.
- **Les quatre roues du J7 dans la scène 3D du menu.** `J7WheelModel`
  (`pages/menu/models/J7Model.h`) reçoit la géométrie de `models/J7_wheel.obj`
  (84 sommets / 164 triangles) et `J7::Update()` (`pages/menu/J7.h`) place les
  quatre instances aux positions relevées dans la scène Blender :
  x = ±0,539, y = +0,623, z = −0,935 (avant) / +0,703 (arrière). Les roues
  gauches sont tournées de 180° en Y pour présenter la jante vers l'extérieur
  (elle n'est que sur la face +x du maillage), avec le sens de rotation
  inversé pour rouler dans le même sens que les droites.
  - **Composition des matrices.** `drz::Model` ne porte qu'une rotation et une
    translation, que `SceneWidget` compose en « rotation autour de l'origine
    du modèle, puis translation ». Une roue a donc pour rotation
    `spin · orientation · rotation_caisse` (produit de vecteurs lignes, le
    facteur de gauche s'applique en premier) et pour translation son offset
    **tourné par la rotation de la caisse** — sinon les roues resteraient
    fixes pendant que le van tourne. L'ancien code faisait
    `rotation_caisse · spin`, ce qui aurait fait tourner les roues autour de
    l'axe X du monde au lieu de leur essieu.
  - **Vitesse constante** (`WHEEL_SPIN_RATE` = 2 rad/s, un tour en ~3 s ;
    3 rad/s jugé un peu rapide à l'écran), animation de menu indépendante de
    la vitesse réelle du van, sur décision du 2026-09-12.
    `SetSpeed()` / `isMoving`, jamais appelés, sont supprimés. `wheelYaw`
    (braquage des roues avant) reste à 0, rien ne le pilote.
  - Vérifié sur un tour complet du tourne-disque via `widgetbench --dump`
    (8 frames converties en PNG) : roues sous la caisse aux quatre positions,
    jantes dehors des deux côtés, aucun décrochage pendant la rotation.
- **`models/J7_wheel.obj`** — la roue du J7, extraite de l'objet `Circle` de
  l'export Blender `Van_Peugeot_J7(1).obj` (Blender 4.2, 26/02/2025, dossier
  Downloads). 84 sommets / 164 triangles : cylindre à 12 segments, pneu de
  rayon 0,245 et largeur 0,128, avec jante et moyeu sur la face **+x**. Une
  seule roue (avant droite), recentrée sur son axe (x = axe de l'essieu),
  dans le repère de `J7_body.obj` — pour les quatre positions il faut donc
  translater vers (±0,539 ; +0,623 ; −0,935) à l'avant et
  (±0,539 ; +0,623 ; +0,703) à l'arrière, et tourner les roues gauches de
  180° en Y pour mettre la jante dehors.
  - Cet export est retourné de 180° en X par rapport à `J7_body.obj` (y et z
    négatifs) : l'extraction applique `(x, −y, −z)`, une rotation propre qui
    conserve l'enroulement des faces.
  - L'export de juin 2024 (`Downloads/J7.obj`, celui de
    `test_projects/test_pgetinker/models/J7.obj`) contient les mêmes roues
    **avec les normales inversées** (volume signé de `Circle` = −0,088 contre
    +0,088 dans l'export 2025 et +7,77 pour `J7_body.obj`) : avec
    `RENDER_CULL_CW` elles se seraient rendues à l'envers. C'est la version
    2025 qui est bonne ; normales exportées et enroulement concordent sur les
    164 faces.
- **`gfx/Van_Peugeot_J7(1).blend`, `gfx/Van_Peugeot_J7_RenderSprites.blend`**
  — les sources Blender du J7 (caisse, roues, toit, vitres ; le second sert au
  rendu des sprites de la page Road), récupérées depuis Downloads. Le dépôt
  n'avait que les `.obj` exportés et les `.blend` de Scout.
- **`docs/plan-migration-canbus.md`** — plan de migration du protocole série
  J7 vers un bus CAN physique (« VA-Bus v2 »), en gardant le lien série pour
  la simulation locale et les outils. Document de planification uniquement,
  aucun code touché. Contenu : inventaire du protocole v1 et de ses défauts
  (trois copies divergentes de `SerialProtocol.h` — IMU 6 vs 9 floats,
  en-tête 8 octets sur ARM/x86 vs 5 attendus sur AVR —, absence de framing
  et de CRC, Victron avec `std::string` non sérialisable, hub ATmega qui
  copie `imuData` dans le paquet dashboard), capacités CAN de chaque nœud
  (le kernel `bcmrpi` du Pi a déjà `CAN`/`MCP251X`/`SLCAN`/`VCAN` en
  modules, l'ESP32-S3 a un contrôleur TWAI natif, l'ATmega2560 nécessite un
  MCP2515), architecture cible « la trame CAN est l'unité commune, SLCAN est
  le binding série » avec une interface `IDrzCan` dans drzengine, plan
  d'adressage et catalogue des messages v2 (IDs, signaux, échelles,
  périodes), source de vérité unique en DBC + C généré par `cantools`,
  stratégie de simulation (`vcan0`, `canplayer`, pty `socat`), six phases
  avec critères de sortie, risques, et douze décisions ouvertes à trancher.
- **`tools/widget-bench`** — banc de mesure headless du système de widgets,
  page par page et widget par widget.
  - C'est un **second `main()` par-dessus les sources de l'app**, pas une
    réimplémentation : son CMakeLists compile `src/vanassistant/*.cpp` et il
    appelle `VanAssistantApp::Setup()`. Les pages, widgets et polices mesurés
    sont donc ceux que l'app construit ; un harnais qui les aurait reconstruits
    aurait dérivé et fini par mesurer autre chose.
  - **Headless sans aucun artifice** : olcPixelGameEngine crée sa fenêtre dans
    `Start()`, pas dans `Construct()`, et `DrzEngine_PGE::Setup()` n'appelle que
    `Construct()`. Il suffit de donner à PGE un `olc::Sprite` à nous comme
    cible de dessin. En pilotant `DrzEngine::Loop()` plutôt que
    `DrzEngine::Start()`, il n'y a ni fenêtre, ni vsync, ni coût de
    présentation dans les chiffres, et le delta de frame est choisi.
  - **Balayage automatique des pages** : `DisplayPageManager::GoToPage(nom)`
    existait déjà et les pages sont nommées, donc aucune interaction n'est
    nécessaire — un seul lancement mesure les quatre.
  - **Détail par widget** en une passe unique. Une première version mesurait la
    frame puis refaisait une passe pour le détail ; sur la page menu les deux
    divergeaient de 20 %, parce que les widgets s'animent et que la seconde
    passe couvrait donc un autre segment de l'animation. Une seule passe fait
    que le détail totalise la frame dont il provient.
  - **Trois verrous de déterminisme**, tous dans l'outil, aucun dans l'app :
    entrées inertes (`PageRoad::ReadInputs()` saute vers « menu » dès que
    K1..K4 est pressée, ce qui déplacerait la page en pleine mesure) ; horloge
    virtuelle installée par `DrzEngine::Set()` (les deux `TextAnimator`
    pilotent leur état depuis `Now()`, une horloge murale) ; `std::srand` par
    page.
  - `--list`, `--page`, `--frames`, `--warmup`, `--dt`, `--seed`,
    `--no-breakdown`, `--json`, `--compare`, `--dump`, `--verify`, `--label`.
  - Écart run-à-run mesuré : ~2 % à 1000 frames. Les deltas se lisent **par
    page** : les pages vont de 0,005 à 0,37 ms, donc une médiane agrégée masque
    une page qui ralentit pendant qu'une autre accélère.
- **Skill `vanassistant-widget-bench`** — porte le protocole de mesure des
  widgets, le plancher de bruit, le profil de référence et la limite de
  reproductibilité ci-dessous.
- **`tools/common/bench_common.h`** — plomberie de mesure partagée entre
  `gfx3d-bench` et `widget-bench` : statistiques, enregistrement et diff
  d'image, lecture de baseline, plancher de bruit. `gfx3d-bench` y a été
  basculé et passe de ~600 à 418 lignes ; vérifié identique après bascule
  (`--verify` rapporte exactement les mêmes 3933 pixels d'écart, delta 1).

### Connu
- **La page assistant n'est pas reproductible.**
  `Scout::InitializeRandomGenerator()` (`pages/assistant/Scout.h`) sème un
  `std::default_random_engine` depuis `std::random_device`, une source
  d'entropie que `std::srand` n'atteint pas ; le modèle en tire une gigue à
  chaque frame. La page dessine donc autre chose à chaque lancement :
  `widget-bench --verify` la signale toujours comme changée, et ses temps
  bougent de quelques pour cent d'un run à l'autre. Les trois autres pages sont
  bit-identiques d'un run à l'autre. Corriger demanderait de semer ce
  générateur depuis `DrzEngine::Get()->GetRandomFloat()` — changement de
  comportement de l'app, non appliqué.
- **`park` et `assistant` déclarent zéro widget** : leurs widgets existent mais
  ne passent pas par `AddWidget()`, donc `DisplayPageManager` ne les met à jour
  ni ne les rend — leurs pages le font elles-mêmes dans `Render()`. Le détail
  par widget est vide pour elles, et `isVisible` n'a aucun effet sur elles.
- **`DisplayPage::GetWidgets()` retourne par valeur** : `DisplayPageManager`
  l'appelle dans `Update()` et dans `Render()`, soit deux copies de vecteur par
  frame juste pour itérer. Une référence const suffirait.

- **`tools/gfx3d-bench`** — banc de mesure headless du pipeline 3D de
  drzengine, utilisable sans intervention pour chiffrer une optimisation.
  `obj-viewer` ne pouvait pas servir à ça : appli X11 interactive qui ne se
  termine jamais, ne chronomètre rien, et fait avancer sa rotation depuis
  l'horloge murale — deux runs ne rendent donc jamais les mêmes frames.
  - Pilote le **vrai** `GFX3D::PipeLine` contre un `IDrzGraphics` headless
    qui écrit dans un tableau de pixels. Pas de display, pas de présentation
    X11 : la mesure ne couvre que le moteur. `DrawPixel` est implémenté pour
    de vrai (test de bornes + écriture) et non stubbé, sinon le coût de
    l'appel virtuel par pixel — précisément ce qu'une optimisation viserait —
    disparaîtrait de la mesure.
  - **Charge déterministe** : un tour complet réparti sur `--frames`, donc
    deux runs de mêmes arguments soumettent exactement la même géométrie
    (vérifié : 522.4 triangles et 9555.9 pixels identiques d'un run à l'autre).
  - Sortie : moyenne/médiane/min/max/p95/écart-type du temps de frame, FPS,
    triangles/s, pixels/frame, et séparation `clear` / `render`.
  - `--json` écrit le résultat, `--compare` le rejoue contre une baseline et
    affiche les deltas en pourcentage.
  - **Plancher de bruit mesuré** : l'écart run-à-run de la médiane est de
    ~8 % à 240 frames et ~3 % à 1000. Les défauts sont donc à 1000 frames
    (~0,4 s) et `--compare` marque `(noise)` tout delta sous 3 %.
  - **`--dump` / `--verify`** : vérification d'image. Une optimisation qui
    accélère le pipeline mais change ce qu'il dessine est une régression, pas
    un gain — et le bench ne mesurait que le temps. `--dump` enregistre un
    hash FNV-1a de chaque frame mesurée plus 8 frames complètes ; `--verify`
    rejoue et diffe. Le hash attrape n'importe quel changement, les frames
    complètes disent de *combien* : réordonner des opérations flottantes
    déplace légitimement quelques bits de poids faible (delta ≤ 1), un cull
    ou un test de profondeur cassé déplace des milliers de pixels. Sortie
    non nulle si l'image a bougé, pour qu'un script puisse refuser la modif.
  - **`--direct`** : fait écrire le rasteriseur directement dans le tampon de
    pixels (via `IDrzGraphics::GetPixelBuffer()`) au lieu d'appeler `DrawPixel`
    par pixel, pour chiffrer ce que coûte cet appel virtuel. Aucun backend réel
    ne l'implémente pour l'instant, donc le défaut mesure bien le chemin que
    l'app emprunte.
  - Options : `--width/--height`, `--frames`, `--warmup`, `--flags`
    (`wire,flat,textured,depth,lights,cull_cw,cull_ccw`), `--label`,
    `--dump`, `--verify`, `--direct`.
- **Skill `vanassistant-gfx3d-bench`**
  (`.claude/skills/vanassistant-gfx3d-bench/SKILL.md`) — porte le *protocole*
  de mesure, pas la description de l'outil : baseline avant modification,
  rebuild, `--compare`, et surtout la règle du plancher de bruit (un gain
  annoncé sous 3 % n'est pas un gain). Sans ça un agent lance le bench une
  fois avant et une fois après et conclut à une victoire sur du bruit.
  Rappelle aussi la répartition des rôles : `obj-viewer` pour le contrôle
  visuel, `gfx3d-bench` pour le chiffre, jamais l'inverse.

### Validé
- **Profil de performance du pipeline au 2026-09-10**, J7 (1456 triangles
  soumis, ~522 rastérisés/frame après culling), x86_64, `-O2` :
  - 320x240 : médiane 0,36 ms, ~2600 FPS, 9578 px/frame.
  - Balayage de résolution (160x120 → 800x600) : le coût se décompose en
    **~0,22 ms de géométrie fixe** (transformation, culling, clipping des
    1456 triangles) et **~0,019 µs/pixel** de remplissage. À 320x240, la cible
    réelle de l'app, le pipeline est donc à peu près **55 % géométrie /
    45 % fill** — une optimisation du rastériseur seul ne peut pas gagner plus
    de la moitié du temps de frame.
  - Coût des flags : l'éclairage est gratuit (0,293 vs 0,297 ms, dans le
    bruit). Retirer `cull_cw` fait passer la frame de 0,293 à 0,703 ms pour
    seulement +37 % de pixels — le surcoût vient des ~934 triangles
    supplémentaires traversant transformation et clipping, pas du remplissage.

### Ajouté
- **Skill `vanassistant-wasm-serve`** (`.claude/skills/vanassistant-wasm-serve/SKILL.md`)
  et wrapper `.claude/scripts/va_wasm_serve.sh` — sert le build WASM pour test
  navigateur, en local ou depuis un autre appareil du réseau :
  - Sous-commandes : `start [port]`, `stop`, `status`, `url`, `lan`.
  - Sert directement le répertoire de build (`build.wasm/` prioritaire, sinon
    `build.check.wasm/`), donc URL `/vanassistant.html` et pas d'exposition du
    dépôt entier sur le réseau.
  - `lan` documente les deux voies d'accès LAN sous WSL2 en mode NAT
    (portproxy `netsh` ponctuel, ou `networkingMode=mirrored` durable) sans
    les appliquer — modification réseau à la main de l'utilisateur.
- **`DrzSerial_Null`** (`~/dev/drzengine/include/DrzSerial_Null.h`, hors repo) —
  implémentation no-op d'`IDrzSerial` pour les plateformes sans port série.
  Le `#include <DrzSerial_Null.h>` sous `__EMSCRIPTEN__` existait dans
  `DrzEngine_PGE.cpp` mais le header n'avait jamais été écrit : le build WASM
  était donc cassé. Instanciée dans la branche `#elif __EMSCRIPTEN__` du
  constructeur, qui ne créait aucun backend série et laissait
  `DrzSerial::Get()` à `nullptr`.

### Corrigé
- **Build WASM réparé** (`CMakeLists.txt`) — il ne compilait plus du tout :
  - `-sUSE_LIBPNG=1` et `-pthread` passés via `add_compile_options()` avant
    l'`add_subdirectory()` de DRZENGINE. Ils n'étaient présents qu'en
    `LINK_FLAGS` (et en `target_compile_options` de la seule cible app), donc
    le port libpng n'était jamais construit — `<png.h>` introuvable — et
    drzengine se compilait sans `-pthread`, en désaccord d'ABI avec l'app.
  - Coquille `-s -pthread` dans les `LINK_FLAGS` : le `-s` consommait
    `-pthread` comme argument.
  - Le `.html` vient désormais de la propriété `SUFFIX` et non d'`OUTPUT_NAME` :
    emscripten ajoutant son propre suffixe `.js`, la sortie était
    `vanassistant.html.js` et emcc n'émettait jamais la page shell.
  - `--shell-file` référencé via `${CMAKE_SOURCE_DIR}` au lieu de `../wasm/`,
    qui dépendait de la profondeur du répertoire de build.
- **`va_build_all.sh` rapportait toujours `BUILD OK`** — `rc=$?` capturait le
  statut du bloc `{ … }`, c'est-à-dire celui du `set +x` final (toujours 0) :
  aucune cible ne pouvait être signalée en échec. Bloc converti en sous-shell
  `( … )` avec `set -ex`, le statut est celui du `cmake --build`.
- **`README.md` remis d'aplomb** — les instructions de build étaient fausses sur
  plusieurs points, chacun vérifié contre `CMakeLists.txt` et l'arbre :
  - `-DPLATFORM=PIOS` n'existe pas (plateformes valides : `LINUX_X11`,
    `LINUX_FB`, `PI_X11`, `PI_FB`, `BUILDROOT`, `WASM`, `WIN`) → `PI_FB`.
  - `-CMAKE_TOOLCHAIN_FILE` (simple tiret, donc ignoré par cmake) → `-D…`,
    et suppression du toolchain file côté WASM, qu'`emcmake` fournit déjà.
  - `wasm/serve.py` → `wasmserve.py` ; ajout de la raison d'être du serveur
    (COOP/COEP pour `SharedArrayBuffer`, MIME `application/wasm`).
  - `./vanassistant.x11` → `./vanassistant.linux_x11` ; ajout de la règle de
    nommage `vanassistant.<platform en minuscules>` et du tableau des cibles.
  - `scripts/deploy_pi.sh` et `scripts/make_img.sh` : le dossier `scripts/`
    n'existe pas → remplacés par les cibles `make deploy` et `make image`
    réellement définies dans `CMakeLists.txt`.
  - `scripts/make_sprite_header.py` → `tools/make_sprite_header.py`.
  - Ajout des sections manquantes (`LINUX_FB`, `WIN`), de la construction des
    outils `tools/`, et des renvois vers les wrappers `.claude/scripts/`.
  - Chemins `~/vanasssistant` / `~/vansssistant` → `~/dev/vanassistant`.
- **`tools/.gitignore` complété** — `genproject` et `objviewer.linux_x11`
  (3,2 Mo d'exécutables ELF) n'y figuraient pas et seraient partis dans
  l'historique au premier `git add -A`.

---

## 2026-08-11

### Ajouté
- **Prompt projet** `.github/prompts/vanassistant.prompt.md` (19 sections) —
  contexte complet : architecture, mapping PLATFORM↔BACKEND, arborescence,
  cycle de vie des pages, protocole série J7 + Victron, système graphique
  320×240, distribution Buildroot embarquée (§13), firmwares compagnons,
  outils, recettes d'ajout (page/widget/sprite/font/paquet), pièges connus.
- **Skill `vanassistant-buildroot`** (`.claude/skills/vanassistant-buildroot/SKILL.md`)
  et wrapper `.claude/scripts/va_buildroot.sh` — orchestre la génération
  de l'image SD Pi Zero W :
  - Sous-commandes : `info`, `check`, `build-app`, `build-kernel`,
    `update-logo <jpg>`, `build-image`, `full`, `quick`, `flash /dev/sdX`.
  - Centralise les chemins (`~/sdk/buildroot`, `~/sdk/rpi-zero`,
    `~/sdk/rpi-kernel`) surchargeables par env vars.
  - `flash` exige confirmation `OUI` explicite après affichage `lsblk`
    du device (opération destructive).
- **Skill `vanassistant-build-all`** (`.claude/skills/vanassistant-build-all/SKILL.md`)
  et wrapper `.claude/scripts/va_build_all.sh` — smoke test multi-plateforme :
  - Cibles gérées : `linux_x11`, `linux_fb`, `pi_x11`, `pi_fb`,
    `buildroot`, `wasm`, `win`.
  - Sous-commandes : `list`, `quick`, `build <target>`, `all`, `clean`,
    `log <target>`.
  - Build isolé dans `build.check.<target>/` (n'interfère pas avec
    les `build.*` de release) ; log complet par cible.
  - Exit code = nombre de FAIL. `SKIP` non comptabilisés en échec.
  - Auto-source de `~/sdk/emsdk/emsdk_env.sh` si `EMSDK` non exporté.
- **Toolchain Windows** `.claude/scripts/toolchains/mingw64.cmake` —
  fichier référencé (mais absent) dans `CMakeLists.txt` L160 ; désormais
  fourni, utilise `x86_64-w64-mingw32-g++-posix`.
- **CHANGELOG.md** (ce fichier) — maintenance persistante entre sessions
  via mémoire Claude (`~/.claude/projects/-home-drzoid-dev-vanassistant/memory/feedback_changelog.md`).

### Modifié
- `~/sdk/emsdk/` : installation d'emsdk 6.0.6 (git clone +
  `emsdk install latest` + `emsdk activate latest`) pour débloquer la
  compilation WASM. Le wrapper `va_build_all.sh` détecte et sources
  automatiquement `emsdk_env.sh` depuis ce chemin.

### Corrigé
- `.claude/scripts/va_build_all.sh` : bug d'expansion d'array vide sous
  `set -u` dans `cmd_all` (les tableaux `results_skip` / `results_fail`
  n'étaient pas explicitement initialisés — l'expansion `"${arr[*]:-…}"`
  échouait avec « unbound variable » quand aucun élément n'avait été
  ajouté). Correctif : `local -a results_ok=() results_fail=() results_skip=()`
  + variables intermédiaires pour le résumé.

### Validé
- `.claude/scripts/va_build_all.sh all` : **7/7 cibles OK**
  (`linux_x11`, `linux_fb`, `pi_x11`, `pi_fb`, `buildroot`, `wasm`, `win`).
