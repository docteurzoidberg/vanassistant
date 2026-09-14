# Plan de refactorisation — revue de code du 2026-09-14

> Document de suivi. Issu de la même revue que `docs/plan_bugfixes.md`
> (lecture intégrale de `src/` hors drzengine, build `-Wall -Wextra -Wshadow`).
> Ici : code mort, avertissements, lisibilité, structure, refactos à gain.
> Rien de ce qui suit ne change le rendu attendu, sauf mention explicite ;
> c'est le critère de validation (`tools/widgetbench --verify` sur
> `menu | road | park`, `--compare` pour les points perf).
>
> Règles d'exécution (CLAUDE.md) : checkpoint dans les deux dépôts avant
> chaque lot ; pas de commit sans demande ; `CHANGELOG.md` alimenté au fil de
> l'eau (`Supprimé` / `Modifié`) ; règle 3 pour tout ce qui touche
> `SerialProtocol.h` (R5.1). Un gain de perf < 3 % est du bruit.

---

## Progression

| #   | Lot                                                      | Rendu     | État       |
| --- | -------------------------------------------------------- | --------- | ---------- |
| R1  | Code mort (fichiers, membres, fonctions)                 | inchangé  | ⏳ à faire |
| R2  | Avertissements compilateur (`-Wall -Wextra` sur l'app)   | inchangé  | ⏳ à faire |
| R3  | Structure pages / widgets (`AddWidget`, wrappers, `gfx`) | inchangé  | ⏳ à faire |
| R4  | Lisibilité (noms, constantes, commentaires, ctors)       | inchangé  | ⏳ à faire |
| R5  | Refactos à gain (série, timers, icônes, RNG, CMake…)     | inchangé* | ⏳ à faire |
| R6  | Portabilité C++17 strict                                 | inchangé  | ⏳ à faire |

\* R5.4 (RNG du Scout) change la séquence aléatoire de la page `assistant`,
non reproductible de toute façon.

Légende : ⏳ à faire · 🔧 appliqué (en attente de validation) · ✅ validé ·
❌ abandonné (motif au journal).

---

## R1 — Code mort

Gain : ~400 Ko de source en moins à compiler, ~100 Ko de rodata et ~100 Ko de
heap en moins dans le binaire Pi, et surtout moins de pistes fausses pour le
lecteur. Aucun changement de rendu attendu.

### R1.1 Fichiers

| Fichier | Preuve | Note |
| --- | --- | --- |
| `pages/road/sprites/speedmask.h` | inclus par `RoadWidget.h:12`, chargé en `Sprite` l. 37, **jamais dessiné** (l. 125-126 commentées) | 404 751 o de source, symbole `SPEEDMASK_SPRITE_DATA` = 0x18b04 = **101 124 o** dans `vanassistant.linux_x11`, plus la copie faite par le ctor de `Sprite` (`colData.resize`). Supprimer le fichier, l'include, `speedMask` et le `new`. |
| `pages/road/sprites/fuelgaugemask.h`, `tempgaugemask.h`, `distanceback.h` | inclus nulle part (les versions `*2` sont utilisées) | 6 330 lignes chacun ; coût binaire nul, encombrement du dépôt |
| `fonts/Computerfont18pt7b.h`, `Mono_Regular{8,12,14,18}pt7b.h`, `Seven_Segment{50,60}pt7b.h`, `Solid_Mono3pt7b.h`, `digital_clock50pt7b.h` | inclus nulle part | 8 fontes sur 13 ; seules `Solid_Mono4/6/8`, `SevenSeg30`, `B612Mono6` sont chargées |
| `fonts/B612Mono_Regular6pt7b.h` | chargée (`VanAssistantApp.cpp:50`, nom `b612mono6`) mais aucun `SetFont("b612mono6")` | à retirer avec son `LoadFont` |
| `pages/assistant/widgets/TextAnimator.h` | remplacé par `TTSTextAnimator`, plus inclus dans l'app | **`test_projects/test_textanimator/src/main.cpp:2` l'inclut** : déplacer le header dans le test (qui est indépendant) ou supprimer les deux |
| `pages/common/widgets/WidgetMenuItem.h`, `WidgetSpeed.h` | inclus nulle part ; leur `#include "../../../Widget.h"` vise `src/vanassistant/Widget.h` qui n'existe pas → ne compileraient pas | |
| `pages/assistant/widgets/Road.h` | `PageAssistant.h:16,62` ; toute utilisation commentée (`PageAssistant.cpp:57,99,123`) | supprimer header, include, membre |
| `PagePark.cpp` | 0 octet, ramassé par le `file(GLOB …)` | |

### R1.2 Membres et fonctions

| Où | Quoi |
| --- | --- |
| `RoadWidget.h:55-62,159` | `SetFOV()`, `SetPitch()`, `fov` (jamais initialisé, seul `SetFOV` l'écrit) |
| `RoadWidget.h:140-143` | `speedValueBarMaxHeight`, `speedValueBarWidth`, `speedValueBarDrawStartX/Y`, `speedValueBarHeight` (l. 23,42 : calculé, jamais lu) |
| `PageRoad.cpp:113-116` | branche « Demo Max speed reached » injoignable (la vitesse monte de 1 en 1 depuis un entier < 88) |
| `PageAssistant.{h,cpp}` | `DrawTitle()`, `DrawFPS()`, `ToggleDebug()`, `ToggleFps()`, `DbgNextTriangle()`, `DbgPrevTriangle()`, `bShowFps`, `bShowDebug` (h:49-53 et 69-73, cpp:142-180) — seul `ToggleRenderMode` (touche R) est joignable ; code commenté cpp:29-37, 57, 99, 123, 126, 129-130 |
| `SceneWidget.h:149-150, 117, 124-137` | `bDebugTriangles`, `iDbgTriangleIndex`, `ToggleDebugTriangles()`, `DbgNext/PrevTriangle()` : écrits, jamais lus par `Render()` |
| `PageMenu.h:35`, `PagePark.h:48` | `IDrzEngine* engine` (assigné, jamais lu) ; `PageMenu.h:7` `#include <sys/types.h>` |
| `MenuItemWidget.h:56` | `font* menuItemFont` (jamais initialisé ni lu) |
| `Starfield.h:84` | `bool warp` |
| `VerticalTextAnimator.h:96, 88` | `currentLine` (incrémenté, jamais lu), `rectWidth` |
| `DistanceWidget.h:266-267, 232-241` | `fIncrementEvery`, `fCurrentIncrement` et le bloc commenté qui les utilisait |
| `IconWidget.h:49, 12` | `visible` — doublon de `Widget::isVisible`, que `DisplayPageManager::Render()` respecte déjà ; `Hide()/Show()` → `isVisible = …` |
| `SerialProtocol.h:103` | `char read_buf[256]` membre public d'une classe entièrement statique |
| `SerialProtocol.h:105,181,305` | deux `#pragma region` pour un seul `endregion` |
| `CMakeLists.txt:14` | `FBGRAPHICS_LIB_DIR` (`lib/fb`, dossier inexistant) ; l. 53 `${SAM_LIB_DIR}/include` idem |

Validation R1 : build `all` (le `WIN`/`WASM` compilent les mêmes sources),
`--verify menu|road|park` identiques, `nm --size-sort` avant/après pour
constater la disparition de `SPEEDMASK_SPRITE_DATA`.

---

## R2 — Avertissements compilateur

Le projet compile sans `-Wall`. Avec `-Wall -Wextra` sur la seule cible app
(pas drzengine, pas SAM), après déduplication et hors fontes/sprites/modèles :
**24 `-Wreorder`, 8 `-Wsign-compare`, 4 `-Wmissing-field-initializers`,
2 `-Wclass-memaccess`** (+ 74 `-Wshadow` si on l'active, presque tous des
paramètres de ctor du même nom que le membre — voir R2.4).

### R2.1 Activer les avertissements

`CMakeLists.txt` : `target_compile_options(${PROJECT_NAME}_… PRIVATE -Wall
-Wextra)` (pas `add_compile_options`, qui contaminerait drzengine et
`lib/sam`). Vérifier que MinGW et emcc les acceptent (oui pour GCC/Clang).
`-Wshadow` en option, après R2.4.

### R2.2 `-Wreorder` (listes d'initialisation dans le mauvais ordre)

Sans conséquence aujourd'hui (aucun membre n'en initialise un autre), mais
c'est un piège dormant. Fichiers : `SimpleGaugeWidget.h:16` et
`IconWidget.h:12` (base `Widget` après les membres), `TTSTextAnimator.h:23`,
`VerticalTextAnimator.h:15`, `Starfield.h:22`, `DistanceWidget.h:36`
(`AnimatedDigitalCounter`). Correctif : réordonner la liste selon la
déclaration, ou remplacer par des initialiseurs en classe.

### R2.3 `-Wsign-compare`

`SerialProtocol.h:199`, `AsmText.h:18,37`, `VerticalTextAnimator.h:128`,
`DistanceWidget.h:49,51,111,115`. Correctif : `size_t` pour les index de
conteneurs.

### R2.4 `-Wshadow`, `-Wmissing-field-initializers`, `-Wclass-memaccess`

- `vec3d.w` jamais posé : `RoadWidget.h:22` (`eyePos({0, 0, 400})`),
  `Road.h:10` (R1), `Scout.h:24-25` (offsets des yeux). Sans effet tant que
  `w` n'entre pas dans une multiplication ; mettre `1.0f` explicitement.
- `-Wclass-memaccess` sur `SerialProtocol.h:285,296` : `memcpy` vers des
  structs à `std::string` (Victron). Déjà condamné par le plan CAN §1.3-5 ;
  couvert par R5.1 ou par v2.
- `-Wshadow` : les 74 occurrences sont des paramètres `screenX`, `width`,
  `fontname`… homonymes des membres. Convention à choisir (suffixe `_` sur
  les membres, ou préfixe sur les paramètres) et appliquer d'un coup — ou
  ne pas activer `-Wshadow`. Les vrais doublons de membre sont traités en
  R3.3.

---

## R3 — Structure pages / widgets

### R3.1 `PageAssistant` n'enregistre pas ses widgets

- **Constat** : `PageAssistant.cpp:52-80` crée ses widgets dans `Load()` (les
  deux autres pages le font dans le ctor) et **n'appelle pas `AddWidget`** ;
  `Update()` (l. 95-110) et `Render()` (l. 119-125) appellent chaque widget à
  la main. Conséquences : (1) `widgetbench --page assistant` affiche
  `(page itself) 100 %`, aucune ventilation par widget (mesuré :
  `0.110 ms`, une seule ligne) ; (2) `Load()` des widgets n'est jamais appelé
  par le gestionnaire (`WidgetScoutScene3d` se charge dans son ctor, B10) ;
  (3) l'ordre de rendu est implicite.
- **Faire** : créer les widgets dans le ctor, `AddWidget` dans `Load()` dans
  l'ordre de rendu actuel (starfield, texte vertical, scène, sous-titre),
  supprimer les appels manuels. **Prérequis : B10** (sinon les modèles du
  Scout sont ajoutés deux fois). `VerticalTextAnimator` n'est pas un `Widget`
  (`Update()` sans dt, `DrawText()` au lieu de `Render()`, rect à lui) : le
  faire dériver de `Widget`, `Update(float)`, `Render()`. Le `Clear(BLACK)`
  reste dans `Render()` de la page ou passe dans `Update()` selon R3.4.
- **Validation** : visuel page `assistant` identique ; le bench affiche
  désormais une ligne par widget.
- **Dépendance** : `test_projects/test_verticaltextanimator/src/main.cpp:5`
  inclut `VerticalTextAnimator.h` et appellera `Update()`/`DrawText()` — à
  adapter ou à laisser casser (projet indépendant).

### R3.2 Wrappers vides dans les deux `Scene3d`

`J7Scene3d.h:35-56` et `ScoutScene3d.h:33-54` : `Render()` ne fait que
`SceneWidget::Render()`, `ToggleDebugTriangles()`/`DbgNext/PrevTriangle()`
ne font que rappeler la base (déjà publique), `ToggleRenderMode()`
réimplémente `SceneWidget.h:119`. Les deux ctors (l. 14-17) réassignent
`screenX/screenY/width/height` que `Widget` vient de poser. Supprimer le
tout ; avec R1.2 (`Dbg*` morts) il ne reste que `Load()`, `Update()` et
`SetVoiceLevel()`.

### R3.3 `gfx` en double

`Widget` a déjà un membre protégé `IDrzGraphics* gfx` (posé par son ctor).
Le redéclarent : `Starfield.h:83`, `SceneWidget.h:145`,
`SpeedometerWidget.h:52` (et le réassigne l. 14), `TTSTextAnimator.h:81`,
`TextAnimator.h` (R1). Supprimer les doublons ; `VerticalTextAnimator` en
héritera avec R3.1. `AnimatedDigitalCounter` (pas un `Widget`) garde le sien.

### R3.4 Convention `gfx->Clear(BLACK)`

Dans `Update()` pour `PageMenu.cpp:69`, `PageRoad.cpp:86`, `PagePark.h:40` ;
dans `Render()` pour `PageAssistant.cpp:119`. Ça marche parce que
`DisplayPageManager::Update()` appelle le `Update()` de la page **après**
ceux des widgets et **avant** tout `Render()` — il faut connaître cet ordre
pour comprendre. Choisir une convention (le `Clear` en tête du `Render()` de
la page ne marche pas, les widgets sont rendus avant ; donc soit `Update()`
avec un commentaire, soit un `Clear` fait par le gestionnaire côté moteur —
hors périmètre ici) et l'appliquer aux quatre pages.

### R3.5 Sprites : ctor ou `Load()` ?

`CompassWidget.h:20-22` et `DistanceWidget.h:184-186` allouent leurs sprites
dans le ctor ; `RoadWidget.h:37` et `PageRoad.cpp:60-61` (masques des
jauges) dans `Load()`. `Load()` est fait pour ça (les fonts y sont
disponibles, le ctor tourne avant `Setup()`). Uniformiser sur `Load()`.

---

## R4 — Lisibilité

### R4.1 Noms

| Où | Problème | Proposition |
| --- | --- | --- |
| `PageMenu.cpp:30-33`, `PageMenu.h:38-41` | `assistantItem` porte « ROAD »/`RoadCallback`, `roadItem` « PARK », `settingsItem` « ASSISTANT », `parkItem` « SETTINGS » | supprimer les 4 membres ; une table `{label, Key, callback}` parcourue en boucle pour remplir `menuItems` |
| `DistanceWidget.h:24,60,123` | `AnimDigit::currentDigit` est un **index de position**, pas un chiffre | `position` |
| `Starfield.h:15` | `star.o` | `brightness` |
| 4 ctors (`RoadWidget`, `CompassWidget`, `DistanceWidget`, `SpeedometerWidget`, `MenuItemWidget`) | `heigth` | `height` |
| `Scout.h:151-231` vs `J7.h` | `_clamp`, `_calcNextTarget`, `_updateAnimation` en `_camel` ; `PlaceWheel` en `Pascal` ; `ScoutModel.h:369` `_setNewAngleTarget` | une convention (celle du moteur : `Pascal` public, `_camel` privé est déjà celle de `SceneWidget::_worldMatrix` — l'appliquer partout, ou l'inverse) |
| `WidgetJ7Scene3d`, `WidgetScoutScene3d` vs `RoadWidget`, `IconWidget`… | préfixe pour les uns, suffixe pour les autres | suffixe `Widget` partout |
| `Scout.h:128` | `animTargetDeltaMax` borne des valeurs absolues (B9) | `animPoseMax` |

### R4.2 Constantes

- `#define BACK_TIMER 5` (`PageMenu.h:17`) et `#define NUM_STARS 750`
  (`PageAssistant.h:10`, posé **entre deux includes**) → `static constexpr`
  dans la classe. `750` est aussi en dur dans `PageMenu.cpp:41` et
  `PageRoad.cpp:15` : une constante partagée (ou un défaut dans `Starfield`).
- `320`/`240` en dur dans `PageRoad.cpp:17-36` (`320-40`, `240-8-88`…) alors
  que `gfx->GetScreenWidth()` est utilisé trois lignes plus haut — et
  `SCREEN_W/H` sont des `#define` de `main.cpp:20-21`. Une seule source.
- `using namespace drz;` à portée globale dans **chaque en-tête**
  (`SerialProtocol.h:11`, `Starfield.h:12`, `PageMenu.h:15`…) : tout
  includeur hérite du namespace. À passer dans les `.cpp`, ou qualifier.

### R4.3 Constructeurs à 11-13 paramètres positionnels

`TTSTextAnimator.h:23` (13 paramètres), `VerticalTextAnimator.h:15` (11),
appelés `PageAssistant.cpp:60-80` : `new TTSTextAnimator(sam, "solidmono8",
0.1f, 1.5f, 0.5f, 8, 11, 4, y, w, 6, WHITE, true)` est illisible et
`-Wshadow` y voit 12 doublons. Une `struct Config` avec valeurs par défaut,
initialisée par champs nommés à l'appel.

### R4.4 Animateurs de texte : trois copies

- `TTSTextAnimator.h:20` dit « Derived from TextAnimator » mais **n'en hérite
  pas** : `Render()`, `UpdateCursorBlink()`, `DrawCursor()` sont copiés
  (`TextAnimator.h`, R1) ; `VerticalTextAnimator.h:169` a une 3ᵉ copie de
  `DrawCursor`. Après R1 (suppression de `TextAnimator`), extraire un
  `TextCursor` (clignotement + dessin) partagé par les deux restants.
- Les deux utilisent l'horloge murale `engine->Now()` (`TTSTextAnimator.h:39`,
  `VerticalTextAnimator.h:39`) au lieu du `fElapsedTime` reçu — seuls widgets
  à le faire : dépendance au temps réel même dans le bench, et deux
  conventions à comprendre. Passer aux accumulateurs `dt` (R5.2).
- `VerticalTextAnimator.h:114` et `TextAnimator.h:104` : `currentIndex >
  size()` fait un tick de trop avant de considérer la ligne finie ;
  `TTSTextAnimator` a la version corrigée (`>=` + clamp). Aligner.

### R4.5 Commentaires et code commenté

- Résidus de tutoriel : `Scout.h:104-107` (« Initialize with your current
  rotation matrix »), `Scout.h:208` (« not sure ! »).
- Essais commentés : `VerticalTextAnimator.h:120-138` (scroll, 12 lignes),
  `PageAssistant.cpp:29-37` (touches UP/DOWN), `RoadWidget.h:114-126`,
  `DistanceWidget.h:196,199,232-241`. Le `git log` les garde.
- `SerialProtocol.h:300-303` : `ReadHeader` retourne toujours `true`, testé
  l. 204 comme s'il pouvait échouer.

---

## R5 — Refactos à gain

### R5.1 `SerialProtocol` : 10 fonctions identiques au type près (règle 3)

`SerialProtocol.h:111-179` (5 `Write*`) et l. 245-298 (5 `Read*`) ne
diffèrent que par `J7PacketType` et le struct. Un
`template <J7PacketType Type, class Data> static bool Write(const Data&)` /
`Read(const char*, Data&)` de ~15 lignes remplace ~190 lignes, avec
`static_assert(std::is_trivially_copyable_v<Data>)` qui refuse d'office les
structs Victron (R2.4). **Soumis à la règle 3** : soit sur feu vert comme
nettoyage neutre du décodeur v1, soit abandonné parce que v2 remplace tout
(`plan-migration-canbus.md` §2). Par défaut : attendre.

### R5.2 Compteurs « accumule → seuil → remise à zéro »

Sept copies du même motif : `PageRoad.cpp:98-137` (4 : cap, vitesse, trip,
total), `PageMenu.cpp:71-80`, `Starfield.h:43-48`, `RoadWidget.h:49-52`.
Un `struct Periodic { float period; float acc = 0; bool Tick(float dt) {
acc += dt; if (acc < period) return false; acc -= period; return true; } }`
dans `pages/common/`. Choisir `acc -= period` (rattrapage) ou `acc = 0`
(comportement actuel de `PageRoad`) et le dire. Les animateurs de texte
(R4.4) l'utilisent aussi.

### R5.3 Les 8 voyants

`PageRoad.h:51-58` (8 membres), `PageRoad.cpp:29-36` (8 `new` avec des
positions calculées à la main), l. 71-78 (8 `AddWidget`). Un `enum class
Lamp { Preheat, NotCharging, Oil, TurnSignals, HighBeam, LowBeam, Warnings,
Problem, Count }` + `std::array<IconWidget*, Count>` + une boucle : colonne
gauche/droite et rang déduits de l'index. L'enum servira tel quel au
câblage des `lamp_*` de `J7DashboardPacketData` (après v2). `SetIcon()`
(`IconWidget.h:15`) n'est jamais appelé : les 8 voyants sont des cadres
blancs — à garder en tête, ce n'est pas un bug, c'est un chantier.

### R5.4 `Scout` : boucle et générateur

- `Scout.h:74-87` : cinq blocs `x->rotationMatrix = …; x->translationMatrix =
  …;` → boucle sur `models`.
- `ScoutModel.h:369-371` : `std::random_device` + `std::mt19937` **recréés à
  chaque nouvelle cible du micro** (toutes les ~0,4 s) — coûteux pour rien et
  2ᵉ source de non-reproductibilité du bench (la 1ʳᵉ est `Scout.h:132`).
  Passer un `std::default_random_engine&` (celui du `Scout`) au modèle, ou
  une graine fixe sous option pour le bench (`CLAUDE.md` : `--verify` exclut
  `assistant` à cause de ça).
- Change la séquence aléatoire : validation visuelle seulement.

### R5.5 Propriété mémoire

Tout est `new` sans `delete` : pages (`VanAssistantApp.cpp:56-59`), widgets,
sprites (`CompassWidget.h:20-22`, `DistanceWidget.h:184-186`,
`RoadWidget.h:37-38`, `PageRoad.cpp:60-61`), modèles (`J7.h:21-25`,
`Scout.h:20-25`), `app` dans `main.cpp:89`. Durée de vie = process, donc pas
de fuite pratique, mais l'intention n'est pas lisible et un run ASan/valgrind
remonte tout. `std::unique_ptr` partout où le propriétaire est évident
(`WidgetJ7Scene3d::j7` le fait déjà) ; `DisplayPageManager` garde des
pointeurs nus, comme aujourd'hui.

### R5.6 CMake

- Blocs X11 / OpenGL / Threads / PNG / `dl` copiés trois fois (`LINUX_X11`
  l. 112-146, `PI_X11` l. 266-303, `WIN` l. 170-204) → une fonction
  `va_link_desktop(target)`.
- `PLATFORM_CXX_FLAGS -O2` (l. 115, 149, 162, 237, 255) force `-O2` **même en
  `Debug`** (le défaut l. 22) : soit retirer et laisser
  `CMAKE_BUILD_TYPE`, soit documenter que Debug n'existe pas.
- `include_directories` global (l. 53, 124, 129, 135…) →
  `target_include_directories(… PRIVATE …)`.
- `LINUX_FB` (l. 147-158) ne lie pas `drzenginepgefb` dans son bloc ; le bloc
  commun l. 313-316 le fait pour tous — les `target_link_libraries(…
  drzenginepge)` des blocs `LINUX_X11`/`PI_X11`/`WIN`/`PI_FB` sont donc
  redondants.
- `-Wall -Wextra` : R2.1.
- Les cibles `deploy` (l. 341-357, port série en positionnel, `PI_X11` copie
  le binaire `pi_fb`) sont des bugs connus (CLAUDE.md) — à corriger ici ou à
  supprimer si `va_buildroot.sh` les a remplacées.

---

## R6 — Portabilité C++17 strict

Les initialiseurs désignés `{.x = …}` (`Starfield.h:25-28`,
`DistanceWidget.h:189-205`) sont du **C++20**, acceptés par GCC/Clang/emcc en
C++17 comme extension GNU. La cible est C++17 (`CMakeLists.txt:9`). Rien à
faire tant que la matrice de build reste GCC/Clang/MinGW/emcc ; à convertir
(constructeur ou affectation membre à membre) si un compilateur strict
arrive, ou passer l'app en C++20 (drzengine y est déjà ; ses en-têtes
publics restent C++17 par contrat).

---

## Ordre recommandé et validation

1. **R1** (code mort) puis **R2.1-R2.3** (warnings) — un checkpoint, un
   `build all`, `--verify menu|road|park`. Zéro risque de rendu, gros gain
   de lisibilité pour la suite.
2. **B10 puis R3.1** (`PageAssistant` → `AddWidget`), **R3.2**, **R3.3** —
   checkpoint, visuel `assistant`, bench `--page assistant` ventilé.
3. **R4** — par fichier, `--verify` après chaque.
4. **R5.2**, **R5.3**, **R5.4**, **R5.5** — indépendants ; `--verify` (sauf
   R5.4 : visuel).
5. **R5.6** — `build all`.
6. **R5.1** et tout ce qui touche `SerialProtocol.h` : selon décision (règle
   3).

Chaque étape : `CHANGELOG.md` au fil de l'eau, pas de commit sans demande.

---

## Journal

| Date       | Entrée                                                                 |
| ---------- | ---------------------------------------------------------------------- |
| 2026-09-14 | Plan créé à partir de la revue de code (même session que `plan_bugfixes.md`). Chiffres : build `-Wall -Wextra -Wshadow` dans le scratchpad, `nm --size-sort` sur `build/vanassistant.linux_x11`, `widgetbench --page assistant` (une seule ligne de ventilation). |
