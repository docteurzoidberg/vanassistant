# J7 Dashboard IO — carte d'interface tableau de bord (rev2)

Carte KiCad 10 du **hub d'acquisition / série** de VanAssistant : elle lit les
signaux du tableau de bord du Peugeot J7 (voyants, compteurs à impulsions,
jauges analogiques), les agrège dans un ATmega2560 et les redistribue sur
quatre ports série 3,3 V (dont celui du Raspberry Pi qui les affiche) et sur
un bus CAN. Elle embarque aussi une horloge RTC, une EEPROM et une entrée IMU.

C'est le support matériel du firmware `embedded/atmega2560-va-serialhub`
(protocole série v1, `.github/prompts/vanassistant.prompt.md` §6 et §14) et du
nœud « ATmega2560 DASH » de la migration CAN (`docs/plan-migration-canbus.md`).

| | |
| --- | --- |
| Révision | rev2 — **pas encore fabriquée** (design en cours) |
| Format | KiCad 10.0 (fichiers convertis à la main le 2026-09-17 depuis un projet KiCad 8/9) |
| PCB | 4 couches (F.Cu · In1 = GND · In2 = PWR · B.Cu), 174,2 × 99,1 mm, 4 trous M3 |
| Schéma | une seule feuille, 122 composants |
| Source d'origine | projet KiCad personnel sur le poste Windows (hors repo) |

## Fichiers

| Fichier | Rôle |
| --- | --- |
| `j7dashboardio_rev2.kicad_pro` | projet (règles de design, netclasse `Default` 0,25 mm / clearance 0,2 mm) |
| `j7dashboardio_rev2.kicad_sch` | schéma |
| `j7dashboardio_rev2.kicad_pcb` | routage |
| `dashboardiolib.pretty/` | empreintes propres au projet (`COVER_3D_MODEL`) |
| `j7dashboardio_rev2.round-tracks-config` | réglages du plugin *Round Tracks* |

Ignorés par git (`.gitignore` racine) : `*-backups/`, `fp-info-cache`,
`*.kicad_prl`, verrous `*.lck`, sorties Specctra/Gerber.

### Bibliothèques externes requises

Le projet dépend des bibliothèques personnelles `drz` (hors repo) :

| Alias attendu par les fichiers | Type | Emplacement |
| --- | --- | --- |
| `drz-symbols` | symboles | `symbols/drz-symbols.kicad_sym` de la bibliothèque `drz` |
| `drz-lib` | empreintes | `footprints/drz-lib.pretty` de la bibliothèque `drz` |
| `PCM_Crystal_AKL` | symboles (X1) | paquet PCM, non installé sous KiCad 10 |

Les modèles 3D de ces empreintes sont référencés par la variable KiCad
`DRZ_3DMODEL_DIR` (*Préférences → Configurer les chemins*), qui pointe sur le
dossier `3d models` de la bibliothèque `drz`. Sans elle, la carte s'ouvre
normalement et ces composants manquent seulement dans la vue 3D.

Attention : la table globale KiCad 9/10 enregistre `drz-lib.pretty` sous
l'alias **`drz-footprints`**, alors que 44 symboles du schéma pointent vers
`drz-lib:…` (alias de l'époque KiCad 8). Les empreintes déjà posées sont
embarquées dans le `.kicad_pcb`, donc le board s'ouvre, mais *Update PCB from
schematic* et *Update footprints from library* échoueront tant que l'alias
`drz-lib` n'existe pas (à ajouter dans la table projet ou globale).

## Architecture

```
 véhicule (12 V, +APC / CHASSIS)                          carte (5 V / 3,3 V, masse commune)
 ─────────────────────────────                          ────────────────────────────────────
 DP2 +APC ──┬── D19 TVS ──► PS1 Traco THN 15-1211N ──► +5V ──► U1 régulateur ──► +3.3V
 DP1 CHASSIS┘                       (12 V → 5 V, 15 W)

 DL1…DL8  8 voyants ── 3,3 kΩ + TVS ──► Q1…Q8  AQY282S ──► DDL0…7 ──► U3 PCF8574 (I2C 0x2x)
 DD1, DD2 2 impulsions ─ 3,3 kΩ + TVS ─► Q11, Q12 AQY282S ─► DINT0/1 ─► U1 D3 / D2 (INT)
 DA1, DA2 2 jauges ─────── TVS ── 200 k / 100 k ─────────► DA0/1 ───► U1 A0 / A2 (ADC)

                                    U1 Mega Pro Embed CH340G (ATmega2560)
                                    ├─ I2C : U2 PCF8574 → 8 LED état (D11…D18)
                                    │        U8 DS3231 RTC + BT1 CR2032, U7 AT24C32 EEPROM
                                    │        J1 module IMU MPU9250, I2C1 (JST-XH 5)
                                    ├─ SPI : U4 MCP2515 (X1 8 MHz) → U5 TJA1050 → J2 CANH/CANL
                                    │        JP3 + R22 120 Ω = terminaison
                                    ├─ UART0…3 ─► IC1 TXB0108 (5 V → 3,3 V) ─► S1, S3, S2, SERIAL_PI (JST-XH 4)
                                    └─ D40/42/44/46 ◄─ SW1 DIP ×4 « SERIAL OUTPUTS »
```

### Alimentation

- Entrée véhicule sur cosses Faston TE 928814-1 : **DP2 = +APC** (+12 V après
  contact) et **DP1 = CHASSIS**. TVS D19 en entrée.
- PS1 Traco **THN 15-1211N** (9–18 V → 5 V, 15 W) fournit le +5 V de toute la
  carte ; le +3,3 V vient du régulateur du module Mega Pro Embed (U1).
- **Masse commune volontaire** : `CHASSIS` est relié à `GND` et `+12V` à
  `+APC` (décision confirmée le 2026-09-17 — le TJA1050 et les entrées ont
  besoin d'une référence commune ; l'isolation galvanique du DC/DC n'est pas
  exploitée). KiCad signale ces deux fusions en ERC (`multiple_net_names`) :
  c'est attendu.
- Trous de fixation H1–H4 (M3, pastille + vias) sur `GND`.

### Entrées véhicule

| Cosse(s) | Net d'entrée | Étage | Net MCU | Destination |
| --- | --- | --- | --- | --- |
| DL1…DL8 | ID0…ID7 | 3,3 kΩ série, TVS D1…D8, PhotoMOS AQY282S Q1…Q8 | DDL0…DDL7 | U3 PCF8574 (I2C) |
| DD1, DD2 | II0, II1 | 3,3 kΩ (R27, R41), TVS D20, D21, PhotoMOS Q11, Q12 | DINT0, DINT1 | U1 D3 (INT5), D2 (INT4) — impulsions compteur / compte-tours |
| DA1, DA2 | IA0, IA1 | TVS D9, D10, diviseur 200 kΩ / 100 kΩ (R5/R6, R15/R16 → ÷3) | DA0, DA1 | U1 A0, A2 — jauges analogiques |

Les PhotoMOS ont leur cathode LED et un côté MOSFET sur `GND` : ils font la
translation 12 V → logique (collecteur ouvert), pas une isolation galvanique.

#### Affectation des voyants (indexée à partir de 0)

Ordre retenu (décision du 2026-09-17 : numérotation à partir de 0, la légende
dessinée dans le schéma est encore numérotée `DDL1…DDL8` — à renuméroter).

| Index | Cosse | Net | Bit U3 (PCF8574) | Signal véhicule |
| --- | --- | --- | --- | --- |
| 0 | DL1 | DDL0 | P0 | pression d'huile |
| 1 | DL2 | DDL1 | P1 | clignotants |
| 2 | DL3 | DDL2 | P2 | charge alternateur |
| 3 | DL4 | DDL3 | P3 | warning |
| 4 | DL5 | DDL4 | P7 | problème |
| 5 | DL6 | DDL5 | P6 | feux de croisement |
| 6 | DL7 | DDL6 | P5 | feux de route |
| 7 | DL8 | DDL7 | P4 | préchauffage |
| — | DD1 | II0 → DINT0 | — | vitesse (impulsions) |
| — | DD2 | II1 → DINT1 | — | régime moteur (impulsions) |
| — | DA1 | IA0 → DA0 | — | jauge carburant |
| — | DA2 | IA1 → DA1 | — | température d'eau |

Le câblage de U3 n'est pas monotone : **P4…P7 sont inversés** (P4 = DDL7,
P5 = DDL6, P6 = DDL5, P7 = DDL4). À prendre en compte dans le firmware.

### Expanders I2C et LED d'état

| Circuit | Adresse (7 bits) | Rôle | Bits |
| --- | --- | --- | --- |
| U3 PCF8574T | `0x20` + A0, A1 = A2 = GND, A0 par **JP2** (B = GND, A = +5V) | lecture des 8 voyants | voir tableau ci-dessus |
| U2 PCF8574T | `0x20` + A0, A1 = A2 = GND, A0 par **JP1** | pilote 8 LED d'état D11…D18 via 330 Ω (R28…R35) | P0 = DLED3, P1 = DLED2, P2 = DLED1, P3 = DLED0, P4 = DLED4, P5 = DLED5, P6 = DLED6, P7 = DLED7 |

JP1 et JP2 sont des ponts à souder 3 plots : ils **doivent** être fermés d'un
côté (A0 flottant sinon) et sur des côtés différents pour donner deux adresses
distinctes (`0x20` / `0x21`). Pull-ups I2C R25, R26 = 4 kΩ vers +5 V.

Autres esclaves I2C : U8 DS3231 (`0x68`, pile CR2032 BT1 sur VBAT), U7 AT24C32
(`0x50`…, WP à la masse), module IMU sur J1, et le connecteur d'extension
I2C1.

### Ports série

Les quatre UART de l'ATmega2560 passent par IC1 **TXB0108** (côté B = 5 V,
côté A = 3,3 V) et sortent en **logique 3,3 V** sur des embases JST-XH 4
points (brochage identique : `1 = +5V, 2 = TX, 3 = RX, 4 = GND`, TX/RX vus
depuis la carte).

| Embase | UART | Nets | Remarque |
| --- | --- | --- | --- |
| SERIAL_PI | Serial3 (D14/D15) | TX3_OUT / RX3_OUT | vers le Raspberry Pi (`--serial /dev/ttyAMA0 --bauds 115200`) |
| S1 | Serial0 (RX0/TX0) | TX0_OUT / RX0_OUT | partagé avec l'USB CH340G du module (programmation) |
| S2 | Serial2 (D16/D17) | TX2_OUT / RX2_OUT | |
| S3 | Serial1 (D18/D19) | TX1_OUT / RX1_OUT | |

Les ports sont **génériques, entrée ou sortie** : le DIP **SW1** (`SSEL0…3`
→ D46, D44, D42, D40) indique au firmware quels ports sont des *entrées*
(capteurs ou sources de données externes, agrégées) et quels ports sont des
*sorties* (émission de l'agrégat complet : Pi qui l'affiche, ou tout autre
périphérique qui a besoin de l'ensemble des données).

Câblage actuel : `+5V → 4 kΩ (R36…R39) → interrupteur → SSELx → MCU`, sans
pull-down côté MCU. Interrupteur fermé = HIGH, **ouvert = entrée flottante**
(et `INPUT_PULLUP` rendrait les deux positions identiques). À corriger avant
fabrication : soit pull-downs sur `SSEL0…3`, soit interrupteurs vers `GND` +
`INPUT_PULLUP` (les 4 kΩ deviennent alors inutiles).

### Bus CAN

- U4 **MCP2515** sur SPI (D50 MISO, D51 MOSI, D52 SCK, CS = D10 `CANCS`,
  INT = D11 `CANINT`), quartz X1 8 MHz.
- U5 **TJA1050** (5 V, `S` à la masse = mode haute vitesse) → bornier à vis
  J2 Phoenix MKDS 1,5/2 : `1 = CANH, 2 = CANL`.
- **JP3** (cavalier 2 points) met la terminaison R22 = 120 Ω entre CANH et
  CANL.

Voir `docs/plan-migration-canbus.md` (risque R1 : le TJA1050 alimenté en 5 V
n'est pas destiné à un Pi ; ici il ne parle qu'à l'ATmega, en 5 V).

### Brochage ATmega2560 (U1, Mega Pro Embed CH340G)

| Pin | Net | Fonction |
| --- | --- | --- |
| D2, D3 | DINT1, DINT0 | impulsions (régime, vitesse) sur interruptions externes |
| A0, A2 | DA0, DA1 | jauges (carburant, température) |
| D10, D11 | CANCS, CANINT | MCP2515 |
| D50, D51, D52 | MISO, MOSI, SCK | SPI |
| D20, D21 | SDA, SCL | I2C (pull-ups 4 kΩ) |
| D14…D19 | TX3/RX3, TX2/RX2, TX1/RX1 | UART 1–3 |
| RX0/TX0 | RX0, TX0 | UART 0 + USB CH340G |
| D40, D42, D44, D46 | SSEL3…SSEL0 | DIP SW1 |
| AREF | +5V | **relié directement au +5 V** — le firmware ne doit jamais sélectionner une référence interne (`analogReference(EXTERNAL)` obligatoire), sous peine de court-circuiter la référence interne |
| VIN, RESET, ICSP | — | non câblés |
| autres D/A | — | libres (47 broches sans flag *no-connect*) |

## Vérifications et points ouverts (état au 2026-09-17)

Résultat de la revue via Konnect (ERC/DRC `kicad-cli` 10.0.6 + audits) :

- [ ] **Alias d'empreintes `drz-lib`** absent de la config KiCad 10 (44
  symboles) — ajouter l'alias avant toute synchro schéma → PCB.
- [ ] **DIP SW1 sans pull-down** : `SSEL0…3` flottent interrupteur ouvert
  (voir « Ports série ») — ajouter des pull-downs ou basculer en
  interrupteurs vers `GND` + `INPUT_PULLUP`.
- [ ] **AREF sur +5 V** : garder tel quel et verrouiller
  `analogReference(EXTERNAL)` dans le firmware, ou libérer AREF (100 nF vers
  GND).
- [ ] **Légende du schéma** : 24 labels globaux flottants (x ≈ 49,5 / 73,7)
  numérotés `DDL1…DDL8` → convertir en texte et renuméroter `DDL0…DDL7`
  (`DDL8` n'existe pas comme net).
- [ ] **U8 DS3231 VBAT** : ERC « power input not driven » — ajouter un
  `PWR_FLAG` sur le net de BT1+.
- [ ] **U1** : poser des flags *no-connect* sur les 47 broches libres pour
  assainir l'ERC.
- [ ] **Symbole `drz-symbols:TJA1050`** : pins GND / VCC / S déclarées
  *bidirectional* (4 avertissements `pin_to_pin`) — corriger la lib.
- [ ] **Rails** : pas de condensateur d'entrée sur +APC devant PS1 (Traco en
  recommande un pour la CEM) ; vérifier que C4/C6 (22 µF) sont bien sur +5 V
  et +3,3 V.
- [ ] Deux moignons de fil de 0,0127 mm sur GND et 15 extrémités hors grille
  (ménage).
- [ ] 30 symboles désynchronisés de leurs bibliothèques après le passage en
  KiCad 10 (*Update Symbols from Library* quand voulu). Q1…Q12 utilisent le
  symbole `Isolator:PC817` avec la valeur `AQY282S`.
- [ ] BOM : pas de MPN sur U1, U4, U5, U7, U8.
- [ ] **PCB : DRC = 170 violations** (32 erreurs de clearance/zone, 20 items
  non connectés, 150 règles) — à traiter avant fabrication.

Deux fusions de nets sont **volontaires** et resteront signalées par l'ERC :
`CHASSIS`/`GND` et `+12V`/`+APC`.

## Outillage

- Ouvrir avec KiCad ≥ 10.0 (les bibliothèques `drz` doivent être déclarées).
- Konnect (serveur MCP KiCad) est configuré côté Claude Code pour l'ERC/DRC,
  les audits et les exports ; il attend des chemins Windows et lit le board
  ouvert dans KiCad par IPC. Toute modification des fichiers `.kicad_*` passe
  par KiCad ou par Konnect, jamais par édition texte.
