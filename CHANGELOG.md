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
