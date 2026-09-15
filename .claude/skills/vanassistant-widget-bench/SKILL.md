---
name: vanassistant-widget-bench
description: Mesure les performances du système de widgets de VanAssistant page par page et widget par widget avec l'outil headless tools/widget-bench, et vérifie qu'une modification n'a pas changé l'image rendue. À utiliser quand l'utilisateur demande "mesure les perfs des widgets", "quelle page est la plus lente", "quel widget coûte le plus cher", "profile l'UI", "est-ce que mon optimisation de widget a gagné quelque chose", "où passe le temps dans le rendu 2D", ou avant/après toute modification d'un widget, d'une page, ou des primitives 2D de DrzGraphics.
---

# Skill — Mesure de performance des widgets

Mesure le système de widgets de **vanassistant** via `tools/widget-bench`, un
banc headless et déterministe.

## Ce que l'outil est — et ce qu'il n'est pas

`widget-bench` est un **second `main()` par-dessus les sources de l'app**, pas
une réimplémentation. Son CMakeLists compile `src/vanassistant/*.cpp` et il
appelle `VanAssistantApp::Setup()` : les pages, widgets et polices mesurés sont
exactement ceux que l'app construit. Ne jamais « simplifier » en recréant des
pages dans l'outil — il mesurerait alors autre chose que l'app.

Il est headless sans aucun artifice : olcPixelGameEngine crée sa fenêtre dans
`Start()`, pas dans `Construct()`, et l'outil ne pilote que `DrzEngine::Loop()`.
Pas de fenêtre, pas de vsync, pas de coût de présentation dans les chiffres.

| Besoin | Outil |
| --- | --- |
| Chiffrer une page ou un widget | **cette skill** |
| Vérifier qu'une optimisation UI gagne vraiment | **cette skill** (`--compare`) |
| Vérifier que l'image n'a pas bougé | **cette skill** (`--dump` / `--verify`) |
| Mesurer le pipeline 3D lui-même | `vanassistant-gfx3d-bench` |
| Vérifier visuellement le rendu | `./build/vanassistant.linux_x11` |

## Build

```bash
cmake -S tools/widget-bench -B tools/build.widgetbench     # une fois
cmake --build tools/build.widgetbench -j$(nproc)            # -> tools/widgetbench
```

Une ligne `! N pixels with alpha < 255 in the last frame` sous une page
signale un sprite à transparence dessiné en mode `NORMAL` : invisible sous
X11 (GL composite sur du noir), **carrés visibles sur le framebuffer du Pi**
(bug B14 de `docs/plan_bugfixes.md`). À corriger dans le widget (`MASK` ou
`ALPHA`), jamais en ignorant l'avertissement.

Pour le Pi : `-DBENCH_FB=ON` (saveur framebuffer, sans X11/GL — même code 2D
que l'app sur la cible) et `-DBENCH_OUTPUT_DIR=…` pour ne pas écraser le
binaire x86 ; `va_qemu.sh build-bench` le fait avec la toolchain Buildroot et
`va_qemu.sh bench` vérifie sous QEMU que l'ARM rend la même image que x86
(`--verify`). Les mesures elles-mêmes attendent le Pi (`docs/plan-pi.md` P2).

Le binaire sort dans `tools/widgetbench` (chemin canonique, gitignoré). Il
compile drzengine et `src/vanassistant/*.cpp` : **toujours reconstruire avant
de mesurer**, après une modif de l'app *ou* du moteur — un binaire périmé a
déjà fait conclure de travers deux fois sur ce projet. Headless, tourne sans
`DISPLAY`.

## Le protocole

```bash
cd tools
./widgetbench --list                                   # pages et widgets
./widgetbench --frames 1000 --json /tmp/base.json      # baseline
#   ... modification ...
cmake --build build.widgetbench -j8
./widgetbench --frames 1000 --compare /tmp/base.json
```

Pour prouver que le rendu n'a pas changé, enregistrer et rejouer :

```bash
./widgetbench --page road --frames 500 --dump /tmp/road.img
#   ... modification ...
./widgetbench --page road --frames 500 --verify /tmp/road.img
```

Sortie non nulle si l'image a bougé. Un delta de canal ≤ 1 est de l'arrondi
flottant ; au-delà, l'image a réellement changé.

### Regarder une page sans X11

`--dump` enregistre un hash FNV-1a par frame mesurée **plus 8 frames
complètes** réparties sur le run. C'est le seul moyen de *voir* une page
depuis une session headless :

```bash
./widgetbench --page menu --frames 64 --warmup 10 --dump /tmp/menu.img
```

Format `ImageRecord` (`tools/common/bench_common.h`) : magic 8 octets
(`G3DIMG\x01\x00`), puis `w, h, frames, n` en int32 LE, `frames` hashes
u64, `n` index de frame int32, puis `n` frames de `w*h` pixels RGBA u32.
Convertir en PNG avec un petit writer en pur Python (zlib + struct — PIL
n'est pas installé) puis lire les images. Pour comparer avant/après sur
`menu`, un profil de lignes/colonnes avec un seuil (≥ 5 pixels blancs)
ignore les étoiles du Starfield.

À savoir : sur `menu`, le `GoToPage` du bench arrive avec `currentPage ==
menu`, donc `Activate(lastPage != nullptr)` démarre le timer et « BACK IN n »
est visible sur les premières frames ; `assistant` ne commence à taper du
texte qu'après ~300 frames à dt 16,667.

## Plancher de bruit

L'écart run-à-run est d'environ **2 %** à 1000 frames. `--compare` marque
`(noise)` tout delta sous 3 %. **Un gain annoncé sous 3 % n'est pas un gain.**

Lire les deltas **par page**, pas l'agrégat : les pages vont de 0,005 à
0,37 ms, donc une médiane globale bouge dès qu'une page change de coût et
masque une page qui ralentit pendant qu'une autre accélère.

## Limite connue — la page assistant n'est pas reproductible

`Scout::InitializeRandomGenerator()` (`pages/assistant/Scout.h`) sème un
`std::default_random_engine` depuis `std::random_device`, que `std::srand`
n'atteint pas. La page assistant dessine donc autre chose à chaque lancement :
`--verify` la signalera toujours comme changée, et ses chiffres de temps
bougent de quelques pour cent d'un run à l'autre.

Les trois autres pages sont bit-identiques d'un run à l'autre. Utiliser
`--page menu|road|park` pour toute vérification d'image.

Corriger cela demande de semer ce générateur depuis `DrzEngine::Get()->
GetRandomFloat()` — c'est un changement de comportement de l'app, à ne pas
faire sans l'accord de l'utilisateur.

## Ce qui rend la mesure déterministe

Trois choses, toutes dans l'outil, aucune dans l'app :

- **Entrées inertes.** `PageRoad::ReadInputs()` saute vers « menu » dès que
  K1..K4 est pressée. Un `BenchInputs` rend `{false,false,false}` : la page ne
  bouge pas en cours de mesure.
- **Horloge virtuelle.** `TextAnimator` et `VerticalTextAnimator` pilotent leur
  état depuis `IDrzEngine::Now()`. Un décorateur installé par
  `DrzEngine::Set()` la fait avancer du `--dt` fixe au lieu de l'horloge murale.
- **`std::srand(--seed)` par page**, pour `Starfield` et les animateurs.

## Options

| Option | Effet |
| --- | --- |
| `--page NAME` | une seule page (`menu`, `road`, `park`, `assistant`) |
| `--list` | pages, widgets, tailles et positions, puis sortie |
| `--width N --height N` | taille d'écran (défaut 320x240, celle de l'app) |
| `--frames N` | frames mesurées par page (défaut 1000) |
| `--warmup N` | frames non mesurées par page (défaut 100) |
| `--dt MS` | delta de frame fixe (défaut 16.667) |
| `--seed N` | graine de `std::rand` (défaut 1) |
| `--no-breakdown` | saute le détail par widget |
| `--json` / `--compare` | écrire / rejouer une baseline |
| `--dump` / `--verify` | enregistrer / vérifier l'image (hashes + 8 frames complètes) |
| `--label NAME` | nomme le run dans la sortie |

## Profil de référence (2026-09-12, x86_64, -O2, 320x240, dt 16.667)

Remesuré après l'allègement des widgets de la page `road` (barres de vitesse
en spans, sprites binaires en `MASK`, fin du `PERIODIC`, rejet des étoiles
hors écran) et l'implémentation de `GetPixelBuffer()` dans `DrzEngine_PGE`,
qui donne au rastériseur 3D un chemin sans appel virtuel par pixel.

| Page | Frame | Avant | Poste dominant |
| --- | --- | --- | --- |
| `menu` | 0,280 ms | 0,306 | `WidgetJ7Scene3d` — **~96 %** (caisse 1456 tris + 4 roues de 164 ; 0,305 ms mesuré roues comprises) |
| `road` | 0,179 ms | 0,274 | `RoadWidget` 96 µs (55 %), `DistanceWidget` 29 µs (16 %) |
| `park` | 0,005 ms | 0,005 | vide |
| `assistant` | 0,110 ms | 0,162 | tout dans `page->Render()` |

Deux observations structurelles à garder en tête :

- La page `menu` **est** le pipeline 3D à 97 %. L'optimiser veut dire
  optimiser `GFX3D` — voir `vanassistant-gfx3d-bench`, pas cette skill.
- `park` et `assistant` déclarent **zéro widget** : leurs widgets existent mais
  ne passent pas par `AddWidget()`, donc `DisplayPageManager` ne les voit pas
  et le détail par widget est vide pour elles. Ce n'est pas un bug de l'outil.
