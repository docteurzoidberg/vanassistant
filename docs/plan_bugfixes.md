# Plan de corrections — revue de code du 2026-09-14

> Document de suivi. Issu de la revue complète de `src/` (hors drzengine) du
> 2026-09-14 : lecture intégrale des ~3 800 lignes écrites à la main, build
> `-Wall -Wextra -Wshadow` (LINUX_X11), reproduction sous ASan/UBSan pour B1
> et programme de test pour B2. Les refactorisations et le code mort sont dans
> `docs/plan_refacto.md`. Ce plan ne couvre pas drzengine.
>
> Règles d'exécution (CLAUDE.md) :
> - **Checkpoint avant chaque lot** : commit + tag `checkpoint` dans les deux
>   dépôts, l'utilisateur valide visuellement et revient par
>   `git reset --hard checkpoint` si le rendu se dégrade. Pas de commit des
>   correctifs sans qu'il le demande.
> - **Validation** : `tools/widgetbench --verify` sur `menu | road | park`
>   (image identique attendue pour le lot A, changement documenté pour le
>   lot B) + contrôle visuel de la page `assistant` (non reproductible).
> - **Règle 3 (plan CAN)** : B7b touche `SerialProtocol.h`. Aucun code sur le
>   sujet tant que la spec v2 n'est pas gelée, sauf feu vert explicite pour
>   un garde défensif sur le décodeur v1.
> - Chaque correctif se documente dans `CHANGELOG.md` (`Corrigé`) au moment où
>   il est appliqué.

---

## Progression

| #   | Bug                                                   | Sévérité | Lot | État       |
| --- | ----------------------------------------------------- | -------- | --- | ---------- |
| B1  | `AsmText::GetLine` lit hors tampon sur ligne vide      | haute    | A   | ⏳ à faire |
| B2  | Trip compteur : troncature flottante                   | haute    | B   | ⏳ à faire |
| B3  | `PageMenu` : retour auto perdu si `backTimer` déborde  | moyenne  | A   | ⏳ à faire |
| B4  | `AnimatedDigitalCounter` : état incohérent en rafale   | moyenne  | B   | ⏳ à faire |
| B5  | `CompassWidget` : cap 360,0 hors planche               | basse    | B   | ⏳ à faire |
| B6  | `SimpleVerticalGaugeWidget` : ni clamp ni garde /0     | moyenne  | A   | ⏳ à faire |
| B7a | `SerialProtocol` : messages d'erreur faux/illisibles   | basse    | A   | ⏳ à faire |
| B7b | `SerialProtocol` : `memcpy` sans vérifier la longueur  | moyenne  | C   | ⏳ décision |
| B8  | `ScoutEyeModel` écrase la pose de la tête              | basse    | B   | ⏳ à faire |
| B9  | `Scout` : animation de tête saturée (0,03°)            | question | B   | ⏳ décision |
| B10 | `WidgetScoutScene3d` : double chargement latent        | basse    | A   | ⏳ à faire |
| B11 | Angles non bornés (`J7`, `RoadWidget`)                 | basse    | A   | ⏳ à faire |
| B12 | `VerticalTextAnimator` : log stdout à chaque frame     | basse    | A   | ⏳ à faire |
| B13 | `TTSTextAnimator` : couleur `col` ignorée pour le texte| basse    | A   | ⏳ à faire |
| B14 | Sprites à transparence dessinés en `NORMAL` : carrés blancs sur le framebuffer (flèche boussole, icônes Σ / ») | haute (cible) | B | 🔧 appliqué 2026-09-15, validé sous QEMU, à valider sur le Pi |

Légende : ⏳ à faire · ⏳ décision (attend l'utilisateur) · 🔧 appliqué (en
attente de validation visuelle) · ✅ validé · ❌ abandonné (motif au journal).

Lots :
- **A — image inchangée** sur `menu | road | park` : `--verify` doit passer
  tel quel. Un seul checkpoint pour tout le lot.
- **B — rendu modifié** : un checkpoint, puis validation visuelle par
  correctif (chaque point est indépendant, ils peuvent être appliqués un par
  un).
- **C — série** : soumis à la règle 3, appliqué seulement sur feu vert.

---

## Lot A — image inchangée

### B1 — `AsmText::GetLine` : lecture hors tampon (UB) sur ligne vide

- **Où** : `src/vanassistant/pages/assistant/AsmText.h:53`
  (`while (line.back() == ' ')`) ; branche « dernière ligne » l. 33.
- **Symptôme** : sur une ligne ne contenant que des espaces ou des
  tabulations (80 dans `ressources/asmtext.h` ; les tabs deviennent 4 espaces
  puis tout est retiré), `back()` est appelé sur une `std::string` vide et
  lit `data()[-1]`. Ne plante pas aujourd'hui (l'octet lu est dans l'objet
  string) ; si cet octet valait `0x20`, `pop_back()` sur chaîne vide → taille
  `SIZE_MAX`.
- **Preuve** : programme de test (scratchpad) sous
  `-fsanitize=address,undefined` : `heap-buffer-overflow READ of size 1 …
  1 bytes before 31-byte region` à `AsmText.h:53`. Avec le garde ci-dessous,
  un cycle complet des 673 lignes passe propre.
- **Correctif** : `while (!line.empty() && line.back() == ' ')`.
  Au passage l. 33 : `lineIndex < lineCount - 1 ? linepos[lineIndex + 1] :
  STRLEN_P(&asm_text_buffer[lineStartIndex])` compare une **longueur
  relative** à un **index absolu** → pour la dernière ligne la boucle ne
  s'exécute jamais. Masqué parce que le tampon se termine par `\n\n\n`.
  Remplacer par `lineStartIndex + STRLEN_P(...)`, ou plus simplement pousser
  `STRLEN_P(asm_text_buffer)` en dernier élément de `linepos` et supprimer
  le cas particulier.
- **Validation** : rejouer le programme ASan ; page `assistant` visuellement
  identique (les lignes affichées ne changent pas).
- **Dépendance** : `test_projects/test_verticaltextanimator` inclut ce
  header, il en profite.

### B3 — `PageMenu` : retour automatique perdu si `backTimer` déborde

- **Où** : `src/vanassistant/PageMenu.h:46` (`uint8_t backTimer`),
  `PageMenu.cpp:74-76`.
- **Symptôme** : `backTimer = BACK_TIMER - (int)currentTimer` est stocké en
  `uint8_t`. Si une frame dure plus de ~1 s alors que `currentTimer` est
  déjà proche de 5 (stall, première frame lourde sur le Pi, synthèse SAM
  dans le thread moteur — le moteur ne borne pas `fElapsedTime`), la valeur
  passe de 1 à 255 sans jamais valoir 0 : le menu ne revient plus à la page
  précédente avant ~4 min (`5 - 261 ≡ 0 mod 256`).
- **Correctif** : tester `currentTimer >= BACK_TIMER` pour déclencher
  `Back()`, et calculer l'affichage par `std::max(0, BACK_TIMER -
  (int)currentTimer)` en `int`. `BACK_TIMER` devient `static constexpr float`
  (voir R4).
- **Validation** : `--verify menu` inchangé (le compte à rebours affiche les
  mêmes valeurs dans le cas nominal).

### B6 — `SimpleVerticalGaugeWidget` : pas de clamp, pas de garde `/0`

- **Où** : `src/vanassistant/pages/road/widgets/SimpleGaugeWidget.h:49-50`.
- **Symptôme** : `value > max` dessine la barre au-delà du rect (par-dessus le
  masque), `value < min` donne une hauteur négative passée à `FillRect`,
  `max == min` divise par zéro. Invisible en démo (50/100 et 84/110) ; avec
  de vraies données (température liquide > 110 °C) le rendu sort du cadre.
- **Correctif** : clamp dans `SetValue()` (ou dans `Render()`), et
  `max > min` imposé dans le ctor (assert ou correction silencieuse).
- **Validation** : `--verify road` inchangé.

### B7a — `SerialProtocol` : messages d'erreur faux ou illisibles

- **Où** : `src/vanassistant/SerialProtocol.h:238` (`<< header.type` imprime
  un `uint8_t` comme **caractère**), l. 215 (le cas `J7_IMU` dit « Failed to
  read J7SayTextPacketData »).
- **Correctif** : `<< (int)header.type` ; libellé du message. Pas de
  changement de comportement, pas concerné par la règle 3.
- **Validation** : build.

### B10 — `WidgetScoutScene3d` : double chargement latent

- **Où** : `src/vanassistant/pages/assistant/widgets/ScoutScene3d.h:19`
  (`Load()` appelé dans le ctor) et l. 22-26 (`Load()` sans `Clear()`).
- **Symptôme** : aucun aujourd'hui, parce que `PageAssistant` n'enregistre
  pas ses widgets (`AddWidget`) et que `DisplayPageManager::Load()` n'appelle
  donc pas ce `Load()`. Dès que R3.1 (`plan_refacto.md`) sera fait, les
  modèles seront ajoutés deux fois à la scène — exactement le bug que le
  commentaire de `J7Scene3d.h:19-20` décrit et corrige.
- **Correctif** : aligner sur `WidgetJ7Scene3d` — `Clear()` en tête de
  `Load()`, plus d'appel dans le ctor. **Prérequis de R3.1.**
- **Validation** : page `assistant` visuellement identique.

### B11 — Angles non bornés

- **Où** : `src/vanassistant/pages/menu/J7.h:36,40` (`angle`, `wheelPitch`),
  `pages/road/widgets/RoadWidget.h:49` (`roadOffset`, déjà rabattu — à
  vérifier seulement).
- **Symptôme** : `angle += elapsedTime * 0.5f` sans borne. En `float`,
  après 24 h de menu cumulé `sin(43200)` a un ULP de 0,004 rad pour un pas de
  0,008 rad/frame : l'animation devient saccadée, puis fige. Peu exposé (le
  menu ne reste que 5 s à la fois) mais gratuit à corriger.
- **Correctif** : `angle = fmodf(angle, 2π)` après l'incrément (idem
  `wheelPitch`).
- **Validation** : `--verify menu` inchangé (64 frames, l'angle reste < 2π).

### B12 — `VerticalTextAnimator` : `std::cout` à chaque frame quand la file est vide

- **Où** : `src/vanassistant/pages/assistant/widgets/VerticalTextAnimator.h:53`.
- **Symptôme** : « No text to display » écrit sur stdout **à chaque frame**
  dès que `displayText` passe à `false`. Pas le cas aujourd'hui
  (`PageAssistant` maintient 5 lignes en file), mais c'est une mine — sur le
  Pi stdout part dans `nohup`/le journal.
- **Correctif** : supprimer le log (un `return` silencieux suffit).

### B13 — `TTSTextAnimator` : couleur `col` ignorée pour le texte

- **Où** : `src/vanassistant/pages/assistant/widgets/TTSTextAnimator.h:73`
  (`DrawText(…, WHITE)`) alors que `col` n'est utilisé que pour le curseur.
- **Correctif** : `DrawText(…, col)`. Aucun changement visible (`col` vaut
  `WHITE` dans `PageAssistant.cpp:80`).

---

## Lot B — rendu modifié, validation visuelle par point

### B2 — Trip compteur : troncature flottante

- **Où** : `src/vanassistant/pages/road/widgets/DistanceWidget.h:217,259`
  (`float tripDistance`, `SetCounter(tripDistance*10)`),
  `PageRoad.cpp:127` (`currentTripDistance += 0.1f`).
- **Symptôme** : le trip est accumulé en `float` par pas de `0.1f` puis
  `tripDistance*10` est tronqué en `unsigned int`. Programme de test
  (scratchpad) : à la 24ᵉ incrémentation `2.3999999*10 → 23` au lieu de 24,
  puis 93 897 valeurs fausses sur 100 000. Le futur chemin « données réelles »
  a le même défaut : le paquet dashboard donne `trip` en **u32 dixièmes de
  km**, et `(unsigned)(2.3f*10)` vaut 22.
- **Correctif** : stocker le trip en **entier, en dixièmes** de bout en bout
  (`uint32_t tripTenths`), `SetTripDistanceTenths(uint32_t)` /
  `GetTripDistanceTenths()`, la démo incrémente de 1. Le total est déjà un
  `int` en km. À défaut, `lroundf(tripDistance * 10.0f)` corrige l'affichage
  mais pas la dérive de l'accumulation.
- **Validation** : `--verify road` sur 64 frames ne voit pas le trip bouger
  (1 s de simulation) → image attendue identique ; le vrai test est visuel :
  laisser la démo tourner > 30 s et vérifier que le trip suit `0.1, 0.2,
  … 2.4, 2.5` sans saut.

### B4 — `AnimatedDigitalCounter` : état incohérent en rafale

- **Où** : `src/vanassistant/pages/road/widgets/DistanceWidget.h:56-66`
  (`SetCounter`), l. 69-98 (`Update`), l. 122-126 (`Render`).
- **Symptôme** :
  1. `counterValue = counterTargetValue` (l. 79 et 85) est fait dès qu'**un
     seul** chiffre termine son animation, même si d'autres animent encore.
  2. Un `SetCounter` reçu pendant une animation empile un second `AnimDigit`
     pour la même position ; `Render` **additionne** leurs offsets (l. 124)
     → décalage supérieur à une hauteur de chiffre.
  3. Une baisse du nombre de chiffres (`10 → 9`, remise à zéro du trip) ne
     fait animer que les positions présentes dans la nouvelle valeur ; les
     autres sautent.
  Invisible en démo (incrément toutes les 1 s, animation 0,3 s) ; visible dès
  que des paquets arrivent plus vite que l'animation.
- **Correctif** : un `AnimDigit` par position au plus (tableau indexé par
  position plutôt que vecteur de « chiffres en cours ») ; `counterValue`
  n'est promu qu'une fois **toutes** les animations finies ; un nouveau
  `SetCounter` pendant une animation repart de l'état affiché (chiffre +
  offset courant) vers la nouvelle cible. Nettoyer en même temps l. 64
  (`oldValue = newValue`, écriture morte sur une locale) et l. 76-78
  (offset mis à `digitSpriteSize.y` puis écrasé à 0 l. 81).
- **Validation** : `--verify road` inchangé (aucune animation ne démarre
  dans les 64 frames) ; visuel : démo road pendant 1 min, chiffres qui
  roulent sans saut ; puis test en rafale via `tools/serial-gui` quand la
  série sera rebranchée.

### B5 — `CompassWidget` : cap 360,0 exact hors planche

- **Où** : `src/vanassistant/pages/road/widgets/CompassWidget.h:31`
  (`heading = trueHeading + 360`), l. 40 (`if(heading>720.0f)` strict),
  l. 90 (`spriteIndex`), l. 114 (`dirIndex`), l. 125 (texte).
- **Symptôme** : `SetHeading(360)` → `heading = 720` → index flèche 16
  (planche de 16), index direction 8 (planche de 8) : `DrawPartialSprite`
  lit hors planche ; le texte affiche « 360 ». La démo boucle à 359 → 0, mais
  un compas réel peut renvoyer 360,0.
- **Correctif** : normaliser dans `SetHeading` (`h = fmodf(h, 360); if (h <
  0) h += 360;`), garder un seul membre `heading ∈ [0, 360)` et supprimer la
  gymnastique `+360 / >720 / <360` de `Update()`. Les trois `DrawXxx`
  utilisent `heading` directement.
- **Validation** : `--verify road` **doit** rester identique (même cap 0 au
  démarrage, mêmes indices pour tout cap < 360) ; visuel sur la démo.

### B8 — `ScoutEyeModel::Update` écrase la pose de la tête

- **Où** : `src/vanassistant/pages/assistant/models/ScoutModel.h:138`
  (`rotationMatrix = matRotX * matRotY`) contre l. 356 et 430 (mâchoire et
  micro : `rotationMatrix = rotationMatrix * matRotX`, composition).
- **Symptôme** : `Scout::Update()` pose la même rotation sur les cinq
  modèles, puis chaque `Model::Update()` (appelé par `SceneWidget::Update`)
  ajoute sa part. Les yeux **remplacent** la pose au lieu de la composer : ils
  ne suivent que la translation de la tête. Invisible aujourd'hui parce que
  la rotation de la tête est quasi nulle (B9) ; les yeux se détacheraient dès
  qu'elle bougerait.
- **Correctif** : composer au lieu de remplacer. Les matrices multiplient des
  vecteurs ligne (`p' = p * M`, le facteur de gauche s'applique en premier,
  cf. `J7::PlaceWheel`) : `matRotX * matRotY * rotationMatrix` si
  `pitch`/`yaw` sont un regard **dans le repère de la tête**,
  `rotationMatrix * matRotX * matRotY` s'ils sont une orientation monde (la
  mâchoire et le micro font le second). Et l'`offset` (l. 141-143, ajouté tel
  quel à la translation) doit tourner avec la tête, comme l'offset des roues
  dans `J7::PlaceWheel` (`Matrix4x4::MultiplyVector(rotation, offset)`), sinon
  les yeux glissent sur le visage quand la tête pivote.
- **Validation** : visuel page `assistant` (identique tant que B9 n'est pas
  tranché).

### B9 — `Scout` : animation de tête saturée — à trancher

- **Où** : `src/vanassistant/pages/assistant/Scout.h:13-16` (tirages ±1°,
  ±0,1), l. 128-129 (`animTargetDeltaMax = {0.01, 0.01, 0.01, 0.0005,
  0.0005, 0.0005}`), l. 159-166 (`_clampTarget` borne les valeurs
  **absolues**).
- **Constat** : les tirages sont 10× (translation) et 35× (rotation) plus
  larges que la borne, donc la cible est toujours saturée à ±borne : la tête
  oscille entre deux extrêmes de ±0,01 unité et ±0,0005 rad (**0,03°**,
  invisible). Le nom `DeltaMax` laisse croire à une borne sur le pas, le code
  borne la position.
- **Question à l'utilisateur** : est-ce le « frémissement » voulu ? Si oui,
  renommer (`animPoseMax`), réduire les tirages à l'échelle de la borne et
  documenter. Si non, fixer les ordres de grandeur (par ex. borne ±0,05 rad /
  ±0,03 unité, tirages du même ordre) et valider visuellement — B8 devient
  alors visible et doit être appliqué avant.
- **Au passage** : `t` (l. 209) peut dépasser 1 avant l'interpolation
  (dépassement d'une frame) — clamp `t` à 1 avant d'interpoler.

---

### B14 — Sprites à transparence dessinés en `NORMAL` : visibles sur le framebuffer

- **Où** : `CompassWidget.h` (`DrawArrow`, `DrawDirection`),
  `DistanceWidget.h` (`Render`, `distanceBackSprite`). Signalé par
  l'utilisateur sur le Pi (`PI_FB`) le 2026-09-15.
- **Symptôme** : carré blanc autour de la flèche de cap, boîtes blanches
  autour des icônes Σ (total) et » (parcours). Invisible sous X11.
- **Cause** : `compassarrow.h` (2 906 pixels `0xFFFFFF00`), `compassdir.h`,
  `distanceback2.h` (206) ont des pixels **blancs à alpha 0**, dessinés en
  mode `NORMAL`, qui copie RGBA tel quel dans le draw target. Les backends
  GL de PGE compositent le calque sur du noir (`GL_BLEND`) et cachent ces
  pixels ; `LinuxFBGRenderer::DisplayFrame()` convertit RGB et ignore
  l'alpha. Preuve : dump `widgetbench --page road` → 1 069 pixels à alpha 0
  dont 319 blancs, tous dans ces deux zones ; aucun sur `menu | park`.
- **Correctif** : `SetPaintMode(Mode::MASK)` autour des trois tracés (les
  sprites n'ont que des alphas 0 ou 255 : `MASK` donne exactement l'image
  X11, et laisse en plus le fond — les étoiles — sous les pixels
  transparents, que `NORMAL` écrasait en noir). Draw target désormais
  opaque sur `road`.
- **Garde-fou** : `widgetbench` signale désormais les pixels à alpha < 255
  du draw target par page (`! N pixels with alpha < 255 …`) : ce bug se voit
  sur x86 sans le Pi.
- **Validation** : `--verify road` change (l'alpha des 1 069 pixels et 54
  pixels d'étoiles réapparus sur 8 frames — seule différence avec l'ancien
  rendu composité) ; capture QEMU `bcm2708_fb` : flèche et icônes propres.
  Visuel sur le Pi à faire.

## Lot C — série (règle 3 : sur feu vert seulement)

### B7b — `SerialProtocol::ReadSerial` : `memcpy` sans vérifier la longueur

- **Où** : `src/vanassistant/SerialProtocol.h:199` (seul
  `sizeof(J7PacketHeader)` est vérifié), l. 245-298 (`memcpy` de
  `sizeof(Data)` — jusqu'à 257 o — depuis le tampon de lecture).
- **Symptôme** : un `read()` partiel produit un paquet « valide » rempli de
  zéros (le tampon de `DrzSerial_Linux` fait 1024 o remis à zéro : pas de
  crash, des données fausses). Déjà listé dans `plan-migration-canbus.md`
  §1.3-1/2 comme motif de la refonte ; `header.len` n'est jamais confronté à
  `sizeof`.
- **Correctif minimal** (si feu vert) : après `ReadHeader`,
  `if (header.len != sizeof(<Data du type>) || bytesRead < sizeof(header) +
  header.len) return false;`. Ne résout ni le framing ni les paquets collés —
  c'est le rôle de v2.
- **Décision** : appliquer maintenant comme garde-fou, ou laisser mourir avec
  le décodeur v1. Par défaut : **ne pas toucher** (règle 3).

---

## Ordre recommandé

1. Checkpoint → lot A d'un bloc (B1, B3, B6, B7a, B10, B11, B12, B13) →
   `--verify menu|road|park` → validation visuelle globale.
2. Checkpoint → B2 puis B4 (même widget, à valider ensemble) → B5.
3. Décision B9, puis B8 (+ B9 si tranché) → visuel `assistant`.
4. B7b selon décision.

---

## Journal

| Date       | Entrée                                                                 |
| ---------- | ---------------------------------------------------------------------- |
| 2026-09-15 | B14 ajouté (signalé sur le Pi) et appliqué : `MASK` sur la flèche/direction de la boussole et le fond du widget distance ; contrôle d'opacité ajouté à `widgetbench`. Checkpoint `6e6f8f0` (drzengine `fd1da66`) avant le correctif. |
| 2026-09-14 | Plan créé à partir de la revue de code. B1 et B2 reproduits ; les autres constatés à la lecture. Docs `CLAUDE.md`, prompt projet et `docs/audio-pi.md` mises à jour sur l'état du TTS (câblé). |
