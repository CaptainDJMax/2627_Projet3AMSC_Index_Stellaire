# Architecture logicielle du firmware STM32H723ZGT6 — Index Stellaire

**Date :** 2026-12-27  
**Cible matérielle :** `STM32H723ZGT6` (`200 MHz`, `VOS2`, `1 Mo Flash`, `564 Ko SRAM`), `PCB_Mere_V1` + `PCB_Pere_V1` + `PCB_Fils`  
**Projet CubeMX :** [ProjetMSC.ioc](file:///home/alexei/Documents/ENSEA/Semestre_9/Projet_MSC/2627_Projet3AMSC_Index_Stellaire/Software/ProjetMSC/ProjetMSC.ioc)

Ce document fige l'architecture logicielle retenue à l'issue de la revue de conception (`Q1`–`Q21`). Les décisions structurantes et leurs compromis sont résumés dans les ADRs de [docs/adr/](file:///home/alexei/Documents/ENSEA/Semestre_9/Projet_MSC/2627_Projet3AMSC_Index_Stellaire/docs/adr/).

---

## 1. Périmètre V1 vs points d'extension V2

| Domaine | Inclus en V1 (socle pointage fonctionnel) | Points d'extension V2 (modules découplés) |
| :--- | :--- | :--- |
| **Actionneurs** | 2× TMC2209 (`TIM8_CH1`/`USART1` AZ, `TIM1_CH1`/`USART3` EL), `DIAG`/`INDEX`/`ENN`/`STDBY` | — |
| **Capteurs** | 2× BNO055 (`I2C1` base, `I2C2` bras sur `PCB_Fils`), `MCP23008` (`I2C2`), GNSS `LG290P` (`UART5`) | Encodeurs absolus (interface capteur d'angle abstraite), LIDAR (`UART8`), détection embout (`ID_EXT` ADC1) |
| **Communication** | ESP32-C3 (`UART7`, NDJSON), console debug/CLI (`UART9`) | LoRa SX1276 (`SPI1`, ex. corrections RTK `PCB_Cousin`) |
| **IHM & Stockage** | `LED1_ETAT` (`PD12`), Flash interne dernier secteur (`0x080E0000`) | Écran (`SPI5`), tactile (`SPI6`), joystick (`ADC1`/`PC2_C`), carte SD (`SDMMC1`) |
| **Temps & Sûreté** | `RTC` interne sur LSE 32,768 kHz, `IWDG1`, `TIM6` timebase HAL, `TIM7` tick motion 1 kHz | — |

---

## 2. Arborescence logicielle et isolation CubeMX

`Core/` reste strictement réservé au code généré par STM32CubeIDE / CubeMX (seuls hooks `App_Init()` et `App_Start()` dans `main.c`). Toute la logique métier est isolée dans `App/` et les modules C purs sont testables sur Linux (`gcc`).

```text
Software/ProjetMSC/
├── Core/                      # Généré par CubeMX (ne pas mettre de logique métier ici)
├── App/
│   ├── app_main.h / .c        # App_Init(), App_Start(), création statique des tâches/queues
│   ├── bsp/                   # Adaptation HAL : DMA RAM_D2, I2C recovery, RTC, Flash KV+CRC32, IWDG
│   ├── drivers/               # TMC2209 (UART 1-fil + CRC8), BNO055 (quaternions), MCP23008, GNSS NMEA
│   ├── motion/                # C pur : planner trapézoïdal, microstep u256, cinématique 360°/360°, PID
│   ├── astro/                 # C pur : RA/Dec <-> Az/Alt, quaternions repère base, Chebyshev, SGP4 (double)
│   ├── proto/                 # C pur : parseur/sérialiseur NDJSON (jsmn zéro-heap + checksum *XX)
│   └── tasks/                 # Les 6 tâches FreeRTOS + FSM Supervisor
└── tests/                     # Tests unitaires natifs Linux (gcc) : astro/, proto/, motion/
```

**Règle de testabilité :** aucun header STM32/HAL/FreeRTOS ne doit être inclus dans `App/astro/`, `App/proto/`, `App/motion/planner.*` ni `App/motion/pid.*`.

---

## 3. Architecture FreeRTOS, mémoire et interruptions

### 3.1 Configuration globale
- **API :** FreeRTOS native (les tâches/queues/notifications utilisent directement `xTaskCreateStatic`, `xQueueCreateStatic`, `xTaskNotifyFromISR`, sans passer par la surcouche CMSIS-RTOS v2 au niveau applicatif).
- **Timebase HAL :** `TIM6` (priorité `15`), `SysTick` réservé à FreeRTOS.
- **Allocation mémoire :** 100 % statique en runtime (`configSUPPORT_STATIC_ALLOCATION = 1`, zéro `malloc` après init).
- **Cohérence DMA / Cache STM32H7 :** tous les buffers DMA (`UART5_RX`, `UART7_RX`, `UART7_TX`, `UART9_TX`) sont placés dans une section linker dédiée `.dma_buf` en **`RAM_D2` (`0x30000000`, `32 Ko`)**, configurée *Non-Cacheable* via **MPU Region 1** dès le jour 1 (la `DTCMRAM` n'étant pas accessible au DMA1/DMA2).

### 3.2 Les 6 tâches (1 propriétaire exclusif par bus matériel)

| Tâche | Prio | Périphériques possédés | Rôle principal | IPC principal |
| :--- | :---: | :--- | :--- | :--- |
| `MotionTask` | **5** | `TIM1`, `TIM8`, `TIM7`, `USART1`, `USART3`, GPIOs TMC | Profils 1 kHz, microstepping adaptatif `pos_u256`, modes `STEP`/`BNO_PID`, sécurité `DIAG`, diag `DRV_STATUS` | Notif depuis `TIM7`/EXTI ; queue commandes depuis `Supervisor` ; publie `MotionSnapshot` |
| `ImuTask` | **4** | `I2C1`, `I2C2` | Lecture quaternions `IMU-M` & `IMU-F` (~50 Hz, IT + recovery bus bloqué), pilotage `MCP23008` | Publie `ImuSnapshot` (`seqlock`) ; reçoit `tip_power` via queue |
| `ComEsp32Task` | **3** | `UART7` (`DMA1_S1`/`S2`) | RX NDJSON DMA circulaire + `IDLE`, parsing `jsmn`, `ack`, TX `telemetry` (1 Hz) & `event` | Notif depuis `UART7`/`DMA` ; queue vers `Supervisor` ; queue TX events |
| `GnssTask` | **3** | `UART5` (`DMA1_S0`) | RX NMEA DMA circulaire + `IDLE`, parsing PVT, resynchro `RTC` | Notif depuis `UART5`/`DMA` ; publie `GnssSnapshot` (`seqlock`) |
| `SupervisorTask` | **2** | `RTC`, Flash config (`0x080E0000`) | FSM (`BOOT`, `CALIBRATING`, `IDLE/PARK`, `SLEWING`, `TRACKING`, `FAULT`), calcul astro, autonomie 48 h | Consomme queues/snapshots ; émet commandes vers `MotionTask` et `ComEsp32Task` |
| `DiagLogTask` | **1** | `UART9` (`DMA1_S3` + RX CLI), `LED1`, `IWDG1` | Heartbeat bitmask → `IWDG1`, logs non-bloquants, console CLI de banc | Queue logs ; bitmask atomic des tâches critiques |

**Concurrence sans mutex temps réel :** les snapshots capteurs (`ImuSnapshot`, `GnssSnapshot`, `MotionSnapshot`) sont échangés par structures statiques protégées par `seqlock` ou section critique très courte.

### 3.3 Carte NVIC (groupe 4, `LIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5`)

| IRQ | Préemption | Usage |
| :--- | :---: | :--- |
| `TIM1_UP_IRQn`, `TIM8_UP_TIM13_IRQn` | `5` | Comptage exact des impulsions `STEP` (`pos_u256`) |
| `TIM7_IRQn` | `5` | Tick motion 1 kHz + scrutation `DIAG` (`PG2`, `PE15`) |
| `UART7_IRQn`, `DMA1_Stream1_IRQn` | `6` | RX ESP32-C3 (prioritaire sur GNSS/logs) |
| `I2C1_EV/ER_IRQn`, `I2C2_EV/ER_IRQn` | `6` | Transactions I2C non-bloquantes `IMU-M` / `IMU-F` / `MCP23008` |
| `UART5_IRQn`, `DMA1_Stream0_IRQn` | `7` | RX GNSS circulaire |
| `DMA1_Stream2_IRQn` | `7` | TX ESP32-C3 |
| `UART9_IRQn`, `DMA1_Stream3_IRQn` | `8` | Console debug / CLI |
| `TIM6_DAC_IRQn` | `15` | Timebase HAL |
| `PendSV_IRQn`, `SysTick_IRQn` | `15` | Kernel FreeRTOS |

### 3.4 Sûreté matérielle & `IWDG1`
- **`IWDG1`** (`Prescaler = 32`, `Reload = 2499`, timeout ~**2,5 s** sur LSI 32 kHz) : rafraîchi par `DiagLogTask` **uniquement** si tous les bits de vie (heartbeat bitmask) des tâches critiques ont été levés depuis la période précédente.
- **`HardFault_Handler` / `Error_Handler` :** forcer immédiatement `ENN = HIGH` sur les deux TMC2209 (`PG7` et `PE10`) et couper `TIM1`/`TIM8` avant toute boucle d'arrêt.

---

## 4. Pilotage moteurs TMC2209 (double slip ring)

- **Génération `STEP/DIR` :** `TIM8_CH1` (`PC6`, AZ) et `TIM1_CH1` (`PE9`, EL) avec **`AutoReloadPreload = ENABLE` (`ARPE = 1`)** et largeur d'impulsion fixe `~5 µs`. Lors d'une accélération, `BSP_Stepper_ApplyCmd()` vérifie `motion_timer_should_retrigger()` (garde `UIF == 0` et `CNT > CCR`) et force un `EGR.UG` (`URS = 0`) dès que le temps écoulé dépasse la nouvelle période, évitant tout blocage sur une première période longue sans perdre d'impulsion.
- **Boucle de profil :** `TIM7` à **1 kHz** (`Prescaler = 99`, `Period = 999` sur horloge APB1 timer `100 MHz`).
- **Cinématique 360° / 360° :** les deux axes sont équipés de slip rings. `motion_sky_to_base_azalt()` préserve l'hémisphère d'élévation retourné (`90°..270°`, et l'identité exacte `0°..360°` quand la base n'est pas inclinée) afin que toute position `(0..360°, 0..360°)` soit directement atteignable via `goto`. Ils prennent systématiquement le **chemin le plus court modulo 360°** (avec une option de plage préférée en élévation configurable dans `mech_config.h`, désactivée par défaut). La commande relative `move <d_az> <d_el>` permet de commander exactement un ou plusieurs tours complets (ex. `move 360 0`).
- **Modes chopper TMC2209 :** `AUTO` (StealthChop → SpreadCycle via `TPWMTHRS` + microstepping adaptatif `1/64 ↔ 1/8`), `SILENT` (StealthChop forcé `en_spreadcycle = 0`, `TPWMTHRS = 0`, verrouillé en `1/64`), et `SPREAD` (SpreadCycle forcé). Le changement de `MRES` n'est confirmé que si l'écriture UART réussit (annulation propre via `motion_axis_cancel_gear_shift()` sinon).
- **Position interne universelle (`pos_u256`) :** `int64_t` exprimée en **1/256 de pas**. Chaque impulsion `STEP` met à jour `pos_u256` de `±(256 / diviseur_actif)` (ex. `±32` en `1/8`, `±4` en `1/64`, `±1` en `1/256`).
- **Microstepping adaptatif sans perte de pas :**
  - Paliers discrets (ex. **LENT** `1/64` ou `1/256` en StealthChop pour le suivi fin ; **RAPIDE** `1/8` ou `1/16` pour le slew / poursuite rapide).
  - Interpolation interne `intpol = 1` (256 micro-pas) et seuil matériel **`TPWMTHRS`** (bascule automatique StealthChop ↔ SpreadCycle à haute vitesse).
  - Changement de `MRES` par UART (`USART1`/`USART3`) autorisé **uniquement** sous un seuil de vitesse bas avec hystérésis et alignement sur un multiple du pas grossier dans `pos_u256`.
  - **`MotionTask` est le seul propriétaire de `USART1`/`USART3`** (aucun mutex UART nécessaire ; les diagnostics `DRV_STATUS`/`GSTAT` et le code d'erreur `tmc2209_status_t` sont publiés via snapshot).
  - **Robustesse bus 1-fil `PDN_UART` & démarrage différé (`+20V`) :** `SLAVECONF.SENDDELAY = 2` (24 bit-times ~208 µs de retournement dans `tmc2209_init`), masquage temporaire de `USART_CR1_RE` pendant TX + attente `REACK` + flush `RXFRQ` + pause inter-trame `200 µs` dans `bsp_tmc_uart.c`, et réessai automatique d'initialisation toutes les `2000 ms` (`MOTION_TMC_RETRY_MS`) si le rail `+20V` apparaît après le boot STM32.
- **Gestion d'énergie :** `IRUN` (mouvement) et `IHOLD` réduit + `IHOLDDELAY` (repos/parking).
- **Sécurité `DIAG` (`PG2` AZ, `PE15` EL) :**
  > **Contrainte matérielle `EXTI2` :** sur STM32H723, `PE2` (`IMU-M_EXTI2`) et `PG2` (`TMC2209_AZ_DIAG_GPIO_Input`) partagent la ligne `EXTI2` (`SYSCFG->EXTICR1`). `PE2` reste sur `EXTI2` (fidèle au PCB). `PG2` et `PE15` sont configurés en `GPIO_Input` + `GPIO_PULLDOWN` et scrutés **de façon symétrique à 1 kHz dans l'ISR `TIM7`** (latence ≤ 1 ms, sachant que le TMC2209 protège déjà son pont en matériel en quelques microsecondes). Sur détection `HIGH`, coupure immédiate des PWM + `ENN = HIGH`, passage en `FAULT`, puis lecture `DRV_STATUS`/`GSTAT`.

### 4.1 Moteurs réels et réglages par axe (`PCB_Pere_V1`, `VM = 20 V`, `R_sense = 120 mΩ`, TCXO `10 MHz`)

| Paramètre | Azimut (`AZ`) — `17HM15-0904S` (NEMA 17) | Élévation (`EL`) — `16HM17-0304S` (NEMA 16) |
| :--- | :--- | :--- |
| **Angle de pas / résolution moteur** | `0,9°` (`400` pas entiers/tr) | `0,9°` (`400` pas entiers/tr) |
| **Caractéristiques électriques** | `0,9 A/ph`, `5,3 Ω`, `13,0 mH`, `36 N·cm` | `0,3 A/ph`, `40 Ω`, `110 mH`, `V_rated = 12 V`, `25 N·cm` |
| **Transmission GT2 2 mm (nominale)** | `20 / 60` dents (`3,0:1`, ajustable à chaud via CLI `gear`) | `20 / 60` dents (`3,0:1`, ajustable à chaud via CLI `gear`) |
| **Résolution axe (`pos_u256`)** | `1 200 pas/tr` = `307 200 u256/tr` (`853,333 u256/°`) | `1 200 pas/tr` = `307 200 u256/tr` (`853,333 u256/°`) |
| **Résolution angulaire `1/64` (`FINE`) / `1/8` (`FAST`)** | `0,0046875°` (`0,28125 arcmin` / `16,875 arcsec`) / `0,0375°` | `0,0046875°` (`0,28125 arcmin` / `16,875 arcsec`) / `0,0375°` |
| **Courant `IRUN` (consigne / registre)** | `630 mA` RMS (`vsense=1`, `CS=21`, effectif `625 mA` RMS / `884 mA` crête) | `210 mA` RMS (`vsense=1`, `CS=6`, effectif `199 mA` RMS / `281 mA` crête) |
| **Courant `IHOLD` (consigne / registre)** | `220 mA` RMS (`vsense=1`, `CS=7`, effectif `227 mA` RMS) | `110 mA` RMS (`vsense=1`, `CS=3`, effectif `114 mA` RMS, maintien gravité) |
| **Vitesse / accélération max** | `45,0 °/s` (`150 pas/s`) / `90,0 °/s²` | `20,0 °/s` (`66,7 pas/s`) / `40,0 °/s²` |
| **Seuil `TPWMTHRS` (StealthChop → SpreadCycle)** | `100,0 pas/s` (`30 °/s`, registre `391`) | `20,0 pas/s` (`6 °/s`, registre `1953`) |
| **Seuil de bascule microstep `slew_err_thresh_u256`** | `12 800 u256` (`15,0°`) | `12 800 u256` (`15,0°`) |

> **Note d'ingénierie matérielle — `16HM17-0304S` (axe Élévation) :**
> 1. Sa très forte inductance (`110 mH`) associée à `R = 40 Ω` (`V_rated = 12 V` sur bus `20 V`) limite fortement la dynamique de courant (`di/dt = V/L`) et compromet le modèle en tension de StealthChop à vitesse moyenne. La vitesse maximale est donc plafonnée à `20 °/s` et la bascule vers SpreadCycle (`TPWMTHRS`) est anticipée à `20 pas/s` (`6 °/s`) pour éviter les décrochages.
> 2. Avec `R_sense = 120 mΩ` sur `PCB_Pere_V1`, `210 mA` RMS correspond à `CS = 6` (en dessous de la plage optimale Trinamic `CS ≥ 16`, pas de quantification `~28,4 mA/step`). Sur une révision ou retouche matérielle de `PCB_Pere`, remplacer les résistances de shunt élévation `R20`/`R21` par `330–390 mΩ` améliorerait la finesse et la précision de régulation de courant.

---

## 5. Capteurs, modes de contrôle, temps et persistance

### 5.1 BNO055 en quaternions & modes injectables
- Lecture à ~50 Hz en **quaternions** (pas d'angles d'Euler → aucun gimbal lock au zénith).
- **Calibration / pose :** `IMU-M` mesure la pose 3D de la base (repère Terre ↔ Base) ; `IMU-F` initialise la pose du bras. Sauvegarde/rechargement des 22 octets d'offsets BNO055 en Flash.
- **Deux modes de contrôle sélectionnables :**
  1. **`MODE_STEP_TRACKING` (nominal)** : suivi fin par comptage exact `pos_u256` ; `IMU-F` agit en garde-fou anti-choc (écart > seuil ex. 5° → alerte/recalage).
  2. **`MODE_BNO_PID` (bonus compensation dynamique base)** :
     - Si `imu_f_enabled = true` : boucle PID fermée (~25–50 Hz) sur l'erreur angulaire entre la direction cible et `IMU-F`, avec **zone morte (0,5–1°)** et saturation de vitesse.
     - Si `imu_f_enabled = false` : compensation en **feedforward temps réel sur `IMU-M` seul** (recalcul continu de la consigne `(AZ, EL)` dans le repère de la base mobile).

### 5.2 Mode banc de test (`SensorConfig`) & `MCP23008`
- Flags `imu_m_enabled`, `imu_f_enabled`, `gnss_enabled` persistés en Flash et modifiables à chaud (`UART9` CLI / `UART7`).
- Quand `imu_f_enabled = false` (bras non assemblé), aucune alarme `IMU_F_MISSING` n'est levée et la pose initiale du bras utilise le zéro logiciel (ou un offset manuel).
- **`MCP23008` (`I2C2`, `0x20`) :** coupe par défaut au boot les rails embout `+3V3 ENN` / `+5V ENN` (qui démarrent ON matériellement via `R11`/`R12` sur `PCB_Fils`). Si `PCB_Fils` est absent, le système fonctionne en mode dégradé sans bloquer.

### 5.3 Base de temps (`VBAT = +3,3V`) & persistance Flash
- **Horloge maître :** `RTC` interne sur **LSE `32,768 kHz`** (`PC14`/`PC15`).
- **Cold boot :** sans pile ni supercondensateur sur `VBAT`, `time_valid = false` au démarrage. La FSM autorise `IDLE`, `CALIBRATING`, `PARK` et les pointages `AZALT` (ainsi que le mode PID local), mais **refuse toute cible astronomique (`radec`/`poly`/`tle`) avec `ERR_NO_TIME_SYNC`**.
- **Hiérarchie de synchronisation :** (1) GNSS `UART5` si fix valide → (2) `time_sync` envoyé par l'ESP32 (`UART7`) → (3) dernière position `(lat, lon, alt)` persistée.
- **Persistance Flash :** dernier secteur interne **`128 Ko` (`0x080E0000`)**, structure versionnée + **CRC32**, écriture uniquement sur modification explicite (dernière pos GNSS, offsets BNO055, `SensorConfig`, config mécanique/PID).

---

## 6. Frontière de calcul astronomique (autonomie 48 h)

Calculs en `double` (FPU double précision native du Cortex-M7) dans `App/astro/` :

| Type de cible | Données envoyées | Calcul embarqué STM32 | Usage |
| :--- | :--- | :--- | :--- |
| `azalt` | `(az, el)` en degrés | Conversion directe repère Terre → Base | Cible perso, parking, calibration, banc |
| `radec` | `(ra, dec)` + époque | Conversion temps réel `RA/Dec → Az/Alt` | Étoiles |
| `poly` | Coefficients **Chebyshev** sur 48–72 h | Évaluation `(ra(t), dec(t))` puis `Az/Alt` | Soleil, Lune, planètes (sub-arcminute, 0 table JPL) |
| `tle` | Lignes TLE 1 & 2 | Propagateur **SGP4** en C (`double`) puis `Az/Alt` | ISS et satellites dès la V1 |

---

## 7. Protocole `UART7` (STM32 ↔ ESP32-C3) — NDJSON

- **Transport :** `115200 bps` 8N1 sans RTS/CTS ; RX par **DMA circulaire (`1024 o` en `.dma_buf` `RAM_D2`) + interruption `IDLE`** ; ligne max `512` octets ; TX par DMA normal.
- **Parsing / Sérialisation :** **`jsmn`** (single-header, zéro `malloc`) et `snprintf` dans un buffer statique.
- **Intégrité :** chaque ligne est terminée par un checksum léger type NMEA : `{...}*XX\n` (XOR hexadécimal sur 2 chiffres de tous les octets entre `{` et `*` exclu — la trame invalide est rejetée silencieusement avec incrément d'un compteur d'erreurs).

### Exemples de messages V1

**`ESP32 → STM32`**
```json
{"t":"time_sync","id":1,"utc":"2026-12-27T00:00:00Z","lat":49.035,"lon":2.078,"alt":45.0}*XX
{"t":"target","id":2,"kind":"azalt","az":180.0,"el":45.0}*XX
{"t":"target","id":3,"kind":"radec","ra":83.633,"dec":22.014}*XX
{"t":"target","id":4,"kind":"poly","t0":1766793600,"dt":172800,"cx":[...],"cy":[...]}*XX
{"t":"target","id":5,"kind":"tle","l1":"1 25544U ...","l2":"2 25544  ..."}*XX
{"t":"cmd","id":6,"op":"stop"}*XX
{"t":"cmd","id":7,"op":"park"}*XX
{"t":"cmd","id":8,"op":"calibrate"}*XX
{"t":"cmd","id":9,"op":"set_mode","mode":"pid"}*XX
{"t":"cmd","id":10,"op":"tip_power","v33":false,"v5":false}*XX
{"t":"ping","id":11}*XX
```

**`STM32 → ESP32`**
```json
{"t":"ack","id":2,"ok":true,"err":null}*XX
{"t":"ack","id":3,"ok":false,"err":"ERR_NO_TIME_SYNC"}*XX
{"t":"telemetry","fsm":"TRACKING","mode":"step","az":180.01,"el":44.99,"taz":180.00,"tel":45.00,"rtc":true,"gnss":false,"imu_m":true,"imu_f":false,"tmc_az":"OK","tmc_el":"OK","fault":0}*XX
{"t":"event","code":"FAULT_TMC_EL","detail":"OT_SHUTDOWN"}*XX
```

---

## 8. Console debug / CLI `UART9`

Logs non-bloquants via queue statique + TX `DMA1_Stream3` (découpage automatique par blocs de `512 o` dans `BSP_UartDma_SendUart9`). Mini-console RX interactive avec éditeur de ligne C pur (`App/cli/cli_line_editor.[ch]`, zéro `malloc`) pour tester sur banc sans ESP32 ni serveur Django :

- **Édition interactive :** écho immédiat des caractères imprimables, prompt `> `, déduplication `CRLF`, effacement Backspace (`0x08`/`0x7F` → `\b \b`), annulation `Ctrl+C`, effacement ligne `Ctrl+U`, absorption silencieuse des séquences ANSI non gérées.
- **Historique léger :** buffer circulaire statique de **8 commandes** navigable via flèches **Haut / Bas** (`ESC [ A`/`B`, `ESC O A`/`B`) ou `Ctrl+P` / `Ctrl+N`, sauvegarde/restauration du brouillon et non-duplication consécutive.
- **Sorties lisibles :** décodage explicite des états FSM (`IDLE`, `SLEWING`, `TRACKING`, `FAULT`…), des modes (`STEP_TRACKING` / `BNO_PID`), des codes d'erreur TMC2209 (`ERR_BUS`, `ERR_CRC`, `ERR_VERSION`, `ERR_IFCNT`…), des alertes `DRV_STATUS` (`Surchauffe(OT)`, `Pre-alerte-T(OTPW)`, `Court-circuit-GND/VS`, `Bobine-ouverte`, seuils `T>120..157C`) et des drapeaux `DIAG` (`AZ`/`EL`).

Commandes disponibles :

- `status` — état système, mode de contrôle, horloge RTC, défaut `DIAG`, positions `(az, el)` / cibles / `u256`, microsteps `1/N`, puissance, poulies GT2 et capteurs actifs
- `park` / `stop` — retour parking ou arrêt immédiat
- `goto <az> <el> [silent|auto|spread]` — pointage direct `AZALT` (`0..360°` sur les deux axes) avec choix optionnel du mode chopper TMC2209 (`stealth` accepté comme alias de `silent`)
- `move <d_az> <d_el> [silent|auto|spread]` — déplacement relatif en degrés (sans wrap modulo `360°`, utile pour valider `360°` et le rapport poulie GT2)
- `zero` — réinitialise la position logicielle courante à `(0, 0)`
- `enable <0|1>` — active/désactive les étages de puissance TMC2209 (`ENN`)
- `clearfault` — acquitte le verrou de défaut `DIAG`
- `mode <step|pid>` — bascule à chaud entre `STEP_TRACKING` et `BNO_PID`
- `gear <az|el> <in> <out>` — met à jour à chaud le nombre de dents poulie entrée/sortie GT2
- `tip <3v3> <5v>` — pilote les rails commutés de l'embout via `MCP23008`
- `tmc [auto|silent|spread]` — diagnostic détaillé des drivers TMC2209 ou bascule du mode chopper
- `imu` / `gnss` — diagnostics détaillés des BNO055 + `MCP23008` et du récepteur GNSS (4 décimales)
- `cal` — lance la calibration IMU
- `sensor <imu_m|imu_f|gnss> <0|1>` — active/désactive les capteurs
- `save` — persiste la configuration courante (`gear`, capteurs, offsets, PID) en Flash (`0x080E0000`)

---

## 9. Workflow CMake / STM32CubeCLT et état du socle

Le projet utilise désormais **CMake + Ninja** avec **STM32CubeCLT 1.23.0** (`/opt/st/stm32cubeclt_1.23.0`). Le linker script actif est **`Software/ProjetMSC/STM32H723xG_flash.ld`** (avec `.data`/`.bss` en `DTCMRAM` et la section `.dma_buf (NOLOAD)` en `RAM_D2` à `0x30000000`).

### 9.1 Correctifs et socle `App/` déjà intégrés et compilés
- **`.dma_buf` en `RAM_D2` (`STM32H723xG_flash.ld`)** : `KEEP(*(.dma_buf))` réservant `2560 o` (`0x30000000..0x30000A00`) pour `UART5_RX`, `UART7_RX`, `UART7_TX` et `UART9_TX` (`App/bsp/bsp_dma_buffers.*`).
- **`BSP_MPU_ConfigRamD2()` (`App/bsp/bsp_mpu.*`)** : active les horloges `D2SRAM1`/`D2SRAM2` (`__HAL_RCC_D2SRAM1_CLK_ENABLE()` / `D2SRAM2`, coupées par défaut au reset sur STM32H723) et configure la MPU Region 1 sur `0x30000000` (`32 Ko`, *Normal Non-Cacheable*, *Shareable*, *Execute-Never*).
- **`Core/Src/sdmmc.c` (`USER CODE BEGIN SDMMC1_Init 1`)** : ignore `HAL_SD_Init()` si `SD_DETECT` (`PC7`, actif bas) indique l'absence de carte microSD, évitant un blocage dans `Error_Handler()` au démarrage.
- **`Core/Src/main.c` (`SystemClock_Config`)** : `LSEDRIVE` réglé à `RCC_LSEDRIVE_MEDIUMHIGH` pour le quartz `32,768 kHz` `12,5 pF`.
- **`Core/Src/rtc.c` (`USER CODE BEGIN RTC_MspInit 0`)** : contournement du bug HAL STM32H7 où `HAL_RCCEx_PeriphCLKConfig()` réinitialise `BDCR` et restaure `LSEDRV` + `LSEON` en une seule écriture (ignorée pour `LSEDRV`, qui retombe à `LOW`). Le `USER CODE` écrit `LSEDRV = MEDIUMHIGH` avec `LSEON = 0`, active `LSEON`, attend `LSERDY`, puis fixe `RTCSEL = LSE` pour éviter le reset BDCR ultérieur.
- **`BSP_TIM7_Init()` (`App/bsp/bsp_tim7.*`)** : tick 1 kHz (`PSC=99`, `ARR=999`, `ARPE=1`, priorité `5`) + scrutation symétrique 1 kHz des broches `DIAG` (`PG2`/`PE15`).
- **`bsp_tmc_uart.c` & `tmc2209.c` (mises au point banc moteurs)** : `SLAVECONF.SENDDELAY = 2` (~208 µs), masquage `USART_CR1_RE` pendant TX + attente `REACK` + flush `RXFRQ` + pause inter-trame `200 µs`, remontée de `tmc_az_err`/`tmc_el_err` (`tmc2209_status_t`) dans `MotionSnapshot`, et réessai périodique d'init TMC toutes les `2000 ms` dans `TaskMotion`.
- **Console interactive `UART9` (`App/cli/cli_line_editor.[ch]`, `App/tasks/task_diag_log.c`)** : découpage multi-blocs TX DMA (`512 o`), écho des caractères, prompt `> `, Backspace/`Ctrl+C`/`Ctrl+U`, historique circulaire 8 commandes (flèches Haut/Bas, `Ctrl+P`/`Ctrl+N`), et formatage lisible des états FSM, erreurs TMC et alertes `DRV_STATUS`.
- **`BSP_EmergencyMotorCutoff()` & `vApplicationStackOverflowHook()` (`App/bsp/bsp_safety.*`)** : coupure directe registres (`ENN = HIGH`, `TIM1`/`TIM8` stoppés) appelée depuis `HardFault`/`MemManage`/`BusFault`/`UsageFault`, `Error_Handler`, `DIAG` et overflow de stack FreeRTOS.
- **Workarounds CubeMX (`USER CODE` préservés)** :
  - `Core/Inc/FreeRTOSConfig.h` : `USE_CUSTOM_SYSTICK_HANDLER_IMPLEMENTATION = 1` (évite la collision `SysTick_Handler` avec `cmsis_os2.c`), `configCHECK_FOR_STACK_OVERFLOW = 2`, `configUSE_NEWLIB_REENTRANT = 1`.
  - `Core/Src/stm32h7xx_hal_timebase_tim.c` & `Core/Src/stm32h7xx_it.c` : correction `SysTick_IRQn` → `TIM6_DAC_IRQn` et ajout de `TIM6_DAC_IRQHandler()` + délégation `SysTick_Handler()` vers `xPortSysTickHandler()`.
  - `Core/Src/i2c.c` : `GPIO_PULLUP` forcé dans `USER CODE BEGIN I2C2_MspInit 1` sur `PF0`/`PF1`.
  - `Core/Src/main.c` & `Core/Src/freertos.c` : minimalistes (`App_Init()` avant l'OS, `App_Start()` créant les 6 tâches statiques natives FreeRTOS, `StartDefaultTask` supprimée immédiatement via `vTaskDelete(NULL)`).

### 9.2 Compilation et flash en ligne de commande

```bash
export PATH="/opt/st/stm32cubeclt_1.23.0/GNU-tools-for-STM32/bin:/opt/st/stm32cubeclt_1.23.0/STM32CubeProgrammer/bin:$PATH"
cd Software/ProjetMSC
cmake --preset Debug
cmake --build --preset Debug
# Vérification complète (tests hôte + garde-fous statiques) :
make -C tests check
# Capture rapide de l'état banc via UART9 :
bash scripts/bench_snapshot.sh /dev/ttyUSB0 115200
# Flash via ST-Link :
STM32_Programmer_CLI -c port=SWD -w build/Debug/ProjetMSC.elf -v -rst
```

**Empreinte mémoire vérifiée (Debug, GCC 14.3.1)** : `FLASH 175 132 o / 1 Mo (16,70 %)`, `DTCMRAM 48 776 o / 128 Ko (37,21 %)`, `RAM_D2 2 560 o / 32 Ko (7,81 %)`.

### 9.3 Vigilance lors des futures régénérations CubeMX
1. Si `ProjetMSC.ioc` est régénéré par CubeMX, vérifier que `Core/Src/stm32h7xx_hal_timebase_tim.c` conserve bien `TIM6_DAC_IRQn` (zone hors `USER CODE`).
2. `ProjetMSC.ioc` inclut déjà `NVIC.TIM6_DAC_IRQn` et `NVIC.SysTick_IRQn` au format 10 champs CubeMX 6.19.
3. Les fichiers `.c` ajoutés sous `App/` sont déclarés dans `Software/ProjetMSC/CMakeLists.txt` (non écrasé par CubeMX).
4. En cas de modification de `STM32H723xG_flash.ld`, supprimer `build/Debug/ProjetMSC.elf` avant `cmake --build --preset Debug` pour forcer le relink (Ninja ne suit pas automatiquement le `.ld`).
