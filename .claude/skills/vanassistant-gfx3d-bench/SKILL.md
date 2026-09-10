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
| `--label NAME` | Nomme le run |

La charge est déterministe : un tour complet réparti sur `--frames`, donc deux
runs de mêmes arguments soumettent exactement la même géométrie. Le vérifier
en cas de doute — les lignes `triangles` et `pixels` doivent être identiques
au dixième près entre deux runs.

## Profil de référence (2026-09-10, x86_64, -O2, J7 1456 triangles)

À retenir avant d'optimiser quoi que ce soit :

- **320x240 : médiane 0,36 ms, ~2600 FPS, 9578 px/frame.**
- Décomposition mesurée par balayage 160x120 → 800x600 :
  **~0,22 ms de géométrie fixe** (transformation, culling, clipping) et
  **~0,019 µs/pixel** de remplissage. À 320x240 le pipeline est donc à
  **~55 % géométrie / 45 % fill** — optimiser le seul rastériseur ne peut pas
  gagner plus de la moitié du temps de frame.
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
section *Performance* de `drzengine/CLAUDE.md`.
