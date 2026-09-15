---
name: vanassistant-gfx3d-bench
description: Mesure les performances du pipeline 3D GFX3D de drzengine avec l'outil headless tools/gfx3d-bench, et compare un avant/après d'optimisation en tenant compte du plancher de bruit. À utiliser quand l'utilisateur demande "mesure les perfs du rendu 3D", "combien de FPS", "est-ce que mon optimisation a gagné quelque chose", "c'est plus rapide ?", "profile le pipeline", "où passe le temps dans le rendu", "benchmark le moteur 3D", ou avant/après toute modification de gfx3d.cpp, du rastériseur, du culling ou du clipping.
---

# Skill — Mesure de performance du pipeline 3D

Mesure `drz::GFX3D::PipeLine` (dans **drzengine**, pas dans vanassistant) via
`tools/gfx3d-bench`, un banc headless et déterministe.

## Quand l'utiliser — et quand ne pas

| Besoin | Outil |
| --- | --- |
| Chiffrer un temps de frame / des FPS | **cette skill** |
| Vérifier qu'une optimisation gagne vraiment | **cette skill** (mode `--compare`) |
| Savoir si on est géométrie-bound ou fill-bound | **cette skill** (balayage de résolution) |
| Vérifier qu'un modèle s'affiche *correctement* | `tools/objviewer.linux_x11` (visuel, X11) |
| Vérifier le rendu dans l'app | `./build/vanassistant.linux_x11` |

`obj-viewer` ne sait pas mesurer : il ne se termine jamais, ne chronomètre
rien, et sa rotation avance depuis l'horloge murale — deux runs ne rendent
donc jamais les mêmes frames. Ne jamais tenter d'en tirer des FPS.

## Build

```bash
cmake -S tools/gfx3d-bench -B tools/build.gfx3dbench
cmake --build tools/build.gfx3dbench -j$(nproc)   # -> tools/gfx3dbench
```

Pour le Pi : `-DBENCH_FB=ON` (saveur framebuffer, sans X11/GL) et
`-DBENCH_OUTPUT_DIR=…` ; `va_qemu.sh build-bench` cross-compile avec la
toolchain Buildroot, `va_qemu.sh bench` vérifie sous QEMU que le rendu ARM
(VFPv2) est identique à x86 (`--verify`, J7_body.obj). Mesures : `docs/plan-pi.md` P2.

```bash
```

Headless : tourne sans `DISPLAY`. Le binaire est gitignoré.

## Le protocole, en trois temps

**Ne jamais mesurer une seule fois avant et une seule fois après.** Toujours :

```bash
# 1. baseline AVANT de toucher au code
./tools/gfx3dbench models/J7_body.obj --label avant --json /tmp/base.json

# 2. ... modifier drzengine, puis reconstruire le bench (il recompile la lib)
cmake --build tools/build.gfx3dbench -j$(nproc)

# 3. verdict
./tools/gfx3dbench models/J7_body.obj --compare /tmp/base.json
```

`--compare` affiche les deltas en % et marque `(noise)` ce qui est sous le
seuil.

## Plancher de bruit — la règle à ne pas oublier

L'écart run-à-run de la médiane, **à code identique**, est de :

- ~8 % à `--frames 240`
- ~3 % à `--frames 1000` (le défaut, ~0,4 s de run)

Donc : **un gain annoncé sous 3 % n'est pas un gain**, c'est du bruit. Si un
résultat est proche du seuil, relancer 3 à 5 fois et regarder la dispersion
avant de conclure quoi que ce soit. Ne jamais rapporter un delta de 2 % comme
une victoire.

## Options

| Option | Rôle |
| --- | --- |
| `--width N --height N` | Taille de rendu (défaut 320x240, la résolution réelle de l'app) |
| `--frames N` | Frames mesurées (défaut 1000) |
| `--warmup N` | Frames de chauffe non mesurées (défaut 100) |
| `--flags a,b,c` | `wire,flat,textured,depth,lights,cull_cw,cull_ccw` |
| `--json FILE` | Écrit le résultat |
| `--compare FILE` | Compare à une baseline |
| `--dump FILE` / `--verify FILE` | Enregistre / rejoue l'image (hash par frame + 8 frames complètes) — une optimisation qui change le rendu est une régression |
| `--direct` | Le rastériseur écrit via `GetPixelBuffer()` au lieu de `DrawPixel` par pixel — chiffre le coût de l'appel virtuel |
| `--label NAME` | Nomme le run |

La charge est déterministe : un tour complet réparti sur `--frames`, donc deux
runs de mêmes arguments soumettent exactement la même géométrie. Le vérifier
en cas de doute — les lignes `triangles` et `pixels` doivent être identiques
au dixième près entre deux runs.

## Profil de référence (x86_64, -O2, J7 1456 triangles, 320x240)

Deux optimisations moteur ont suivi la première baseline ; **refaire une
baseline avant de mesurer quoi que ce soit** plutôt que de comparer à ces
chiffres :

| Date | État | Frame (moyenne) | Géométrie / fill |
| --- | --- | --- | --- |
| 2026-09-10 | première mesure | 0,318 ms (~3150 FPS, 9578 px/frame) | 0,159 ms + ~13,7 ns/px |
| 2026-09-11 | drzengine `a85e0ef` (clipper, culling, spans plats…), −28,6 % | 0,227 ms (~4400 FPS) | 0,097 ms + ~12,2 ns/px |
| 2026-09-12 | `GetPixelBuffer()` implémenté dans `DrzEngine_PGE` (`5d25b9b`), mesuré avec `--direct` | 0,211 ms | — |

Décomposition par balayage de résolution (160x120 → 800x600) : l'étage
par triangle (transformation, culling, clipping) et le remplissage par pixel
pèsent à peu près autant à 320x240 — **optimiser le seul rastériseur ne peut
pas gagner plus de la moitié du temps de frame**. Détail de chaque
optimisation dans le `CHANGELOG.md` de drzengine, section *Performance*.

Ce que la première session a aussi établi :

- L'éclairage est gratuit (0,293 vs 0,297 ms sans, dans le bruit) : ne pas
  perdre de temps à l'optimiser.
- Retirer `cull_cw` fait passer la frame de 0,293 à 0,703 ms pour seulement
  +37 % de pixels — le coût vient des triangles supplémentaires traversant
  transformation et clipping.

Refaire une baseline si la machine ou les options de compilation changent.

## Limite connue

Ces chiffres sont x86_64. La cible réelle est un **Pi Zero W**, où l'ordre de
grandeur sera tout autre. Le `CMakeLists.txt` du bench est volontairement
mono-plateforme ; pour mesurer sur la cible il faut lui ajouter le support
toolchain croisé (voir `.claude/scripts/toolchains/` et le bloc `PI_FB` du
CMakeLists racine). Ne pas extrapoler un gain x86 vers l'embarqué sans le
vérifier.

## Contexte moteur

Le code mesuré vit dans **`/home/drzoid/dev/drzengine`** (`src/gfx3d.cpp`,
`include/gfx3d.h`), un dépôt git distinct avec son propre `CHANGELOG.md`.
Toute optimisation s'y documente, pas dans celui de vanassistant. Voir la
section *Performance* de `drzengine/CLAUDE.md`. Avant un lot de modifs
moteur : commit + tag `checkpoint` dans les deux dépôts (règle dans
`CLAUDE.md` de vanassistant).

Dans l'app, le pipeline est consommé via `SceneWidget`
(`src/vanassistant/pages/common/widgets/SceneWidget.h`) ; pour mesurer
l'effet d'une optimisation *sur les pages* (menu = 96 % de 3D), c'est la
skill `vanassistant-widget-bench` qui donne le chiffre final.
