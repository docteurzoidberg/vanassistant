# Plan de migration — protocole J7 série → bus CAN (« VA-Bus v2 »)

> Document de planification vivant. **Aucun code n'est écrit tant que ce plan
> n'est pas validé.** Chaque session de travail met à jour la section
> « Progression » et le « Journal des décisions ».
>
> Dépôts concernés : `vanassistant` (app, outils, firmwares, ce plan) et
> `drzengine` (couche transport `IDrzSerial` → future `IDrzCan`).

---

## Progression de la planification

| # | Étape de planification                                        | État        | Session    |
| - | ------------------------------------------------------------- | ----------- | ---------- |
| 1 | Inventaire de l'existant (acteurs, format v1, défauts)         | ✅ fait      | 2026-09-11 |
| 2 | Capacités matérielles CAN par nœud (Pi, ATmega, ESP32, Victron)| ✅ fait      | 2026-09-11 |
| 3 | Architecture cible (couches, transports, sélection CLI)        | ✅ proposée  | 2026-09-11 |
| 4 | Plan d'adressage CAN + catalogue des messages                  | ✅ proposé   | 2026-09-11 |
| 5 | Binding série (compat outils / simulation)                     | ✅ proposé   | 2026-09-11 |
| 6 | Stratégie de test & simulation                                 | ✅ proposée  | 2026-09-11 |
| 7 | Découpage en phases avec critères de sortie                    | ✅ proposé   | 2026-09-11 |
| 8 | Décisions ouvertes tranchées par l'utilisateur (§8)            | ⏳ en cours | —          |
| 9 | Relecture finale du catalogue (unités, plages, périodes)       | ⏳ à faire  | —          |
| 10| Gel de la spec v2.0 → feu vert implémentation                  | ⏳ à faire  | —          |

Légende : ✅ fait · ✅ proposé (rédigé, en attente de validation) · ⏳ à faire.

---

## 0. Objectifs et contraintes

**Objectif** : faire circuler les données du van (tableau de bord, IMU, énergie,
TTS) sur un **bus CAN physique** entre les nœuds embarqués et le Raspberry Pi
Zero W qui exécute VanAssistant.

**Contraintes non négociables** (issues de la demande) :

1. **Le lien série reste supporté** pour :
   - les tests en local sur PC (pty `socat`, pas de matériel) ;
   - la simulation avec `tools/serial-gui` ;
   - la compatibilité avec les outils actuels.
2. Une seule logique applicative côté VanAssistant : la page `PageRoad`
   ne doit pas savoir si la vitesse est arrivée par CAN ou par série.
3. Cibles : le Pi Zero W (Buildroot, cible de production) est prioritaire ;
   `LINUX_X11` (dev) doit pouvoir simuler sans matériel ; `WASM` et `WIN`
   n'ont pas de bus (transport nul).
4. Les firmwares compagnons (`embedded/`) migrent aussi — ils sont la source
   des données.

**Hors périmètre** (pour l'instant) : CAN-FD, sécurité/authentification des
trames, mise à jour firmware par le bus, interconnexion avec un bus CAN
constructeur (le Peugeot J7 n'en a pas — le bus est entièrement privé).

---

## 1. État des lieux

### 1.1 Acteurs et transports actuels

```
 ┌──────────────────────┐   UART 115200   ┌──────────────────────┐   UART 115200   ┌────────────────────┐
 │ ESP32-S3 IMU sender  │ ──────────────► │ ATmega2560 serialhub │ ──────────────► │ Pi Zero W          │
 │ (QMI8658, LCD rond)  │                 │ Serial1..3 → Serial  │  /dev/ttyAMA0   │ VanAssistantApp    │
 └──────────────────────┘                 │ + lecture tableau de │                 │ SerialProtocol.h   │
                                          │   bord (câblage J7)  │                 └────────────────────┘
                                          └──────────────────────┘
 ┌──────────────────────┐   pty socat     ┌────────────────────┐
 │ tools/serial-gui     │ ◄─────────────► │ VanAssistantApp    │   (simulation PC, sans matériel)
 └──────────────────────┘                 └────────────────────┘
 ┌──────────────────────┐
 │ Victron SmartShunt / │   VE.Direct (UART texte/hex) — aucun nœud ne le lit aujourd'hui
 │ Orion               │
 └──────────────────────┘
```

Fichiers de référence :

| Rôle                         | Fichier                                                        |
| ---------------------------- | -------------------------------------------------------------- |
| Protocole côté app           | `src/vanassistant/SerialProtocol.h`                            |
| Récepteur applicatif         | `src/vanassistant/VanAssistantApp.{h,cpp}` (handlers `//TODO`) |
| Sélection port série (CLI)   | `src/main.cpp` (`--serial`, `--bauds`)                         |
| Transport                    | `drzengine/include/IDrzSerial.h`, `DrzSerial_Linux.h`, `DrzSerial_Null.h` |
| Instanciation transport      | `drzengine/src/DrzEngine_PGE.cpp:56-63`                        |
| Hub ATmega                   | `embedded/atmega2560-va-serialhub/src/main.cpp`                |
| Émetteur IMU ESP32           | `embedded/esp32-s3-va-imu-sender/src/{main.cpp,SerialProtocol.h}` |
| Simulateur                   | `tools/serial-gui/src/main.cpp` (inclut `SerialProtocol.h` de l'app) |

### 1.2 Format filaire v1

En-tête `J7PacketHeader { uint8_t type; uint32_t len; }` suivi du `struct`
brut copié par `memcpy`. Pas de marqueur de début, pas de CRC, pas d'échappement.

| Type | Nom                   | Payload (struct)         | Taille x86/ARM/Xtensa | Taille AVR attendue | Émetteur réel   |
| ---- | --------------------- | ------------------------ | --------------------- | ------------------- | --------------- |
| 0    | `J7_SAY_TEXT`         | `u8 len; char[256]`      | 257                   | 257                 | hub, serial-gui |
| 1    | `J7_DASHBOARD`        | 4×u8, u16, 2×u32, 8×bool | 24                    | 22                  | hub, serial-gui |
| 2    | `J7_IMU`              | 9×float (app) / 6×float (firmwares) | 36 / 24    | 24                  | ESP32           |
| 3    | `VICTRON_SMART_SHUNT` | floats + int + bool + `std::string` | non sérialisable | —             | personne        |
| 4    | `VICTRON_ORION`       | idem                     | non sérialisable      | —                   | personne        |

Taille de l'en-tête : **8 octets** sur x86/ARM32/Xtensa (padding après le
`uint8_t`), **5 octets attendus sur AVR** (alignement 1). Vérifié par
compilation x86 le 2026-09-11 ; à confirmer avec `avr-gcc` (toolchain
PlatformIO absente de cette machine).

Signaux v1 du tableau de bord et leur échelle :

| Champ           | Type | Échelle       | Remarque                                  |
| --------------- | ---- | ------------- | ----------------------------------------- |
| `fuelgauge`     | u8   | 0–255 = 0–100 % |                                         |
| `speed`         | u8   | 1 km/h        | plafond 255 km/h                          |
| `battery`       | u8   | 0,1 V         | plafond 25,5 V                            |
| `rpm`           | u8   | ×100 tr/min   | pas de capteur sur le J7 (réservé)        |
| `coolant_temp`  | u16  | 0,1 °C        | **non signé** → pas de température négative |
| `odometer`      | u32  | 1 km          |                                           |
| `trip`          | u32  | 0,1 km        |                                           |
| `lamp_*` (×8)   | bool | —             | 8 octets pour 8 bits                      |

### 1.3 Défauts constatés dans v1 (motivent la refonte)

1. **Pas de framing** : `SerialProtocol::ReadSerial()` suppose qu'un `read()`
   renvoie exactement un paquet complet. Un paquet coupé en deux `read()`
   ou deux paquets collés sont perdus ou mal décodés. Pas de resynchronisation
   possible faute de marqueur de début.
2. **Pas d'intégrité** : aucun CRC ; un octet corrompu sur l'UART passe
   inaperçu (`header.len` n'est même pas vérifié contre `sizeof`).
3. **Trois copies divergentes de la définition** :
   - IMU : 9 floats (app, avec magnéto) vs 6 floats (ESP32 et ATmega). L'app
     copie 36 octets d'un tampon qui n'en contient que 24 → magnéto = résidus.
   - ATmega : en-tête 5 octets vs 8 → incompatible bit-à-bit avec le Pi.
   - ESP32 nomme le type `J7_IMU_DATA`, l'app `J7_IMU` (même valeur, mais
     rien ne garantit la synchronisation).
4. **Hub ATmega** : émet `println("P"|"T"|"I"|"D")` (texte + `\r\n`) avant
   chaque paquet binaire → l'app voit `0x50` comme un type inconnu.
   `sendDashboardPacket()` copie `imuData` au lieu de `dashboardData`
   (`embedded/atmega2560-va-serialhub/src/main.cpp:150`). Périodes IMU et
   dashboard à 0 ms → saturation de l'UART de sortie.
5. **Victron** : `std::string` dans un struct `memcpy`'é sur le fil ; les
   types 3 et 4 ne sont pas traités dans `ReadSerial()`. Jamais fonctionnel.
6. **Couplage transport/protocole** : `SerialProtocol` appelle directement
   `DrzSerial::Get()`. Impossible de brancher un autre transport sans
   réécrire le décodeur.
7. **Topologie en chaîne** : IMU → hub → Pi. Le hub réémet ; une panne du hub
   coupe tout, et chaque saut ajoute de la latence.
8. **Aucun mécanisme de présence** : le « ping » `P` n'est ni parsé ni
   exploité ; l'app ne sait pas si un capteur est absent.

### 1.4 Capacités matérielles CAN par nœud

| Nœud                | Contrôleur CAN                          | Ce qu'il manque                                        | Notes                                                                                  |
| ------------------- | --------------------------------------- | ------------------------------------------------------ | -------------------------------------------------------------------------------------- |
| Pi Zero W           | aucun en natif                          | MCP2515 ou MCP2518FD sur SPI (module/HAT) + transceiver | Kernel `bcmrpi` déjà configuré : `CAN=m CAN_RAW=m CAN_DEV=m CAN_MCP251X=m CAN_MCP251XFD=m SPI_BCM2835=m CAN_SLCAN=m CAN_VCAN=m CAN_GS_USB=m` (vérifié dans `~/sdk/buildroot/output/build/linux-custom/.config`). Il faut en plus : `dtparam=spi=on` + `dtoverlay=mcp2515-can0,...` dans `config.txt`, les modules dans le rootfs, et `iproute2` (le `ip` de busybox ne sait pas configurer un lien CAN). |
| ATmega2560 (dash)   | aucun                                   | module MCP2515 + TJA1050 sur SPI (D50–D52 + CS + INT)  | Bibliothèques Arduino matures (`autowp/arduino-mcp2515`, `coryjfowler/mcp_can`). RAM 8 Ko : le protocole doit rester léger (pas de tampon 1 Ko × 4). |
| ESP32-S3 (IMU)      | **TWAI natif** (CAN 2.0B)               | uniquement un transceiver 3,3 V (SN65HVD230 / TJA1051T/3) | Driver `driver/twai.h` d'ESP-IDF, dispo sous Arduino-ESP32 3.x. USB-CDC reste dispo pour le binding série. |
| Victron (Shunt, Orion) | VE.Direct (UART 19200, texte/hex)    | un nœud passerelle                                     | Ni le SmartShunt ni l'Orion XS ne parlent VE.Can. Passerelle à créer (ESP32 conseillé : 2 UART + TWAI). Hors périmètre v2.0, prévu dans le catalogue. |
| PC de dev (X11)     | `vcan0` (module `vcan`), ou adaptateur USB (`gs_usb`, CANable) | rien pour simuler                        | SocketCAN + `can-utils` (`candump`, `cansend`, `cangen`, `canplayer`) + `python-can` / `cantools`. |
| WASM / Windows      | —                                       | —                                                      | Transport nul (WASM) ; Windows : série seulement, `DrzSerial_Win` n'existe pas encore (hors périmètre). |

Bus physique : le J7 est un véhicule sans électronique ; le câblage est court
(< 10 m), un débit de **500 kbit/s** est confortable. Paire torsadée, 120 Ω
à chaque extrémité, masse commune, une seule paire de terminaisons.

---

## 2. Architecture cible

### 2.1 Principe : un seul format de message, plusieurs transports

L'idée centrale : **la trame CAN devient l'unité de base du protocole, y
compris sur le lien série.** Le lien série ne transporte plus des structs
propriétaires mais des trames CAN encapsulées. Conséquences :

- l'app n'a qu'un décodeur (trame CAN → signaux), quel que soit le transport ;
- la simulation sur PC peut utiliser `vcan0` (SocketCAN virtuel) **ou** un
  pty série, avec exactement les mêmes trames ;
- les outils CAN standards (`candump`, `cansend`, `canplayer`, SavvyCAN,
  `cantools`) fonctionnent aussi bien sur le vrai bus que sur la simulation ;
- un nœud sans contrôleur CAN (ou en phase de transition) peut se brancher en
  série et être vu comme un nœud CAN grâce au module kernel `slcan`.

```
                     ┌───────────────────────────────────────────────┐
                     │  VanAssistantApp  (IVaBusReceiver)            │
                     │  OnDashMotion(), OnImuAccel(), OnText()…       │
                     └───────────────▲───────────────────────────────┘
                                     │ signaux décodés (unités physiques)
                     ┌───────────────┴───────────────────────────────┐
                     │  VaBus  (catalogue v2 : ID → pack/unpack)      │   vanassistant/protocol/
                     │  généré depuis vabus.dbc                       │   (partagé app / outils / firmwares)
                     └───────────────▲───────────────────────────────┘
                                     │ CanFrame { id, dlc, data[8], flags }
                     ┌───────────────┴───────────────────────────────┐
                     │  IDrzCan  (drzengine)  ReadFrame / WriteFrame  │
                     ├──────────────┬──────────────┬─────────────────┤
                     │ DrzCan_Socket│ DrzCan_Slcan │ DrzCan_Null     │
                     │ (can0/vcan0) │ (sur IDrzSerial)│ (WASM)       │
                     └──────────────┴──────┬───────┴─────────────────┘
                                           │
                                     IDrzSerial (existant, inchangé)
```

Couches :

| Couche               | Où              | Rôle                                                                                              |
| -------------------- | --------------- | ------------------------------------------------------------------------------------------------- |
| `IDrzCan` / `DrzCan` | drzengine       | Interface transport : `Open(cfg)`, `ReadFrame(CanFrame&) → bool`, `WriteFrame(const CanFrame&)`, `Close()`. Façade statique comme `DrzSerial`. |
| `DrzCan_SocketCan`   | drzengine       | Linux : socket `PF_CAN/SOCK_RAW`, non bloquant, filtres kernel optionnels.                         |
| `DrzCan_Slcan`       | drzengine       | Encapsule/désencapsule des trames au format SLCAN sur un `IDrzSerial`. Machine à états octet par octet (résout 1.3-1). |
| `DrzCan_Null`        | drzengine       | WASM : jamais de trame.                                                                            |
| `VaBus` (catalogue)  | vanassistant    | Définition unique des IDs, signaux, échelles. **Générée** (voir §3.8). Zéro `std::string`, zéro `memcpy` de struct. |
| `IVaBusReceiver`     | vanassistant    | Remplace `ISerialProtocolReceiver` : une méthode par message, arguments en unités physiques (`float km_h`), plus `OnNodePresence(node, alive)`. |
| Pages                | vanassistant    | Inchangées dans leur API ; le câblage des handlers (`//TODO` actuels) se fait en même temps.       |

### 2.2 Sélection du transport (ligne de commande)

| Argument                              | Transport           | Cas d'usage                                          |
| ------------------------------------- | ------------------- | ---------------------------------------------------- |
| `--can can0`                          | `DrzCan_SocketCan`  | Pi en production (MCP2515), PC avec adaptateur USB   |
| `--can vcan0`                         | `DrzCan_SocketCan`  | Simulation PC sans matériel                          |
| `--serial /dev/ttyAMA0 --bauds 115200`| `DrzCan_Slcan`      | Pi sans contrôleur CAN (palier intermédiaire), PC ↔ pty socat, PC ↔ nœud via USB |
| aucun                                 | `DrzCan_Null`       | WASM, démo sans données                              |
| `--protocol j7v1` (transitoire)       | ancien `SerialProtocol` | Rétro-compat le temps de migrer les outils (supprimé en phase 6) |

---

## 3. Spécification VA-Bus v2 (proposition)

### 3.1 Paramètres bus

| Paramètre         | Valeur proposée | Justification                                                       |
| ----------------- | --------------- | ------------------------------------------------------------------- |
| Norme             | CAN 2.0B, trames de données standard (11 bits) | Suffisant (< 30 IDs), supporté par MCP2515 et TWAI, plus lisible en `candump`. Les 29 bits restent utilisables plus tard sans casser les IDs 11 bits. |
| Débit             | **500 kbit/s**  | Câblage court ; marge ×20 sur la charge estimée (§3.10). 250 kbit/s en repli si parasites. |
| Terminaison       | 2 × 120 Ω       | Aux deux extrémités physiques du câble.                             |
| Endianness        | **little-endian** (Intel) pour tous les signaux multi-octets | Natif sur AVR, Xtensa, ARM, x86 : aucun `bswap` nulle part. |
| Signaux           | entiers à échelle fixe (DBC `factor/offset`) | Pas de `float` sur le fil : portable, compact, lisible par `cantools`. |
| Valeur « inconnue » | max de la plage (ex. `0xFFFF`) | Convention DBC/J1939 : un signal non disponible n'est pas 0. |

### 3.2 Nœuds

| `node_id` | Nom    | Matériel                    | Rôle                                                  |
| --------- | ------ | --------------------------- | ----------------------------------------------------- |
| 0x0       | —      | réservé                     | (broadcast / non attribué)                            |
| 0x1       | `VA`   | Pi Zero W                   | VanAssistant : consomme tout, émet son état et des commandes |
| 0x2       | `DASH` | ATmega2560 (ex-serialhub)   | Acquisition câblage tableau de bord J7                |
| 0x3       | `IMU`  | ESP32-S3                    | Accéléro/gyro (+ attitude calculée), LCD de diagnostic |
| 0x4       | `PWR`  | ESP32 (futur)               | Passerelle VE.Direct : SmartShunt, Orion               |
| 0x5       | `SIM`  | PC (`serial-gui`, scripts)  | Simulateur : émet à la place de n'importe quel nœud   |
| 0x6–0xF   | —      | libres                      | GPS, températures, niveaux d'eau, éclairage…           |

### 3.3 Plan d'adressage (IDs 11 bits)

Priorité CAN = ID le plus bas gagne l'arbitrage. Les plages sont par fonction ;
le `node_id` n'est encodé dans l'ID que pour les messages « par nœud »
(heartbeat, erreurs, acquittements).

| Plage         | Classe                                   | Priorité |
| ------------- | ---------------------------------------- | -------- |
| 0x000–0x07F   | Système : erreurs de nœud (`0x010 + node`) | max    |
| 0x080–0x0FF   | Heartbeat (`0x080 + node`)               | haute    |
| 0x100–0x1FF   | Tableau de bord (`DASH`)                 |          |
| 0x200–0x2FF   | Centrale inertielle (`IMU`)              |          |
| 0x300–0x3FF   | Énergie (`PWR`)                          |          |
| 0x400–0x4FF   | Environnement / extensions futures       |          |
| 0x500–0x5FF   | État de VanAssistant (`VA` → bus)        |          |
| 0x600–0x6FF   | Texte / transferts multi-trames          | basse    |
| 0x700–0x7FF   | Commandes, configuration, calibration    | minimale |

### 3.4 Catalogue des messages

Notation : octets `[a–b]`, types `u8/u16/i16/u32/i32`, LE. Période = cadence
d'émission nominale ; « chg » = émission immédiate sur changement en plus.

#### 0x100 `DASH_MOTION` — `DASH`, 20 Hz, DLC 8

| Octets | Signal         | Type | Échelle  | Unité  | Plage        | Remplace v1                    |
| ------ | -------------- | ---- | -------- | ------ | ------------ | ------------------------------ |
| 0–1    | `speed`        | u16  | 0,1      | km/h   | 0–6553,4     | `speed` u8 (1 km/h)            |
| 2–3    | `rpm`          | u16  | 1        | tr/min | 0–65534      | `rpm` u8 (×100)                |
| 4–5    | `coolant_temp` | i16  | 0,1      | °C     | −3276,8…+3276,6 | `coolant_temp` u16 (négatif impossible en v1) |
| 6–7    | `battery`      | u16  | 0,01     | V      | 0–655,34     | `battery` u8 (0,1 V, plafond 25,5 V) |

#### 0x101 `DASH_LAMPS` — `DASH`, 2 Hz + chg, DLC 3

| Octets | Signal      | Type | Détail                                                                                     |
| ------ | ----------- | ---- | ------------------------------------------------------------------------------------------ |
| 0      | `lamps`     | u8   | bit0 preheat · bit1 notcharging · bit2 oil · bit3 turnsignals · bit4 highbeam · bit5 lowbeam · bit6 warnings · bit7 problem |
| 1      | `lamps_ext` | u8   | réservé : bit0 turn_left · bit1 turn_right · bit2 fog · bit3 handbrake · bit4 door_open · bit5–7 libres |
| 2      | `fuel`      | u8   | 0–255 = 0–100 % (identique v1)                                                             |

#### 0x102 `DASH_ODO` — `DASH`, 1 Hz, DLC 8

| Octets | Signal     | Type | Échelle | Unité |
| ------ | ---------- | ---- | ------- | ----- |
| 0–3    | `odometer` | u32  | 1       | km    |
| 4–7    | `trip`     | u32  | 0,1     | km    |

#### 0x200 `IMU_ACCEL` — `IMU`, 50 Hz, DLC 6

| Octets | Signal  | Type | Échelle | Unité | Plage    |
| ------ | ------- | ---- | ------- | ----- | -------- |
| 0–1    | `acc_x` | i16  | 1       | mg    | ±32,7 g  |
| 2–3    | `acc_y` | i16  | 1       | mg    |          |
| 4–5    | `acc_z` | i16  | 1       | mg    |          |

#### 0x201 `IMU_GYRO` — `IMU`, 50 Hz, DLC 6

| Octets | Signal   | Type | Échelle | Unité | Plage      |
| ------ | -------- | ---- | ------- | ----- | ---------- |
| 0–1    | `gyro_x` | i16  | 0,1     | °/s   | ±3276 °/s  |
| 2–3    | `gyro_y` | i16  | 0,1     | °/s   |            |
| 4–5    | `gyro_z` | i16  | 0,1     | °/s   |            |

#### 0x202 `IMU_MAG` — `IMU`, 10 Hz, DLC 6 — **optionnel**

Le QMI8658 n'a pas de magnétomètre : ce message n'est émis que si un capteur
est ajouté. Signaux `mag_x/y/z` i16, 0,1 µT. (Corrige la divergence 6/9 floats
de v1 : l'absence d'un message est explicite, pas un champ à zéro.)

#### 0x203 `IMU_ATTITUDE` — `IMU`, 20 Hz, DLC 6 — **optionnel, recommandé**

Attitude fusionnée calculée sur l'ESP32 (filtre complémentaire/Madgwick) pour
`PagePark` (mise à niveau du van) et l'animation Scout, sans que le Pi
refasse la fusion.

| Octets | Signal  | Type | Échelle | Unité | Plage   |
| ------ | ------- | ---- | ------- | ----- | ------- |
| 0–1    | `roll`  | i16  | 0,01    | °     | ±180    |
| 2–3    | `pitch` | i16  | 0,01    | °     | ±90     |
| 4–5    | `yaw`   | i16  | 0,01    | °     | 0–360 (sans magnéto : dérive, à documenter) |

#### 0x300 `PWR_SHUNT_1` — `PWR`, 1 Hz, DLC 8

| Octets | Signal         | Type | Échelle | Unité | Remplace v1                      |
| ------ | -------------- | ---- | ------- | ----- | -------------------------------- |
| 0–1    | `batt_voltage` | u16  | 0,01    | V     | `battVoltage` float              |
| 2–3    | `batt_current` | i16  | 0,1     | A     | `battCurrent` float              |
| 4–5    | `soc`          | u16  | 0,1     | %     | (nouveau, dispo sur VE.Direct)   |
| 6–7    | `time_to_go`   | u16  | 1       | min   | `timeToGo` float ; `0xFFFF` = ∞  |

#### 0x301 `PWR_SHUNT_2` — `PWR`, 1 Hz, DLC 8

| Octets | Signal         | Type | Échelle | Unité | Remplace v1                                  |
| ------ | -------------- | ---- | ------- | ----- | -------------------------------------------- |
| 0–3    | `consumed_ah`  | i32  | 0,1     | Ah    | `consumedAh` float                           |
| 4–5    | `aux_voltage`  | u16  | 0,01    | V     | `auxVoltage` float                           |
| 6      | `state`        | u8   | enum    | —     | `state` int (code VE.Direct `CS`)            |
| 7      | `alarm_reason` | u8   | bitmask | —     | `alarm` + `alarmReason` string → code `AR` VE.Direct ; **le texte vit dans l'app** |

#### 0x310 `PWR_ORION` — `PWR`, 1 Hz, DLC 7

| Octets | Signal        | Type | Échelle | Unité | Remplace v1                                        |
| ------ | ------------- | ---- | ------- | ----- | -------------------------------------------------- |
| 0–1    | `input_v`     | u16  | 0,01    | V     | `inputVoltage`                                     |
| 2–3    | `output_v`    | u16  | 0,01    | V     | `outputVoltage`                                    |
| 4      | `state`       | u8   | enum    | —     | `state` (code `CS`) ; `deviceStateText` → table app |
| 5      | `error`       | u8   | enum    | —     | `chargerError` + `chargerErrorText` (code `ERR`)   |
| 6      | `off_reason`  | u8   | bitmask | —     | `offReasonText` (code `OR`) ; bit `deviceStateOff/Fault` dérivés de `state` |

#### 0x080 + `node` `HEARTBEAT` — chaque nœud, 1 Hz, DLC 8

| Octets | Signal          | Type | Détail                                                          |
| ------ | --------------- | ---- | --------------------------------------------------------------- |
| 0      | `proto_version` | u8   | 2 pour cette spec ; l'app refuse ≠ majeur                       |
| 1      | `fw_major`      | u8   |                                                                 |
| 2      | `fw_minor`      | u8   |                                                                 |
| 3      | `status`        | u8   | 0 ok · 1 init · 2 dégradé (capteur absent) · 3 erreur           |
| 4–7    | `uptime`        | u32  | secondes                                                        |

Remplace le ping `P`. Règle côté app : 3 heartbeats manqués (3 s) → nœud
déclaré absent → `OnNodePresence(node, false)` → la page affiche « — » au lieu
de la dernière valeur figée.

#### 0x010 + `node` `NODE_ERROR` — sur événement, DLC 6

| Octets | Signal    | Type | Détail                                        |
| ------ | --------- | ---- | --------------------------------------------- |
| 0–1    | `code`    | u16  | table par nœud (ex. IMU : 1 = QMI8658 absent) |
| 2–5    | `detail`  | u32  | libre                                         |

#### 0x500 `VA_STATE` — `VA`, 1 Hz + chg, DLC 4 — **optionnel**

| Octets | Signal       | Type | Détail                                   |
| ------ | ------------ | ---- | ---------------------------------------- |
| 0      | `page`       | u8   | 0 menu · 1 road · 2 park · 3 assistant   |
| 1      | `flags`      | u8   | bit0 tts_busy · bit1 muted               |
| 2      | `volume`     | u8   | 0–100                                    |
| 3      | `brightness` | u8   | 0–100                                    |

Permet aux nœuds d'afficher un état (LCD de l'IMU), et au simulateur de
vérifier que l'app a bien changé de page.

#### 0x600 `TEXT_START` / 0x601 `TEXT_CONT` — tout nœud → `VA`, DLC 8

Transfert multi-trames simplifié (unidirectionnel, sans contrôle de flux —
inutile vers un Pi). Voir §3.5.

#### 0x610 `SAY_PHRASE` — tout nœud → `VA`, DLC 6

| Octets | Signal      | Type | Détail                                               |
| ------ | ----------- | ---- | ---------------------------------------------------- |
| 0–1    | `phrase_id` | u16  | index dans une table de phrases **côté app**         |
| 2–3    | `arg0`      | i16  | paramètre (ex. température) inséré dans la phrase    |
| 4–5    | `arg1`      | i16  |                                                      |

Recommandé pour les firmwares (aucun texte en flash AVR, une seule trame).
`TEXT_*` reste pour le texte libre (simulateur, debug).

#### 0x700 `CMD` — `VA` → nœud, DLC ≤ 8 ; 0x701 `CMD_ACK` — nœud → `VA`, DLC 4

| Octets | Signal     | Type | Détail                                                                  |
| ------ | ---------- | ---- | ----------------------------------------------------------------------- |
| 0      | `dst_node` | u8   | 0 = tous                                                                |
| 1      | `cmd`      | u8   | 1 `TRIP_RESET` (DASH) · 2 `IMU_LEVEL_ZERO` (IMU) · 3 `IMU_CALIBRATE` · 4 `REBOOT` · 5 `SET_PERIOD` (args : msg u8, période ms u16) |
| 2–7    | `args`     | —    | selon `cmd`                                                             |

`CMD_ACK` : `[src_node][cmd][result u8 (0 ok)][réservé]`.

### 3.5 Transfert multi-trames (`TEXT_START` / `TEXT_CONT`)

```
TEXT_START (0x600) : [tag][total_len][d0 d1 d2 d3 d4 d5]
TEXT_CONT  (0x601) : [tag][seq      ][d0 d1 d2 d3 d4 d5]
tag = (src_node << 4) | (msg_seq & 0x0F)     msg_seq incrémenté par message
```

- `total_len` ≤ 255 ; texte ASCII/Latin-1 (SAM ne lit pas l'UTF-8).
  255 octets = 1 + 42 trames ≈ 12 ms à 500 kbit/s.
- Réassemblage côté `VA` par `tag` ; **timeout 200 ms** entre deux trames →
  message abandonné ; `seq` inattendu → abandonné. Pas de CRC applicatif :
  CAN a déjà un CRC-15 par trame et SLCAN sera protégé (§3.7).
- Alternative écartée : ISO-TP (ISO 15765-2). Le kernel l'a (`CAN_ISOTP=m`)
  mais le contrôle de flux est superflu ici et coûteux sur AVR.

### 3.6 Présence et diagnostic

- Chaque nœud émet `HEARTBEAT` dès son démarrage puis toutes les secondes.
- `VA` maintient une table `node → (dernier heartbeat, version, statut)`.
- Une page « Diagnostic » (future, hors périmètre v2.0) pourrait l'afficher ;
  a minima, `PageRoad` grise ses widgets quand `DASH` est absent.
- `proto_version` majeur différent → l'app ignore le nœud et logue.

### 3.7 Binding série : SLCAN (LAWICEL)

Format ASCII ligne par ligne, terminé par `\r` :

| Direction     | Syntaxe                     | Exemple                     | Sens                                  |
| ------------- | --------------------------- | --------------------------- | ------------------------------------- |
| nœud ↔ app    | `t` + ID hex 3 + DLC 1 + data hex 2×DLC | `t1008E803B80467030105\r` | trame standard 0x100, DLC 8 |
| nœud ↔ app    | `T` + ID hex 8 + DLC + data | `T0000010021234\r`          | trame étendue (non utilisée en v2)    |
| app → nœud    | `O\r` / `C\r`               |                             | ouvrir / fermer le canal              |
| app → nœud    | `S6\r`                      |                             | débit (6 = 500 kbit/s) — ignoré si pas de bus physique |
| app → nœud    | `V\r`, `N\r`                | `V1010\r`                   | version, numéro de série              |
| nœud → app    | `\r` / `\a`                 |                             | OK / erreur (réponse aux commandes)   |

Pourquoi SLCAN plutôt qu'un framing binaire maison :

1. **Standard de fait** : `python-can` (`interface='slcan'`), SavvyCAN,
   `slcand`/`slcan` kernel (`CONFIG_CAN_SLCAN=m` déjà dans le kernel du Pi)
   parlent ce format. Un nœud SLCAN branché en USB sur le PC devient un
   `can0` SocketCAN : `slcand -o -s6 /dev/ttyACM0 can0`.
2. **Lisible** : on peut taper une trame à la main dans `screen`/`minicom`,
   et la voir passer en clair sur le simulateur.
3. **Resynchronisation triviale** : tout octet hors `[0-9A-Fa-f tTrROCSVN]`
   ou un `\r` remet la machine à états à zéro (résout 1.3-1 sans marqueur).
4. **Intégrité** : caractère non hex ou longueur ≠ 5 + 2×DLC → trame rejetée.
   Un CRC applicatif n'est pas prévu par SLCAN ; sur un UART court à 115200
   bauds le risque est faible. Option : suffixe `Z` de timestamp ou extension
   privée `~XX` (CRC-8) **désactivable** — voir D5.
5. **Palier intermédiaire gratuit sur le Pi** : `slcand` sur `/dev/ttyAMA0`
   fournit un `can0` **sans MCP2515**, tant que le hub ATmega parle SLCAN.
   L'app utilise alors `--can can0` dès la phase 2, identique à la cible.

Coût : ~2× la taille d'une trame (22 caractères pour 8 octets utiles, soit
220 bits UART). Budget à 115200 bauds ≈ 520 trames/s ; voir §3.10.

Contrat des nœuds en mode série : émettre `t…\r` spontanément dès le boot
(sans attendre `O`), accepter `O/C/S/V/N` et répondre `\r`, ignorer
silencieusement ce qu'ils ne comprennent pas. Ainsi `slcand`, `python-can` et
`DrzCan_Slcan` fonctionnent sans réglage.

### 3.8 Source de vérité unique : `protocol/vabus.dbc` + code généré

Le problème n°1 de v1 est la triple copie divergente. En v2 :

```
protocol/
├── vabus.dbc              ← LA référence : IDs, signaux, factor/offset, unités, émetteurs, périodes
├── vabus_phrases.csv      ← table phrase_id → texte (pour SAY_PHRASE)
├── generate.sh            ← cantools generate_c_source vabus.dbc → vabus.h / vabus.c
└── generated/
    ├── vabus.h            ← structs C « unpacked » + vabus_<msg>_pack()/unpack() + encode/decode par signal
    └── vabus.c
```

- `cantools` (Python) génère du **C99 pur, sans allocation, sans libc
  exotique**, compilable tel quel sur AVR, ESP32 et le Pi. Pack/unpack
  travaillent sur `uint8_t[8]` : **plus jamais de `memcpy` de struct** ni de
  dépendance à l'alignement (résout 1.3-3).
- Les firmwares PlatformIO pointent sur `protocol/generated` via
  `lib_extra_dirs` ou un lien symbolique — une seule copie dans le dépôt.
- Le DBC sert aussi aux outils : `candump -l` + `cantools decode vabus.dbc`
  donne un journal lisible ; `cantools plot` trace un signal ; SavvyCAN
  l'importe pour un tableau de bord graphique.
- Versionnement : attribut DBC `VaBusProtoVersion = 2` ; tout changement
  d'ID ou d'échelle incrémente le majeur (le mineur pour un message ajouté).
- Convention `VA_BUS_` pour les macros, `vabus_` pour les fonctions,
  messages en `MAJUSCULES_SOULIGNÉES` comme dans ce document.

### 3.9 Correspondance v1 → v2

| v1                                | v2                                                       | Changement sémantique                                  |
| --------------------------------- | -------------------------------------------------------- | ------------------------------------------------------ |
| `J7_DASHBOARD` (24 o, ≤ 1 msg)    | `DASH_MOTION` + `DASH_LAMPS` + `DASH_ODO`                | 3 cadences (20 Hz / chg / 1 Hz) au lieu d'un bloc ; résolutions étendues ; coolant signé |
| `J7_IMU` (6 ou 9 floats)          | `IMU_ACCEL` + `IMU_GYRO` (+ `IMU_MAG`, `IMU_ATTITUDE`)   | entiers à échelle, unités physiques (mg, °/s) — voir D6 |
| `J7_SAY_TEXT`                     | `TEXT_START/CONT` et/ou `SAY_PHRASE`                     | multi-trames ; phrases indexées pour les firmwares     |
| `VICTRON_SMART_SHUNT`             | `PWR_SHUNT_1` + `PWR_SHUNT_2`                            | `std::string` → codes VE.Direct ; texte côté app       |
| `VICTRON_ORION`                   | `PWR_ORION`                                              | idem                                                   |
| ping `P` (hub)                    | `HEARTBEAT`                                              | par nœud, avec version et statut                       |
| — (n'existait pas)                | `NODE_ERROR`, `VA_STATE`, `CMD`/`CMD_ACK`                | nouveau : diagnostic, retour vers les nœuds            |
| `ISerialProtocolReceiver`         | `IVaBusReceiver`                                         | arguments en unités physiques, plus de pointeur de struct |
| `SerialProtocol::ReadSerial()`    | `VaBus::Poll(IDrzCan&, IVaBusReceiver&)`                 | boucle `ReadFrame` jusqu'à épuisement à chaque `Update()` |

### 3.10 Budget de charge

| Message           | Trames/s | Bits/trame (≈, avec stuffing) | kbit/s |
| ----------------- | -------- | ----------------------------- | ------ |
| `DASH_MOTION`     | 20       | 130                           | 2,6    |
| `DASH_LAMPS`      | 2 (+chg) | 90                            | 0,2    |
| `DASH_ODO`        | 1        | 130                           | 0,1    |
| `IMU_ACCEL`       | 50       | 115                           | 5,8    |
| `IMU_GYRO`        | 50       | 115                           | 5,8    |
| `IMU_ATTITUDE`    | 20       | 115                           | 2,3    |
| `PWR_*`           | 3        | 130                           | 0,4    |
| `HEARTBEAT` × 4   | 4        | 130                           | 0,5    |
| **Total**         | **≈ 150**|                               | **≈ 18 kbit/s → 3,6 % à 500 kbit/s** |

Sur SLCAN à 115200 bauds : 150 trames/s × ~20 caractères × 10 bits ≈
30 kbit/s → **26 %** de la capacité. Confortable, mais l'IMU à 100 Hz ou un
second capteur rapide y pousserait à 50 %+. Recommandation : sur le lien série
Pi ↔ hub passer à **230400 ou 460800 bauds** (PL011 le supporte ; ajouter le
cas dans `DrzSerial_Linux::SetBaudRate`, qui ne connaît que 9600 et 115200),
ou laisser `VA` réduire les cadences par `CMD SET_PERIOD` quand elle est en
mode série.

---

## 4. Simulation et tests

### 4.1 Environnements

| Environnement                     | Transport app          | Générateur de trames                                   | Matériel |
| --------------------------------- | ---------------------- | ------------------------------------------------------ | -------- |
| PC, bus virtuel                   | `--can vcan0`          | `serial-gui --can vcan0`, `cansend`, `cangen`, `canplayer`, script `python-can` | aucun |
| PC, série virtuelle (compat actuelle) | `--serial /dev/pts/N` | `serial-gui --serial /dev/pts/M` (paire `socat`)   | aucun    |
| PC, série virtuelle → SocketCAN   | `--can slcan0`         | `slcand /dev/pts/M slcan0` + n'importe quel outil SocketCAN | aucun |
| PC ↔ nœud réel en USB             | `--serial /dev/ttyACM0`| l'ESP32 ou l'ATmega en mode SLCAN                      | 1 nœud   |
| PC ↔ vrai bus                     | `--can can0`           | adaptateur USB (`gs_usb` : CANable/candleLight, ~15 €) | bus + nœuds |
| Pi, palier intermédiaire          | `--can can0` via `slcand` sur `/dev/ttyAMA0` | hub ATmega en SLCAN              | UART existant |
| Pi, cible                         | `--can can0` (MCP2515) | nœuds réels                                            | complet  |

`vcan0` sur le PC : `sudo modprobe vcan && sudo ip link add dev vcan0 type vcan && sudo ip link set up vcan0`.

### 4.2 Journaux et rejeu

- `candump -l can0` enregistre un trajet réel au format `.log` (horodaté).
- `canplayer -I trajet.log` le rejoue sur `vcan0` : **la simulation devient
  un rejeu de données réelles**, sans écrire de scénario.
- Des journaux de référence versionnés dans `tools/can/logs/` (démarrage,
  roulage, alarme batterie…) servent de fixtures aux tests.

### 4.3 Matrice de tests (à exécuter à chaque phase)

| Test                                   | Vérifie                                                        | Comment                                                         |
| -------------------------------------- | -------------------------------------------------------------- | --------------------------------------------------------------- |
| T1 pack/unpack aller-retour            | générateur DBC, échelles, plages                               | test unitaire C sur `vabus.c` (host), toutes valeurs limites    |
| T2 SLCAN fragmenté                     | machine à états octet par octet                                | injecter une trame en 3 `write()` séparés + bruit avant/après   |
| T3 SLCAN ↔ SocketCAN équivalence       | les deux transports produisent les mêmes appels `IVaBusReceiver` | même `.log` rejoué via `canplayer` (vcan0) et via un convertisseur log → SLCAN sur pty |
| T4 présence                            | timeout heartbeat                                              | couper `cangen`, vérifier `OnNodePresence(false)` après 3 s     |
| T5 multi-trames                        | réassemblage, timeout, `seq` erroné                            | scripts `python-can` : texte 255 o, texte tronqué, entrelacé de deux nœuds |
| T6 charge                              | pas de perte à 2× la cadence nominale                          | `cangen -g 2 -I 200 -L 6` + IMU 100 Hz, comparer compteurs      |
| T7 rendu inchangé                      | les pages affichent la même image avec données série vs CAN    | `tools/widget-bench` (comparaison d'image existante) alimenté par le même log |
| T8 bring-up Pi                         | `can0` up au boot avant l'app, modules chargés                 | `ip -details link show can0`, `candump can0` sur le Pi           |
| T9 rétro-compat transitoire            | `--protocol j7v1` lit encore l'ancien `serial-gui`             | jusqu'à la phase 6 seulement                                    |

---

## 5. Phases de migration

Chaque phase est livrable seule et laisse le système fonctionnel. Les phases
2 et 3 peuvent avancer en parallèle ; 4 dépend de 1 ; 5 dépend de 2.

### Phase 0 — Planification (ce document)

- Livrables : ce plan, décisions D1–D10 tranchées, spec gelée.
- Critère de sortie : l'utilisateur valide le catalogue §3.4 et les décisions §8.

### Phase 1 — Spécification exécutable

- `protocol/vabus.dbc` écrit à la main depuis §3.4 ; `generate.sh` ;
  `vabus.h/.c` générés et **commités** (pas de dépendance Python au build).
- `protocol/README.md` : conventions, comment régénérer, comment ajouter un
  message (remplace la procédure §16 du prompt projet qui décrit v1).
- Test T1.
- Critère de sortie : `cantools decode` d'une trame écrite à la main donne les
  valeurs attendues ; le C généré compile en `-Wall -Wextra -pedantic` avec
  gcc host, et en `-mmcu=atmega2560` (PlatformIO) pour prouver la portabilité.

### Phase 2 — Transport et décodeur côté application

- drzengine : `IDrzCan`, `DrzCan`, `CanFrame`, `DrzCan_SocketCan`,
  `DrzCan_Slcan` (sur `IDrzSerial`), `DrzCan_Null` ; instanciation dans
  `DrzEngine_PGE` sur le modèle de `DrzSerial_*` ; `SetBaudRate` étendu
  (230400/460800/921600).
- vanassistant : `VaBus` (poll + dispatch), `IVaBusReceiver`, câblage des
  handlers vers `PageRoad` / `PagePark` / `PageAssistant::Say` (les `//TODO`
  de v1) ; CLI `--can` / `--serial` / `--protocol j7v1`.
- L'ancien `SerialProtocol.h` reste compilé derrière `--protocol j7v1`.
- Tests T2, T3, T4, T5, T7, T9.
- Critère de sortie : `./vanassistant.linux_x11 --can vcan0` + `canplayer`
  d'un log de fixture anime `PageRoad` ; même résultat avec `--serial` + pty.
- Remarque cross-plateforme : `DrzCan_SocketCan` est `#ifdef __linux__` ;
  WIN reçoit `DrzCan_Slcan` seulement quand `DrzSerial_Win` existera.

### Phase 3 — Outils

- `tools/serial-gui` : ajoute `--can <iface>` et le binding SLCAN sur
  `--serial` ; émet `HEARTBEAT` (node `SIM`) ; sélecteur « émettre en tant que
  DASH / IMU / PWR » ; onglet trafic brut (candump intégré). Le nom reste
  `serial-gui` jusqu'à la phase 6 (renommage `bus-gui` proposé, voir D9).
- `tools/can/` : `vcan-up.sh`, `slcan-attach.sh <tty>`, fixtures `.log`,
  `log2slcan.py` (pour T3), scripts `python-can` de scénarios (démarrage,
  alarme, nœud absent).
- Skill Claude `vanassistant-can-sim` (lancer vcan0 + rejeu + app) sur le
  modèle des skills existantes.
- Critère de sortie : un développeur sans matériel reproduit T1–T7 avec une
  seule commande.

### Phase 4 — Firmwares

- **ESP32-S3 IMU** : TWAI natif (transceiver 3,3 V), émission `IMU_ACCEL`,
  `IMU_GYRO`, `IMU_ATTITUDE`, `HEARTBEAT` ; SLCAN sur USB-CDC en parallèle
  (sélection par bouton ou par compile flag) ; LCD affiche présence du bus,
  compteurs, état de `VA` (`VA_STATE`). Réception `CMD IMU_LEVEL_ZERO`
  (fusionne `esp32-s3-va-imu-calibration` dans le sender via commande ?
  — voir D8).
- **ATmega2560 « DASH »** : MCP2515 SPI ; émission `DASH_*`, `HEARTBEAT`,
  `SAY_PHRASE` ; SLCAN sur `Serial` (USB) pour le banc et pour le palier
  intermédiaire Pi (`Serial1` → `/dev/ttyAMA0`). Le rôle « hub » disparaît :
  plus de réémission série→série. Les bugs 1.3-4 disparaissent avec le code.
- Les deux utilisent `protocol/generated/vabus.c` sans modification.
- Critère de sortie : chaque nœud seul sur le bus + adaptateur USB PC :
  `candump | cantools decode` montre des valeurs cohérentes 10 min sans
  erreur (`ip -s link` : 0 erreurs bus-off).

### Phase 5 — Plateforme Pi (Buildroot)

- Matériel : décision D1 (MCP2515 8/16 MHz vs MCP2518FD). Câblage SPI0
  (CE0, INT sur GPIO25 typiquement).
- `config.txt` : `dtparam=spi=on`, `dtoverlay=mcp2515-can0,oscillator=<Hz>,interrupt=25`
  (ou `mcp251xfd,spi0-0,interrupt=25`). **Point d'attention** : `enable_uart=1`
  et `disable-bt` restent (le lien série reste utile en debug).
- Buildroot : `BR2_PACKAGE_IPROUTE2=y` (ou `libsocketcan` + mini-outil), option
  `BR2_PACKAGE_CAN_UTILS=y` (debug sur cible, +200 Ko) ; modules `can`,
  `can_raw`, `can_dev`, `mcp251x`/`mcp251xfd`, `spi_bcm2835` présents dans
  le rootfs (vérifier `post-build.sh`/`modules_install`) ; script init
  `S01_can` : `modprobe` + `ip link set can0 up type can bitrate 500000
  restart-ms 100` **avant** `S01a_vanassistant` ; l'app est lancée avec
  `--can can0` au lieu de `--serial /dev/ttyAMA0`.
- Palier intermédiaire possible avant le matériel : `slcand -o -s6
  /dev/ttyAMA0 can0` dans `S01_can` (nécessite `can-utils`), l'app reste en
  `--can can0`.
- Impact temps de boot à mesurer (objectif : < 200 ms ajoutés).
- Tests T8, puis T4/T6 sur cible.
- Critère de sortie : image SD flashée, van au contact → `PageRoad` vivante
  en < 5 s, `candump` sur le Pi propre pendant un trajet, log enregistré
  comme fixture.

### Phase 6 — Bascule et nettoyage

- Suppression de `--protocol j7v1`, de `SerialProtocol.h` (app) et des copies
  dans `embedded/` ; `serial-gui` ne parle plus que v2 (renommage éventuel).
- Mise à jour de `.github/prompts/vanassistant.prompt.md` §2, §6, §14, §15,
  §16 (procédure « ajouter un message » → éditer le DBC + régénérer).
- `CHANGELOG.md` : entrée de bascule ; tag `vabus-v2.0`.
- Critère de sortie : `vanassistant-build-all` vert sur toutes les cibles ;
  aucune référence à `J7PacketHeader` dans les deux dépôts.

### Dépendances et ordre

```
P0 ─► P1 ─┬─► P2 ─► P5 ─┐
          ├─► P3 ───────┼─► P6
          └─► P4 ───────┘
```

---

## 6. Risques

| # | Risque                                                                 | Impact | Parade                                                                                  |
| - | ---------------------------------------------------------------------- | ------ | --------------------------------------------------------------------------------------- |
| R1 | Module MCP2515 « 5 V » : transceiver TJA1050 alimenté en 5 V renvoie 5 V sur MISO → GPIO Pi non tolérant | matériel HS | Choisir un module avec transceiver 3,3 V (SN65HVD230) ou MCP2518FD 3,3 V ; ou modifier le module (piste VCC du TJA1050 séparée). |
| R2 | `spi_bcm2835`/`mcp251x` en modules : chargement tardif, `can0` absent quand l'app démarre | app sans données | `S01_can` bloquant avec attente `can0` (≤ 2 s) ; ou passer les modules en `=y` dans le kernel custom (déjà recompilé pour le logo). |
| R3 | Pi Zero W : un seul cœur ARM11 ; SocketCAN + IRQ SPI à 150 trames/s   | CPU     | mesurer avec `top` ; filtres kernel (`setsockopt CAN_RAW_FILTER`) pour ne réveiller l'app que sur les IDs utiles ; `IMU` à 25 Hz si besoin. |
| R4 | Dérive des trois copies de protocole recommence si le générateur n'est pas dans le flux | régression | CI locale : `generate.sh --check` compare le généré au commité (skill `build-all` l'appelle). |
| R5 | SLCAN sans CRC applicatif sur UART long (Pi ↔ ATmega dans le van)      | données fausses | Palier intermédiaire seulement ; la cible est le CAN (CRC-15 matériel). Option D5. |
| R6 | ATmega2560 : bibliothèque MCP2515 + code généré + acquisition ADC → RAM | flash/RAM | `vabus.c` n'alloue pas ; supprimer les tampons 1 Ko × 4 du hub. Estimer en phase 4. |
| R7 | Bus-off d'un nœud mal terminé → tout le bus silencieux                  | perte totale | `restart-ms 100` côté Pi ; heartbeats → l'app affiche « bus absent » ; checklist câblage (terminaisons, masse). |
| R8 | Périodes 50 Hz IMU + rendu 320×240 sur le Pi : `Poll()` doit vider le socket à chaque frame | latence/pile | `Poll()` lit en boucle non bloquante jusqu'à `EAGAIN` ; garder la dernière valeur par ID (pas de file). |
| R9 | Windows n'a ni SocketCAN ni `DrzSerial_Win`                            | cible WIN sans données | Déjà le cas en v1 ; documenter. `DrzCan_Slcan` sera prêt le jour où `DrzSerial_Win` existe. |

---

## 7. Impacts sur la documentation et l'outillage existants

| Élément                                   | Impact                                                              | Phase |
| ----------------------------------------- | ------------------------------------------------------------------- | ----- |
| `.github/prompts/vanassistant.prompt.md`  | §2 schéma (IDrzCan), §6 protocole, §14 firmwares, §15 outils, §16 procédure | 6 |
| `README.md` (build & run)                 | options `--can`, `vcan0` en local, `make deploy` avec `--can can0`  | 2, 5  |
| Skill `vanassistant-buildroot`            | nouvelles étapes config.txt / packages / init                       | 5     |
| Skill `vanassistant-build-all`            | ajoute `generate.sh --check`                                        | 1     |
| Nouvelle skill `vanassistant-can-sim`     | vcan0 + rejeu + app en une commande                                 | 3     |
| `CHANGELOG.md`                            | une entrée par phase                                                | toutes|
| `drzengine/CLAUDE.md`                     | tableau des façades : ligne `DrzCan`                                | 2     |

---

## 8. Décisions à trancher

| ID  | Question                                                        | Options                                                                                   | Recommandation                                       | État        |
| --- | --------------------------------------------------------------- | ----------------------------------------------------------------------------------------- | ---------------------------------------------------- | ----------- |
| D1  | Contrôleur CAN côté Pi                                          | (a) MCP2515 + module 3,3 V · (b) MCP2518FD (`mcp251xfd`) · (c) adaptateur USB `gs_usb`   | (b) si achat neuf : 3,3 V natif, FIFO plus grand, driver plus robuste ; (a) si module déjà en stock ; (c) écarté : l'unique port USB OTG du Zero W | ⏳ |
| D2  | Débit du bus                                                    | 250 / 500 / 1000 kbit/s                                                                   | 500 kbit/s                                           | ⏳ |
| D3  | Longueur des IDs                                                | 11 bits / 29 bits                                                                          | 11 bits                                              | ⏳ |
| D4  | Binding série                                                   | (a) SLCAN ASCII · (b) framing binaire maison (COBS + CRC-16)                              | (a) pour l'écosystème (`slcand`, python-can) ; (b) seulement si la bande passante série devient limitante | ⏳ |
| D5  | CRC applicatif optionnel sur SLCAN                              | aucun / extension privée `~XX` (CRC-8) désactivable                                       | aucun en v2.0 ; réévaluer si le palier intermédiaire Pi ↔ ATmega dure | ⏳ |
| D6  | Unités IMU sur le fil                                           | (a) physiques (mg, °/s) — calibration/normalisation côté app · (b) normalisées [−1, 1] comme v1 (i16 × 1/32767) | (a) : réutilisable par d'autres consommateurs, et `IMU_ATTITUDE` couvre le besoin « prêt à afficher » | ⏳ |
| D7  | Texte TTS                                                       | (a) `TEXT_*` seul · (b) `SAY_PHRASE` seul · (c) les deux                                  | (c) : phrases pour les firmwares, texte libre pour la simulation | ⏳ |
| D8  | Fusion `imu-calibration` dans `imu-sender` via `CMD IMU_CALIBRATE` | garder deux firmwares / fusionner                                                       | fusionner (une seule flash, calibration déclenchée depuis l'app ou un bouton) — phase 4, optionnel | ⏳ |
| D9  | Nom de l'outil de simulation                                    | garder `serial-gui` / renommer `bus-gui` (ou `vabus-gui`)                                 | renommer en phase 6 seulement                        | ⏳ |
| D10 | Durée de vie de `--protocol j7v1`                               | jusqu'à la phase 6 / supprimer dès la phase 3                                             | jusqu'à la phase 6 (filet pendant la migration des firmwares) | ⏳ |
| D11 | Cadences IMU                                                    | 50 Hz / 100 Hz accel+gyro                                                                  | 50 Hz (l'écran est à ~30 fps ; 100 Hz double la charge SLCAN pour rien) | ⏳ |
| D12 | Le Pi émet-il sur le bus (`VA_STATE`, `CMD`) en v2.0 ?          | oui / plus tard                                                                            | oui, `HEARTBEAT` + `CMD TRIP_RESET` minimum (prouve la bidirectionnalité tôt) | ⏳ |

---

## 9. Journal des décisions et de progression

| Date       | Entrée                                                                                                         |
| ---------- | -------------------------------------------------------------------------------------------------------------- |
| 2026-09-11 | Création du plan. Inventaire v1 (3 copies divergentes, absence de framing, Victron non sérialisable, bugs du hub ATmega). Vérification que le kernel Pi a déjà CAN/MCP251x/SLCAN/VCAN en modules. Proposition d'architecture « trame CAN comme unité commune, SLCAN comme binding série », catalogue v2 (§3.4), phases P0–P6, décisions D1–D12 ouvertes. Tailles de structs v1 confirmées par compilation x86 (8/257/24/24/36). |

---

## Annexe A — Glossaire

- **SocketCAN** : pile CAN du kernel Linux ; une interface `canX` se manipule
  comme une carte réseau (`ip link`, sockets `PF_CAN`).
- **vcan** : interface CAN virtuelle, sans matériel.
- **SLCAN / LAWICEL** : encodage ASCII de trames CAN sur un port série ;
  `slcand`/`slcan` le convertit en interface SocketCAN.
- **DBC** : format texte (Vector) décrivant messages et signaux d'un bus CAN ;
  lu par `cantools`, SavvyCAN, CANalyzer…
- **cantools** : outil Python : décodage, tracé, génération de C depuis un DBC.
- **TWAI** : nom du contrôleur CAN 2.0 intégré aux ESP32 (« Two-Wire Automotive Interface »).
- **MCP2515 / MCP2518FD** : contrôleurs CAN externes sur SPI (Microchip) ;
  le premier est CAN 2.0 (5 V ou 3,3 V), le second CAN-FD 3,3 V.
- **Bus-off** : état d'un nœud qui a accumulé trop d'erreurs et se retire du bus.
- **VE.Direct** : protocole série des équipements Victron (texte 1 Hz + hex).

## Annexe B — Références

- SocketCAN : `Documentation/networking/can.rst` du kernel.
- SLCAN : protocole LAWICEL CANUSB (commandes `O C S t T r R V N Z`) ;
  implémentation kernel `drivers/net/can/slcan/`.
- `cantools` : <https://cantools.readthedocs.io/> (`generate_c_source`).
- `can-utils` : <https://github.com/linux-can/can-utils> (`candump`, `cansend`,
  `cangen`, `canplayer`, `slcand`).
- Overlay Pi : `dtoverlay=mcp2515-can0` et `mcp251xfd` dans
  `arch/arm/boot/dts/overlays/README` des sources kernel (`~/sdk/rpi-kernel`).
- ESP-IDF TWAI : composant `driver/twai.h`.
- VE.Direct : « VE.Direct Protocol » (Victron), codes `CS`, `ERR`, `AR`, `OR`.
