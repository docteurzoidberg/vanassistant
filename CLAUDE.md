# VanAssistant

Application C++17 embarquée d'assistance pour un van aménagé (Peugeot J7) :
pages `menu` / `road` / `assistant` / `park` sur un écran 320×240, construite
sur DrzEngine (`/home/drzoid/dev/drzengine`, dépôt git séparé tiré par
`add_subdirectory()`). Cible de production : Raspberry Pi Zero W sous Buildroot
(framebuffer direct).

**Le contexte complet est dans `.github/prompts/vanassistant.prompt.md`**
(architecture, protocole série, distribution Buildroot, conventions, pièges,
procédures d'ajout). Le lire avant de toucher au code. Ce fichier ne porte que
les règles de travail et les renvois.

## Deux dépôts

- `vanassistant` (ici) et `drzengine` évoluent ensemble. drzengine a son propre
  `CLAUDE.md`, son `CHANGELOG.md` (en anglais) et `docs/text-rendering.md`.
- Toute modification d'un `IDrz*.h`, `Widget.h`, `DisplayPageManager.h` ou
  `gfx3d.h` côté moteur peut casser l'app : recompiler le consommateur
  (`/check-consumer` depuis drzengine, ou `va_build_all.sh quick` ici).
  vanassistant compile en C++17, drzengine en C++20 — les en-têtes publics
  restent C++17.
- **`DrawText(text, x, y, color)` prend le haut de la boîte de ligne, pas la
  baseline** (depuis 2026-09-12). Pour caler quelque chose sur la baseline :
  `GetFontAscent()`. Contrat et recettes d'alignement dans
  `drzengine/docs/text-rendering.md` — ne jamais ajouter `bounds.h` ou un
  offset à la main à `y`, c'est l'ancien contrat.

## Règles de travail

1. **`CHANGELOG.md`** : ajouter chaque modification notable sous
   `## [Non publié]` au fur et à mesure, sans attendre qu'on le demande
   (rubriques `Ajouté / Modifié / Supprimé / Corrigé / Validé / Connu`).
   Portée et style : en-tête du fichier. Une modification du moteur se
   documente dans le changelog de drzengine, pas ici. En fin de session,
   `[Non publié]` passe sous une section datée `## YYYY-MM-DD`. Ne pas
   committer le changelog de soi-même — l'utilisateur décide quand.
2. **Checkpoint avant un lot de corrections ou un refactor** : committer
   l'état courant et poser un tag `checkpoint` **dans les deux dépôts**
   (branche `main` dans les deux, dry-run de `git add -A` d'abord : des
   dossiers d'outils non suivis traînent souvent). L'utilisateur valide
   ensuite visuellement dans l'app et revient par `git reset --hard checkpoint`
   si le rendu se dégrade — ne pas committer les correctifs sans qu'il le
   demande.
3. **Plan CAN** (`docs/plan-migration-canbus.md`) : planification seulement.
   **Aucun code dans les deux dépôts sur ce sujet tant que la spec v2 n'est
   pas gelée** (§8 décisions, §10 feu vert). Chaque session sur le sujet met à
   jour le tableau « Progression », l'état des décisions et ajoute une ligne
   datée au journal §9.
4. Ne pas modifier les chemins absolus (`DRZENGINE_LIB_DIR`,
   `BUILDROOT_COPY_DEST_DIR`, `~/sdk/*`) sans confirmation ; ne pas toucher
   `~/dev/vanassistant-pizero-buildroot/` (squelette obsolète).
5. Pas de tests unitaires ni de CI : la validation est le build multi-cible
   plus le contrôle visuel par l'utilisateur. Ne pas en supposer l'existence.

## Build, mesure, vérification

| Besoin | Outil |
| --- | --- |
| Ça compile encore ? | skill `vanassistant-build-all` (`.claude/scripts/va_build_all.sh quick` / `all`) — jamais de `cmake` ad hoc dans `build/` |
| Image SD, kernel, flash | skill `vanassistant-buildroot` (`.claude/scripts/va_buildroot.sh`) |
| Tester dans un navigateur | skill `vanassistant-wasm-serve` (`.claude/scripts/va_wasm_serve.sh`) |
| Perf d'une page / d'un widget, image inchangée ? | skill `vanassistant-widget-bench` (`tools/widgetbench`) |
| Perf du pipeline 3D | skill `vanassistant-gfx3d-bench` (`tools/gfx3dbench`) |
| **Tester la version FB sans le Pi** (image Buildroot sous QEMU raspi0, capture de l'écran émulé) | skill `vanassistant-qemu` (`.claude/scripts/va_qemu.sh`) — fonctionnel seulement, aucune mesure de perf |
| **Regarder une page sans X11** | `tools/widgetbench --page menu --frames 64 --warmup 10 --dump x.img` enregistre 8 frames complètes (format `ImageRecord`, `tools/common/bench_common.h`) ; les convertir en PNG en pur Python (zlib + struct — PIL n'est pas installé) puis les lire |

- `build/`, `build.pifb/`, `build.buildroot/` appartiennent à l'utilisateur
  (`build/compile_commands.json` sert à clangd). Les vérifications vont dans
  `build.check.<target>/` ou dans le scratchpad.
- Un gain de perf sous 3 % est du bruit. Toujours baseline → modification →
  `--compare`, jamais une mesure avant et une après.
- La page `assistant` n'est pas reproductible (`std::random_device` dans
  `pages/assistant/Scout.h`) : `--verify` sur `menu | road | park` seulement.
- Sur la page `menu`, le compte à rebours « BACK IN n » est visible sur les
  premières frames d'un `--dump` (le `GoToPage` du bench déclenche
  `Activate(lastPage != nullptr)`) ; la page `assistant` ne commence à taper
  du texte qu'après ~300 frames à dt 16,667.

## État du code à connaître

- **TTS SAM : câblé, validation sur cible à faire** (depuis 2026-09-14,
  `e1899f0`…`3cf4fe7`). `lib/sam` est compilé, `src/tts/SamMiniaudio.{h,cpp}`
  implémente `IDrzSam` (miniaudio, u8 mono 22 050 Hz, file de phrases vidée
  par le callback audio), `main.cpp` l'enregistre par `DrzSam::Set()`.
  Chemins d'entrée : console PGE (F1), `--say "texte"`, paquet `J7_SAY_TEXT`
  → `PageAssistant::Say()` → `IDrzSam::Say()`. La mâchoire du Scout suit
  `GetLevel()`, le sous-titre (`TTSTextAnimator`) suit `GetCurrentText()` et
  retient la voix (`Hold()`). Hors de `src/vanassistant/` pour que les bancs
  ne l'embarquent pas (`IDrzSam*` nul → page muette). L'image Buildroot a
  `alsa-lib` depuis le 2026-09-15 et la chaîne SAM → miniaudio → ALSA →
  `snd-usb-audio` a été **entendue sous QEMU** (`va_qemu.sh`, carte USB
  émulée, `docs/audio-pi.md` §7). Sur le Pi il manque encore la sortie
  physique et le chargement du module avant l'app (miniaudio choisit son
  device au démarrage : sans carte, backend `Null` pour toute la session) —
  `docs/audio-pi.md` §4, décisions D2/D3 de `docs/plan-pi.md`.
- **Série : partiellement décodé.** `SerialProtocol::ReadSerial()` ne
  dispatche que `J7_IMU`, `J7_SAY_TEXT`, `J7_DASHBOARD` ; les cinq handlers de
  `VanAssistantApp` sont vides ; les firmwares `embedded/` ont des copies
  divergentes du protocole (plan CAN §1.3). Le launcher Buildroot
  `S01a_vanassistant` lance l'app **sans `--serial`**, donc l'UART n'est pas
  lu en production aujourd'hui.
- **Entrées sur la cible framebuffer** (`PI_FB` / `BUILDROOT`) : evdev depuis
  le 2026-09-15 (`drzengine/include/FramebufferPlatform.h`, `EvdevKeyboard`) —
  tout `/dev/input/event*` à touches, saisi, rescanné chaque seconde ; validé
  sous QEMU (`va_qemu.sh headless 40 2 1` → page menu). **Les 4 boutons GPIO du
  Pi ne sont pas encore déclarés** (`gpio-keys` → `KEY_1..4`, module
  `gpio_keys`) : c'est le point I1 de `docs/plan-pi.md`, qui regroupe tout ce
  qui attend le Pi.
- `PageMenu` référence une page `settings` qui n'existe pas (`GoToPage` logue
  « Page not found » et ne fait rien) ; le menu revient tout seul à la page
  précédente après `BACK_TIMER` (5 s).
- Les cibles CMake `deploy` (`PI_FB` / `PI_X11`) passent le port série en
  positionnel alors que `main.cpp` n'accepte que `--serial` / `--bauds`, et
  `PI_X11` copie le binaire `pi_fb` — bugs connus, non corrigés.
- **Revue de code du 2026-09-14** : bugs identifiés (avec preuve, correctif
  et méthode de validation, par lots) dans `docs/plan_bugfixes.md` ; code
  mort, avertissements, lisibilité et refactos dans `docs/plan_refacto.md`.
  Les deux tiennent un tableau « Progression » et un journal : les mettre à
  jour à chaque correctif appliqué, et y noter les décisions (B7b, B9, R5.1).
