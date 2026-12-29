# Audit complet des pull-ups, pull-downs et états des broches — STM32H723ZGT6 & PCBs du projet

**Date :** 2026-12-04 (mis à jour le 2026-12-27 après mise à jour de `Software/ProjetMSC/ProjetMSC.ioc`)  
**Périmètre :** Cartes `PCB_Mere_V1`, `PCB_Pere_V1`, `PCB_Fils`, `PCB_Cousin_V1` et firmware CubeMX (`Software/ProjetMSC/`)  
**Méthode :** Audit exhaustif fondé sur les sources primaires du dépôt (datasheets PDF, fichiers `.kicad_pcb` et `.kicad_sch`, `.ioc`, `main.c`, `main.h`, `stm32h7xx_hal_msp.c`). Les rares points faisant appel à une spécification silicium hors PDF présents dans le dépôt (SX1276 nu, MCP23008, ESP32-C3, contrôleurs tactiles génériques) sont explicitement signalés comme tels.

> **Suivi des correctifs (2026-12-27) :**
> - **Déjà corrigé précédemment** dans `Software/ProjetMSC/ProjetMSC.ioc` / `main.c` : `PD0` (`LoRa_NRST`) en `GPIO_MODE_OUTPUT_OD` + `GPIO_PIN_SET` ; `PF6` (`SCREEN_SPI5_NSS`), `PF10` (`SCREEN_RST`) et `PA4` (`TACTIL_SPI6_NSS`) à `GPIO_PIN_SET` ; `SPI1`, `SPI5`, `SPI6` en `SPI_DATASIZE_8BIT`.
> - **Appliqué dans cette passe `ProjetMSC.ioc`** : `GPIO_PULLUP` sur `PF0`/`PF1` (`I2C2`) et `PB12`/`PA8`/`PE0`/`PG0` (`UART5/7/8/9_RX`) ; `GPIO_PULLDOWN` sur `PE2` (`IMU-M_EXTI2`), `PG12` (`LoRa_DIO0`), `PG2`/`PE15` (`TMC2209_DIAG`) et `PD15`/`PB10` (`TMC2209_INDEX`). *(Régénération STM32CubeIDE requise pour refléter ces réglages dans `Core/`.)*
> - **Contrainte matérielle identifiée (`EXTI2`)** : `PE2` (`IMU-M_EXTI2`) et `PG2` (`TMC2209_AZ_DIAG_GPIO_Input`) partagent la même ligne `EXTI2` (`SYSCFG->EXTICR1`). `PE2` reste sur `EXTI2` ; `PG2` et `PE15` restent en `GPIO_Input` + `GPIO_PULLDOWN` et sont scrutés symétriquement à **1 kHz dans `TIM7`** (cf. [firmware-architecture.md](../firmware-architecture.md)).
> - **Restant à vérifier / V2** : `PC2_C`/`PC3_C`/`PC4` (dépend des modules externes joystick/écran), `SPI1/5/6_MISO`, et correctifs matériels PCB V2 (`ENN`/`STEP`).

---

## Synthèse exécutive

L'audit complet des **144 broches** du `STM32H723ZGT6`, de l'ensemble des résistances des 4 PCBs et de la totalité du code d'initialisation (`main.c`, `stm32h7xx_hal_msp.c`) montre que **les deux bus I2C (`I2C1` et `I2C2`), le bus `SDMMC1`/`SD_DETECT`, `BOOT0`, `NRST`, `SWD`, `DIAG` TMC2209 et les résistances série `UART7` sont électriquement sains et sans conflit de pull-up/pull-down**.

En revanche, **toutes les broches configurées dans le firmware utilisent `GPIO_NOPULL` sans exception**, ce qui expose plusieurs entrées externes à des états flottants, et plusieurs anomalies concrètes (matérielles et logicielles) ont été mises en évidence :

| Gravité | Signal / Sous-système | Problème identifié | Type |
| :--- | :--- | :--- | :--- |
| **CRITIQUE (Matériel)** | `TMC2209` `ENN` (`PG7` AZ, `PE10` EL) | **Aucune pull-up externe** ni interne sur `ENN` (`DI` nu sans pull-down/up interne). Flottant pendant reset/boot/debug/flash avant `MX_GPIO_Init()`, alors que `ENN = LOW` active les étages de puissance 20 V (`TMC-2209.pdf`, p. 9, 12 : *« Start with ENN=high! »*). `STEP` (`PC6`/`PE9`) est également flottant au reset. | Matériel (PCB V2) |
| **CRITIQUE (Firmware)** | `LoRa` `NRESET` (`PD0`) | Initialisé à **`GPIO_PIN_RESET` (LOW)** en **`GPIO_MODE_OUTPUT_PP`** (`main.c:1253,1323`) : **maintient le module LoRa `U2` en reset permanent** dès le boot, et risque de contention push-pull contre le POR interne du SX1276 si passé à `HIGH` en push-pull au lieu d'Open-Drain. | Firmware (immédiat) |
| **ÉLEVÉ (Firmware)** | `SCREEN_SPI5_NSS` (`PF6`), `TACTIL_SPI6_NSS` (`PA4`), `SCREEN_RST` (`PF10`) | Initialisés à **`GPIO_PIN_RESET` (LOW)** dans `MX_GPIO_Init()` (`main.c:1238,1241`) : les deux chip-selects SPI actifs-bas démarrent **sélectionnés** et `SCREEN_RST` démarre à 0 V. | Firmware (immédiat) |
| **ÉLEVÉ (Firmware)** | `TACTIL_GPIO_EXTI4` (`PC4`) | Aucune pull externe sur `PCB_Mere`, configuré en **`GPIO_MODE_IT_RISING` + `GPIO_NOPULL`** (`main.c:1289-1290`). Si l'IRQ tactile externe est à drain ouvert active-bas (cas standard), la ligne ne remonte jamais à `HIGH` et déclenche des EXTI parasites si débranchée. | Firmware (à vérifier vs écran) |
| **MOYEN (Firmware)** | Boutons `PC2_C` (`JOYSTICK`) et `PC3_C` (`ETAT-B-ON/OFF`) | Aucune pull externe sur `PCB_Mere`, configurés en **`GPIO_MODE_INPUT` + `GPIO_NOPULL`** (`main.c:1275-1278`). Flottants si les contacts externes sont des contacts secs. De plus, `PC2_C`/`PC3_C` sont `TT_a` (**3,3 V max, non 5 V tolérants**). | Firmware (immédiat) |
| **MOYEN (Matériel / Latent)** | Doublon `PC3_C` (pin 29) + `PC5` (pin 45) sur `ETAT-B-ON/OFF` | Les deux broches STM32 sont **physiquement court-circuitées** sur le même net (`PCB_Mere_V1.kicad_pcb`). **Pas de conflit actuel** car `PC5` reste en mode Analog (Hi-Z) au reset, mais risque de court-circuit si `PC5` était configurée en sortie ultérieurement. | Vigilance firmware / PCB V2 |
| **MOYEN (Firmware)** | `UART5_RX` (`PB12`), `UART7_RX` (`PA8`), `UART8_RX` (`PE0`), `UART9_RX` (`PG0`), `I2C2` (`PF0`/`PF1`), `DIO0` (`PG12`) | Tous en `GPIO_NOPULL` sans pull sur `PCB_Mere` : **lignes flottantes** dès que le module associé (GNSS, ESP32, LIDAR, ST-Link, `PCB_Fils`) est débranché ou en reset → risques de faux `START` UART, `BUSY` I2C bloqué ou EXTI parasites. | Firmware (immédiat) |
| **INFO (Matériel)** | `PCB_Fils` `R11`/`R12` (10 kΩ sur `TPS22918` `ON`) | Tirent `ON` à `+3.3V` au démarrage avant init `MCP23008` : les rails commutés `+3V3 ENN` et `+5V ENN` du connecteur magnétique `U1` sont **ON par défaut** à la mise sous tension. | Conception `PCB_Fils` |
| **INFO (Matériel)** | `PCB_Cousin_V1.kicad_pcb` | PCB non routé / brouillon : toutes les broches de `U1` (`LG290P`) et `U2` (`SX1276S8S`) sont `unconnected` ; seuls `P1` (USB-C, `R1 = 5.1 kΩ` sur `CC`) et `U3` (`AP2112K-3.3`) sont connectés. | Statut `PCB_Cousin` |
| **VALIDÉ** | `I2C1` (`PB6`/`PB7`), `I2C2` (avec `PCB_Fils` branché), `SDMMC1` + `SD_DETECT`, `TMC2209` (`STDBY`/`SPREAD`/`MS1`/`MS2`/`DIR`/`DIAG`/`PDN_UART`), `BOOT0`, `NRST`, `SWD`, `ADC1`, `LED1_ETAT`, 40 broches inutilisées | **Aucun conflit de pull-up/pull-down.** Valeurs de résistances, courants de sink `I_OL`, niveaux logiques `V_OH`/`V_OL` et états de reset entièrement conformes aux datasheets. | Validé |

---

## Sources primaires inspectées

### Datasheets PDF (`Hardware/Datasheets/`)
- `STM32H723ZGT6.pdf` — STMicroelectronics **DS13313 Rev 1** (226 pages) : Section 3.10 (p. 28), Table 6–7 (p. 56–71), Section 6.3.6 I/O consumption (p. 103), Section 6.3.15 Table 49–50 & Fig. 17 (p. 119–122), Section 6.3.16 Table 54 & Fig. 18 (p. 127), Section 6.3.27 Table 92 (p. 176), Section 6.3.36 Table 102–103 (p. 187–188).
- `IMU BNO055 Bosh 9axes.pdf` — Bosch Sensortec **BST-BNO055-DS000-14 Rev 1.4** (107 pages) : Table 0-1 (p. 12), Section 3.2 (p. 18), Section 3.8.1 (p. 38), Section 3.10 (p. 47), Sections 4.5–4.6 & Tables 4-4 à 4-8 (p. 90–91), Table 5-1 & Fig. 9 (p. 97–98).
- `Module LoRa SX1276.pdf` — G-NiceRF **LoRa127X-C1 Rev 3.0** (11 pages) : Sections 1, 4, 5, 7 (p. 3–6).
- `TMC-2209.pdf` — Trinamic **TMC2209 Datasheet Rev. 1.03** (84 pages) : Sections 2.1–2.2 (p. 9–10), p. 12, Section 3.6 (p. 14), Sections 4.3–4.4 & Fig. 4.1–4.2 (p. 17–18), Section 20.2 (p. 73–76).
- `GNSS LQ290P Quectel (Cousin).pdf` — Quectel **LG290P Series Hardware Design** (54 pages) : Historique (p. 5), Table 6 (p. 21–23), Sections 4.1.1.1–4.1.1.4 & Fig. 11–13 (p. 30–32), Section 4.2.1 (p. 34), p. 38.
- `GNSS LQ290P Quectel Reference Desing(Cousin).pdf` — Quectel Reference Design (17 pages) : p. 9, 11.
- `LED bicolore.pdf` — Amicc **A-SP1102AR6GHC-A01-2C** (12 pages) : p. 2–3.

### Fichiers matériels KiCad (`Hardware/PCB/`)
- `Hardware/PCB/PCB_Mere/KiCad/PCB_Mere_V1.kicad_pcb` (KiCad 10.0, 83 empreintes) + schémas `.kicad_sch`
- `Hardware/PCB/PCB_Pere/KiCad_Pere/PCB_Pere_V1/PCB_Pere_V1.kicad_pcb` (100 empreintes) + schémas `.kicad_sch`
- `Hardware/PCB/PCB_Fils/PCB_Fils.kicad_pcb` (39 empreintes) + `PCB_Fils.kicad_sch`
- `Hardware/PCB/PCB_Cousin/Kicad_Cousin/PCB_Cousin_V1/PCB_Cousin_V1.kicad_pcb` (13 empreintes) + `PCB_Cousin_V1.kicad_sch`

### Firmware & configuration STM32 (`Hardware/PCB/PCB_Mere/`)
- `Hardware/PCB/PCB_Mere/ProjetMSC.ioc` (STM32CubeMX 6.18.1, FW_H7 V1.13.0)
- `Hardware/PCB/PCB_Mere/Core/Inc/main.h`
- `Hardware/PCB/PCB_Mere/Core/Src/main.c`
- `Hardware/PCB/PCB_Mere/Core/Src/stm32h7xx_hal_msp.c`
- `Hardware/PCB/PCB_Mere/Drivers/CMSIS/Device/ST/STM32H7xx/Include/stm32h723xx.h` et `stm32h7xx_hal.h`

---

## 1. Référentiel électrique STM32H723ZGT6 & configuration firmware globale

### 1.1 Paramètres I/O clés du `STM32H723ZGT6` (à `VDD = 3,3 V`)
D'après `STM32H723ZGT6.pdf` (DS13313 Rev 1) :

| Paramètre | Valeur min / typ / max | Condition | Source |
| :--- | :--- | :--- | :--- |
| Résistance interne pull-up `R_PU` | `30 / 40 / 50 kΩ` | `V_IN = V_SS` | Table 49, p. 120 |
| Résistance interne pull-down `R_PD` | `30 / 40 / 50 kΩ` | `V_IN = V_DD` | Table 49, p. 120 |
| Pull-up permanente sur `NRST` (`R_PU`) | `30 / 40 / 50 kΩ` | `V_IN = V_SS` | Section 6.3.16, Table 54, p. 127 |
| Seuil bas entrée I/O `V_IL(max)` (hors `BOOT0`) | `0,99 V` (CMOS `0,3·VDD`) / `1,22 V` (design `0,4·VDD−0,1`) | `VDD = 3,3 V` | Table 49, p. 119 ; Fig. 17, p. 121 |
| Seuil haut entrée I/O `V_IH(min)` (hors `BOOT0`) | `2,31 V` (CMOS `0,7·VDD`) / `1,80 V` (design `0,47·VDD+0,25`) | `VDD = 3,3 V` | Table 49, p. 119 ; Fig. 17, p. 121 |
| Seuils `BOOT0` (`V_IL(max)` / `V_IH(min)`) | `0,727 V` / `1,161 V` | `VDD = 3,3 V` | Table 49, p. 119 |
| Courant de fuite `I_leak` (`FT_xx`, `TT_xx`) | `±250 nA` max (`15 µA` sur `BOOT0`) | `0 < V_IN ≤ VDD` | Table 49, p. 120 |
| Capacité de broche `C_IO` | `5 pF` typ. | — | Table 49, p. 120 |
| Sortie `V_OL(max)` / `V_OH(min)` standard | `≤ 0,4 V` @ `+8 mA` / `≥ VDD − 0,4 V = 2,9 V` @ `−8 mA` | `2,7 V ≤ VDD ≤ 3,6 V` | Table 50, p. 122 |
| Sortie `V_OLFM+(max)` (`FT_f` en mode FM+) | `≤ 0,4 V` @ `20 mA` (note : Section 6.3.36 p. 187 indique que le 20 mA FM+ n'est pas supporté sur le périphérique I2C) | `2,3 V ≤ VDD ≤ 3,6 V` | Table 50, p. 122 ; Section 6.3.36, p. 187 |
| État après reset (hors broches debug) | **Mode Analog** (haute impédance, sans pull-up ni pull-down) | Reset système / POR | Section 3.10, p. 28 ; Table 6, p. 56 |
| État après reset des broches debug | `PA13 (JTMS/SWDIO)`, `PA14 (JTCK/SWCLK)`, `PA15 (JTDI)`, `PB3 (JTDO/TRACESWO)`, `PB4 (NJTRST)` restent en AF0 debug | Reset système / POR | Section 3.10, p. 28 ; Table 7, p. 67, 69–70 |

**Structures I/O notables utilisées dans ce projet (`Table 6`, p. 56 ; `Table 7`, p. 58–71) :**
- `FT_fh` / `FT_fa` : tolérant 5 V avec option I2C FM+ (`PB6`, `PB7`, `PF0`, `PF1`, `PC9`, `PC10`, `PC11`, `PA8`, `PB10`, `PD12`).
- `TT_a` : **3,3 V uniquement (NON tolérant 5 V)**, pad analogique direct avec interrupteur analogique `SYSCFG_PMCR` (`PC2_C` pin 28, `PC3_C` pin 29).
- `TT_ha` : **3,3 V uniquement (NON tolérant 5 V)** (`PA7` pin 43, `PC4` pin 44, `PC5` pin 45).
- **Avertissement ST sur les entrées flottantes** (`STM32H723ZGT6.pdf`, p. 103) : *« Caution: Any floating input pin can also settle to an intermediate voltage level or switch inadvertently, as a result of external electromagnetic noise. To avoid a current consumption related to floating pins, they must either be configured in analog mode, or forced internally to a definite digital value. »*

### 1.2 Constat global dans le firmware (`main.c` et `stm32h7xx_hal_msp.c`)
Inspection systématique de **100 %** des appels `HAL_GPIO_Init()` :
- Dans `stm32h7xx_hal_msp.c` (`ADC1` l. 125/130, `I2C1` l. 205, `I2C2` l. 238, `SDMMC1` l. 344/351, `SPI1` l. 437/444, `SPI5` l. 479, `SPI6` l. 514, `TIM1` l. 643, `TIM8` l. 664, `UART5` l. 743, `UART7` l. 777, `UART8` l. 811, `UART9` l. 845, `USART1` l. 879, `USART3` l. 914/921) : **tous sans exception ont `GPIO_InitStruct.Pull = GPIO_NOPULL`**.
- Dans `main.c` (`MX_GPIO_Init`, l. 1261–1354) : **tous sans exception ont `GPIO_InitStruct.Pull = GPIO_NOPULL`**.

---

## 2. Bus I2C1 (`PB6`/`PB7` → BNO055 Mère `U4`) — VALIDÉ

### 2.1 Câblage matériel (`PCB_Mere_V1.kicad_pcb`)
- `U1.136` (`PB6`, `FT_fh`) → net `IMU-M_I2C1_SCL` → `U4.19` (`COM1/SCL`) + **`R6` = `2,2 kΩ`** (LCSC `C25879`) vers `+3.3V`.
- `U1.137` (`PB7`, `FT_fa`) → net `IMU-M_I2C1_SDA` → `U4.20` (`COM0/SDA`) + **`R7` = `2,2 kΩ`** (LCSC `C25879`) vers `+3.3V`.
- `U4.17` (`COM3`) → **`R5` = `2,2 kΩ`** vers `+3.3V`. Le BNO055 intègre déjà une pull-up interne `R_up = 20..60 kΩ` (typ. `40 kΩ`) sur `COM3` (`IMU BNO055 Bosh 9axes.pdf`, Table 4-6, p. 90). Les deux tirent vers `+3.3V` (aucun conflit), fixant l'adresse I2C 7 bits à **`0x29`** (`0101001b`, Table 4-7, p. 91).
- `U4.5` (`PS1`) = `GND`, `U4.6` (`PS0`) = `GND` → interface I2C Standard/Fast (Table 4-4, p. 90).
- `U4.18` (`COM2`) = `GND`, `U4.15/16` = `GND`, `U4.3` (`VDD`) = `+3.3V`, `U4.28` (`VDDIO`) = `+3.3V` (alimentation simultanée conforme à Section 3.2, p. 18 et Table 5-1, p. 97).
- `U4.4` (`nBOOT_LOAD_PIN`) → **`R8` = `10 kΩ`** vers `+3.3V` → boot applicatif normal (Section 3.10, p. 47 ; Fig. 9, p. 98).
- `U4.11` (`nRESET`) → **`R9` = `10 kΩ`** vers `+3.3V` → conforme à Section 3.2, p. 18 et Fig. 9, p. 98.
- `U4.14` (`INT`) → `IMU-M_EXTI2` → `U1.1` (`PE2`).

### 2.2 Configuration firmware (`stm32h7xx_hal_msp.c:203-208`, `main.c:497-538`, `ProjetMSC.ioc:18,525`)
- `PB6`/`PB7` : `GPIO_MODE_AF_OD`, **`GPIO_NOPULL`**, `GPIO_AF4_I2C1`.
- Horloge noyau `I2C123Freq_Value = 100 MHz`, `Timing = 0x10C0ECFF` (`PRESC=1` → `t_PRESC = 20 ns`, `SCLH = 236` → `4,74 µs`, `SCLL = 255` → `5,12 µs`) → **Standard-mode 100 kHz**.

### 2.3 Dimensionnement électrique
- **Résistance équivalente :** `R_eq = 2,2 kΩ` (aucune pull-up interne activée sur le STM32).
- **Courant de sink `I_OL` :**
  - Court-circuit théorique (`V_OL = 0 V`) : $I_{OL,\max} = \frac{3{,}3\text{ V}}{2{,}2\text{ k}\Omega} = 1{,}50\text{ mA}$.
  - À `V_OL = 0,4 V` : $I_{OL} = \frac{3{,}3 - 0{,}4}{2{,}2\text{ k}\Omega} = 1{,}32\text{ mA}$ (à `VDD = 3,6 V` : `1,45 mA`).
- **Comparaison aux spécifications :**
  - **STM32H723ZGT6** (`Table 50`, p. 122) : `V_OL ≤ 0,4 V` jusqu'à **`8 mA`** → marge **×5,3**.
  - **BNO055** (`Table 0-1`, p. 12) : `VDDIO_VOL ≤ 0,2·VDDIO = 0,66 V` (typ. `0,33 V`) jusqu'à **`I_OL = 20 mA`** (et compatible I2C UM10204 `3 mA @ 0,4 V`, p. 91) → marge **×13,3**.
- **Temps de montée `t_r`** (`STM32H723ZGT6.pdf`, Section 6.3.36, p. 187 : $t_r = 0{,}8473 \cdot R_P \cdot C_{\text{load}}$) :
  - Capacité bus sur carte : `C_STM32 ≈ 5 pF` + `C_BNO055 ≤ 10 pF` (Table 4-6, p. 90) + pistes `~10–15 pF` ≈ `30 pF` → $t_r \approx 56\text{ ns}$ (`<< 1000 ns` en Sm 100 kHz et `<< 300 ns` en Fm 400 kHz).
- **Conflit d'adresse :** aucun (esclave unique `0x29`).

**Verdict I2C1 : VALIDÉ — aucun conflit.**

---

## 3. Bus I2C2 (`PF0`/`PF1` → `PCB_Fils` : BNO055 `U4` + `MCP23008` `U2`)

### 3.1 Vérification anti-double pull-up (`PCB_Mere_V1.kicad_pcb` + `PCB_Fils.kicad_pcb`)
- **Sur `PCB_Mere_V1` :** `U1.10` (`PF0`, `FT_fh`) → `IMU-F_I2C2_SDA` → `U6.4`, et `U1.11` (`PF1`, `FT_fh`) → `IMU-F_I2C2_SCL` → `U6.5`. **Aucune résistance de pull-up sur `PCB_Mere`.**
- **Sur `PCB_Fils` :**
  - `U6.5` → `IMU-F_I2C2_SCL` → **`R6` = `2,2 kΩ`** vers `+3.3V` + `U4.19` (`BNO055 COM1`) + `U2.19` (`MCP23008 SCL`).
  - `U6.4` → `IMU-F_I2C2_SDA` → **`R7` = `2,2 kΩ`** vers `+3.3V` + `U4.20` (`BNO055 COM0`) + `U2.20` (`MCP23008 SDA`).
- **Firmware (`stm32h7xx_hal_msp.c:236-241`) :** `PF0`/`PF1` en `GPIO_MODE_AF_OD`, **`GPIO_NOPULL`**, `GPIO_AF4_I2C2`, `Timing = 0x10C0ECFF` (100 kHz).

**Conclusion double pull-up :** il n'y a **PAS de double pull-up** — seule la paire `R6`/`R7` (`2,2 kΩ`) sur `PCB_Fils` est présente.

### 3.2 Calculs électriques & compatibilité d'adresses (avec `PCB_Fils` branché)
- **`R_eq = 2,2 kΩ`** → **`I_OL = 1,50 mA`** max (`1,32 mA` à `V_OL = 0,4 V`), identique à `I2C1` : largement conforme aux specs `STM32H723` (`8 mA @ 0,4 V`), `BNO055` (`20 mA @ 0,2·VDDIO`), et `MCP23008` (conforme I2C standard `≥ 3 mA @ 0,4 V` — note : datasheet `MCP23008` absente de `Hardware/Datasheets/`).
- **Adresses I2C 7 bits sur `I2C2` :**
  - `U4` (`BNO055`) : `PS1 = GND`, `PS0 = GND`, `COM2 = GND`, `COM3` tiré à `+3.3V` par `R5 = 2,2 kΩ` → **`0x29`**.
  - `U2` (`MCP23008-E/ML`) : `A2 (pin 1) = GND`, `A1 (pin 2) = GND`, `A0 (pin 3) = GND` → **`0x20`** (plage MCP23008 `0x20..0x27`).
  - **Aucun conflit d'adresse** (`0x29 ≠ 0x20`).
- **Autres pull-ups sur `PCB_Fils` :**
  - `U4.4` (`nBOOT_LOAD_PIN`) → `R8 = 10 kΩ` vers `+3.3V` (pont à souder ouvert `JP2` vers `MCP23008 GP2/GPIO1`) : conforme.
  - `U4.11` (`nRESET`) → `R9 = 10 kΩ` vers `+3.3V` (pont à souder ouvert `JP1` vers `MCP23008 GP3/GPIO2`) : conforme.
  - `U2.4` (`MCP23008 RESET`) → `R10 = 10 kΩ` vers `+3.3V` : maintient le MCP23008 hors reset, conforme.
  - `U4.14` (`BNO055 INT`) et `U2.7` (`MCP23008 INT`) : non connectés.
- **Capacité du faisceau `U6` (Mère ↔ Fils) :** avec `R_P = 2,2 kΩ` à 100 kHz (`t_r(max) = 1000 ns`), la limite de capacité est dictée par le `BNO055` (`C_I2C_Load(max) = 400 pF`, Table 4-6, p. 90 → `t_r = 746 ns < 1000 ns`). À 400 kHz (`t_r(max) = 300 ns`), la capacité totale câble + composants devra rester `≤ 160 pF`.

### 3.3 Points d'attention sur `I2C2` et `PCB_Fils`
1. **Bus `I2C2` flottant si `PCB_Fils` est débranché de `U6` :** sans pull-up sur `PCB_Mere` et avec `GPIO_NOPULL` sur `PF0`/`PF1`, si la carte `PCB_Fils` n'est pas connectée, `SDA`/`SCL` flottent et peuvent bloquer le flag `I2C_ISR_BUSY` dès `MX_I2C2_Init()`.
   - **Correctif firmware sûr (sans aucun conflit)** : activer **`GPIO_PULLUP`** sur `PF0`/`PF1` dans `HAL_I2C_MspInit()`. Quand `PCB_Fils` est branché, `R_eq = 2,2 kΩ // R_PU(30..50 kΩ) = 2,05..2,11 kΩ`, soit `I_OL = 1,56..1,61 mA` (`1,37..1,41 mA` à `V_OL = 0,4 V`), toujours très largement dans les specs ; quand `PCB_Fils` est débranché, le pull-up interne `40 kΩ` maintient `I2C2` proprement à `IDLE HIGH`.
2. **Pull-ups `R11` et `R12` (10 kΩ) sur `TPS22918` (`U3`, `U5`) :** sur `PCB_Fils`, `R11` (10 kΩ → `+3.3V`) tire `TPS 3.3V` (`U3.3 ON` + `MCP23008 GP0`) à l'état haut, et `R12` (10 kΩ → `+3.3V`) tire `TPS 5V` (`U5.3 ON` + `MCP23008 GP1`) à l'état haut. Comme les GPIOs du `MCP23008` démarrent en entrée haute impédance au reset, les commutateurs de charge `TPS22918` (`ON` actif haut) alimentent **`+3V3 ENN` et `+5V ENN` (connecteur magnétique `U1`) dès la mise sous tension**, avant toute commande I2C. Ce n'est pas un conflit électrique, mais c'est à noter si un état **OFF par défaut** était attendu (il aurait fallu des pull-downs 10 kΩ).

---

## 4. Interface SDMMC1 (`PC8..PC12`, `PD2`) & `SD_DETECT` (`PC7`) — VALIDÉ

### 4.1 Câblage matériel (`PCB_Mere_V1.kicad_pcb`)
- **Lignes data & commande** : `R2` (`SD_CMD`/`PD2`), `R3` (`SD_D3`/`PC11`), `R4` (`SD_D2`/`PC10`), `R10` (`SD_D1`/`PC9`), `R11` (`SD_D0`/`PC8`) = **`47 kΩ`** (LCSC `C25792`) vers `+3.3V`.
- **Horloge `SD_CK` (`PC12` → `TF1.5`)** : pas de pull-up (conforme à la spécification SD, ligne toujours pilotée en push-pull par l'hôte).
- **Détection de carte `SD_DETECT` (`PC7`, pin 97)** :
  - `TF1.G4` (`DET`) = `GND` ; `TF1.G3` (`POL`) relié à `+3.3V` par **`R13 = 10 kΩ`** et à `PC7` par **`R12 = 10 kΩ`** en série, avec **`C29 = 10 nF`** entre `PC7` et `GND`.
  - **Carte absente** (contact `G3–G4` ouvert) : `PC7` tiré à `+3.3V` via `R13 + R12 = 20 kΩ` (`τ = 200 µs`). Avec `I_leak ≤ ±250 nA` (`STM32H723ZGT6.pdf`, Table 49, p. 120), chute `≤ 5 mV` → `V_PC7 ≈ 3,30 V` (`HIGH`).
  - **Carte insérée** (contact `G3–G4` fermé vers `GND`) : `POL = 0 V`, `PC7` tiré à `0 V` via `R12 = 10 kΩ` (`τ = 100 µs`), courant dans `R13` = `0,33 mA` → `V_PC7 ≈ 0 V` (`LOW`).

### 4.2 Cohérence firmware (`stm32h7xx_hal_msp.c:341-354`, `main.c:598,1275-1278`)
- `PC8..PC12`, `PD2` : `GPIO_MODE_AF_PP`, `GPIO_NOPULL`, `GPIO_SPEED_FREQ_VERY_HIGH`, `GPIO_AF12_SDMMC1`. Les 5 pull-ups externes `47 kΩ` sont dans la plage nominale SD (10–100 kΩ) sans cumul interne inutile.
- `PC7` (`SD_DETECT`) : `GPIO_MODE_INPUT`, **`GPIO_NOPULL`**, et `main.c:598` teste bien `HAL_GPIO_ReadPin(SD_DETECT_GPIO_Port, SD_DETECT_Pin) != GPIO_PIN_RESET` (actif bas = carte présente).
- **Garde-fou :** ne **jamais** activer `GPIO_PULLDOWN` interne sur `PC7` : le pont diviseur formé par `R13 + R12 = 20 kΩ` et `R_PD(min) = 30 kΩ` abaisserait le niveau haut à $3{,}3 \times \frac{30}{50} = 1{,}98\text{ V}$, sous le seuil CMOS strict `V_IH(min) = 2,31 V`.

**Verdict SDMMC1 & `SD_DETECT` : VALIDÉ — aucun conflit.**

---

## 5. Drivers moteurs TMC2209 (`PCB_Pere`, `U2` Azimutal & `U7` Élévation)

### 5.1 Cartographie complète des broches & résistances (`PCB_Mere_V1` ↔ `PCB_Pere_V1`)
Toutes les lignes traversent `H1` (20 broches) et `H3`/`H2` (10 broches) avec une correspondance 1:1 vérifiée broche par broche entre `PCB_Mere_V1.kicad_pcb` et `PCB_Pere_V1.kicad_pcb`.

| Signal TMC2209 | Pin TMC | Type interne (`TMC-2209.pdf` p. 9–10, 76) | Pull externe (`PCB_Pere`) | Pin STM32 (AZ / EL) | Config firmware (`main.c` / `msp.c`) | Verdict |
| :--- | :---: | :--- | :--- | :--- | :--- | :--- |
| **`ENN`** | 2 | **`DI` (AUCUN pull interne)** | **AUCUNE** | `PG7` / `PE10` | `OUTPUT_PP`, `NOPULL`, init `SET` (`main.c:1247,1259`) | **CRITIQUE (flottant au reset)** |
| **`STEP`** | 16 | **`DI` (AUCUN pull interne)** | **AUCUNE** | `PC6` (`TIM8`) / `PE9` (`TIM1`) | `AF_PP`, `NOPULL` (`msp.c:643,664`) | **Risque au reset si `ENN` bas** |
| `STDBY` | 20 | `DI (pd)` : `80–120 kΩ` (typ. `100 kΩ`) | `R3` / `R19` = `100 kΩ` → `GND` | `PD14` / `PD9` | `OUTPUT_PP`, `NOPULL`, init `RESET` | **OK** (`R_eq ≈ 50 kΩ`, `66 µA` à `HIGH`) |
| `SPREAD` | 7 | `DI (pd)` : `132–200 kΩ` (typ. `166 kΩ`) | `R4` / `R8` = `100 kΩ` → `GND` | `PG6` / `PE11` | `OUTPUT_PP`, `NOPULL`, init `RESET` | **OK** (`R_eq ≈ 62,4 kΩ`, `53 µA` à `HIGH`) |
| `MS1_AD0` | 9 | `DI (pd)` : `132–200 kΩ` (typ. `166 kΩ`) | Aucune | `PG4` / `PE13` | `OUTPUT_PP`, `NOPULL`, init `RESET` | **OK** (addr `0` par défaut) |
| `MS2_AD1` | 10 | `DI (pd)` : `132–200 kΩ` (typ. `166 kΩ`) | Aucune | `PG3` / `PE14` | `OUTPUT_PP`, `NOPULL`, init `RESET` | **OK** (addr `0` par défaut) |
| `DIR` | 19 | `DI (pd)` : `132–200 kΩ` (typ. `166 kΩ`) | Aucune | `PG5` / `PE12` | `OUTPUT_PP`, `NOPULL`, init `RESET` | **OK** |
| `DIAG` | 11 | `DO` push-pull (`V_OH ≥ V_VIO−0,2 V` @ `−2 mA`) | `R5`/`R12` = `1 kΩ` → `LED2`/`LED3` (Jaune) → `GND` | `PG2` / `PE15` | `INPUT`, `NOPULL` (`main.c:1312,1337`) | **OK (chiffré ci-dessous)** |
| `INDEX` | 12 | `DO` push-pull | Aucune | `PD15` / `PB10` | `INPUT`, `NOPULL` (`main.c:1318,1331`) | **OK** (`PULLDOWN` si `PCB_Pere` absent) |
| `PDN_UART` | 14 | `DIO` Schmitt (`VCC_IO = 3,3 V`) | `R10`/`R18` = `1 kΩ` entre `TX` et `RX/PDN_UART` | `PB14/15` (`USART1`) / `PD8/PB11` (`USART3`) | `AF_PP`, `NOPULL` (`msp.c:879,914,921`) | **OK** (conforme Fig. 4.1 p. 17) |

### 5.2 Défaut matériel critique : `ENN` (`PG7` / `PE10`) flottant au reset MCU
- **Preuve datasheet :** dans `TMC-2209.pdf` (Section 2.2, p. 9), `ENN` (pin 2) est listé **`DI`** sans mention `(pd)` ni `(pu)` — contrairement à `SPREAD`, `MS1_AD0`, `MS2_AD1`, `DIR` et `STDBY`. En page 12, Trinamic souligne explicitement : **`Start with ENN=high!`** (`ENN = LOW` active les ponts en H 20 V).
- **Comportement réel au démarrage :** tant que le STM32 est en reset (`NRST = 0`), en bootloader, arrêté en debug SWD, en flashage ou avant `MX_GPIO_Init()` (`main.c:293`), `PG7` et `PE10` sont en **mode Analog (haute impédance)** (`STM32H723ZGT6.pdf`, p. 28). Sans résistance externe, `ENN` flotte librement : si un couplage capacitif le porte sous `0,3 × 3,3 V = 0,99 V` (`TMC-2209.pdf`, p. 76), les moteurs s'alimentent intempestivement (et `STEP`, également `DI` sans pull-down, peut capter des fronts parasites).
- **Atténuation actuelle :** `main.c:1247,1259` écrit bien `GPIO_PIN_SET` sur `PE10` et `PG7` **avant** le `HAL_GPIO_Init()`, minimisant la fenêtre à quelques millisecondes lors d'un boot normal — mais la fenêtre reste ouverte pendant tout reset/flash/crash.
- **Recommandation PCB V2 :** ajouter une pull-up **`10 kΩ` vers `+3V3`** sur `ENN` (`U2.2` et `U7.2`) et une pull-down **`100 kΩ` vers `GND`** sur `STEP` (`U2.16` et `U7.16`). *(Note : si le mode low-power `STDBY = HIGH` est utilisé ultérieurement, le firmware devra forcer `ENN = LOW` conformément à `TMC-2209.pdf`, Section 3.6, p. 14.)*

### 5.3 Analyse chiffrée de `DIAG` (`PG2`/`PE15`) + `R5`/`R12` (1 kΩ) + `LED2`/`LED3` — VALIDÉ
- **Circuit (`PCB_Pere_V1.kicad_pcb`) :** `U2.11` / `U7.11` (`DIAG`) attaque simultanément l'entrée STM32 (`PG2` / `PE15`, `I_leak ≤ ±250 nA`) et la branche `R5` / `R12` (`1 kΩ ±1%`) en série avec `LED2` / `LED3` (LED jaune 0805 KENTO `KT-0805黄灯`, LCSC `C2296`, `V_F ≈ 1,8–2,1 V` à `1–2 mA`) vers `GND`.
- **Spécification étage de sortie `DIAG` (`TMC-2209.pdf`, Section 20.2, p. 76) :**
  - `V_OUTHI ≥ V_VIO − 0,2 V = 3,10 V` pour **`I_OUTHI = −2 mA`** (`R_out(max) ≈ 0,2 V / 2 mA = 100 Ω`).
  - `V_OUTLO ≤ 0,2 V` pour `I_OUTLO = +2 mA`.
- **Calcul à l'état `DIAG = HIGH` (`V_VIO = 3,3 V`) :**
  - Pire cas `V_F = 1,8 V` : $I_{\text{LED}} \approx \frac{3{,}3 - 1{,}8}{1000 + 100} = 1{,}36\text{ mA} < 2\text{ mA}$ (même avec `V_F = 1,6 V`, `I_LED = 1,55 mA < 2 mA`).
  - Tension résultante sur le nœud `DIAG` : $V_{\text{DIAG,HIGH}} \approx 3{,}3 - (1{,}36\text{ mA} \times 100\,\Omega) \approx 3{,}16\text{ V}$ (garanti **`≥ 3,10 V`** car `I_LED < 2 mA`).
- **Comparaison aux seuils d'entrée STM32 (`Table 49`, p. 119) :**
  - Seuil CMOS strict `V_IH(min) = 0,7 × 3,3 V = 2,31 V` (design `1,80 V`).
  - **`V_DIAG(HIGH) ≥ 3,10 V >> 2,31 V` → marge de bruit ≥ `0,79 V` (CMOS) / ≥ `1,30 V` (design).**
- **À l'état `DIAG = LOW` :** LED bloquée (`0 V`), `V_DIAG ≤ 0,2 V << V_IL(max) = 0,99 V`.
- **Verdict `DIAG` :** **aucun conflit de niveau logique** ; la résistance de `1 kΩ` protège parfaitement la sortance `2 mA` du TMC2209 tout en assurant un niveau haut franc sur `PG2`/`PE15`.

### 5.4 Liaison single-wire `PDN_UART` (`R10`/`R18` = 1 kΩ) — VALIDÉ
- **Câblage :** `TX` (`PB14`/`PD8`) → `R10`/`R18` (`1 kΩ`) → nœud `PDN_UART` + `RX` (`PB15`/`PB11`) : strictement conforme à **Figure 4.1** de `TMC-2209.pdf` (Section 4.3, p. 17).
- **Repos :** `USART1_TX` / `USART3_TX` maintiennent `PDN_UART` à `3,3 V` (IDLE HIGH) via `1 kΩ` (les pull-ups `22 kΩ` de la Figure 4.2 p. 18 ne s'appliquent qu'en présence de switches analogiques `74HC4066` isolant la ligne).
- **Réponse TMC (`PDN_UART = 0 V` contre `TX = 3,3 V`) :** $I_{\text{sink}} \approx \frac{3{,}3 - 0{,}2}{1\text{ k}\Omega} = 3{,}1\text{ mA}$ (dimensionnement prescrit par Trinamic ; niveau bas `~0,3 V << V_IL(max) = 0,99 V`). L'écho TX est correctement masqué dans `main.c:164-166`.

---

## 6. Module LoRa SX1276 (`U2`, G-NiceRF `LoRa1276-C1-868MHZ`)

### 6.1 `PD0` (`LoRa_NRST_STM_GPIO_Output` → `U2.6 NRESET`) — BUG FIRMWARE ACTIF + RISQUE PUSH-PULL
- **Matériel (`PCB_Mere_V1.kicad_pcb`) :** liaison directe `U1.114 (PD0)` ↔ `U2.6 (NRESET)`, sans pull-up/pull-down externe (identique au schéma d'application de `Module LoRa SX1276.pdf`, Section 5, p. 5).
- **Firmware (`main.c:1253,1322-1326`, `ProjetMSC.ioc:283-286`) :**
  ```c
  HAL_GPIO_WritePin(GPIOD, ... | LoRa_NRST_STM_GPIO_Output_Pin, GPIO_PIN_RESET); // <-- LOW = RESET !
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  ```
- **Problème #1 (Bug actif immédiat) :** `NRESET` est actif à l'état bas (`Module LoRa SX1276.pdf`, Section 7, p. 6 : `Reset input`). `MX_GPIO_Init()` force `PD0 = 0 V` au démarrage (aucun `PD0.PinState=GPIO_PIN_SET` dans `ProjetMSC.ioc`), **maintenant le module LoRa bloqué en reset en permanence** jusqu'à intervention logicielle.
- **Problème #2 (Mode Push-Pull vs recommandation silicium SX1276) :** `U2` intègre la puce Semtech `SX1276` (`Module LoRa SX1276.pdf`, Section 1, p. 3). *(Source externe au dépôt — Semtech SX1276/77/78/79 Datasheet, Section 7.2.2 Manual Reset)* : la broche `NRESET` du SX1276 comporte une pull-up interne (~100 kΩ) et est **pilotée à `LOW` en interne lors du POR** ; Semtech recommande de ne **jamais** la forcer à `HIGH` en Push-Pull, mais de la tirer à `LOW` ≥ 100 µs puis de la **relâcher en Haute Impédance (Open-Drain ou Input)** pour éviter toute contention avec le POR interne.
- **Correctif firmware (zéro modif PCB) :** passer `PD0` en **`GPIO_MODE_OUTPUT_OD`**, **`GPIO_NOPULL`**, état initial **`GPIO_PIN_SET`** (sortie relâchée en Hi-Z → le pull-up interne du SX1276 maintient `NRESET` à `3,3 V` ; lors d'un reset manuel, écrire `RESET` ≥ 1 ms puis revenir à `SET`).

### 6.2 `PG12` (`DIO0`, EXTI12) et `SPI1` + `PG10` (`NSS`)
- **`PG10` (`LoRa_SPI1_NSS` → `U2.5`) :** correctement initialisé à **`GPIO_PIN_SET` (HIGH)** en `OUTPUT_PP` (`ProjetMSC.ioc:399`, `main.c:1259`). Aucune pull-up externe sur `NSS` (flottant avant `MX_GPIO_Init()`, sans impact car `SCK` `PG11` est aussi Hi-Z avant `MX_SPI1_Init()`).
- **`SPI1` (`PD7` MOSI, `PG9` MISO, `PG11` SCK) :** `GPIO_MODE_AF_PP`, `GPIO_NOPULL` (`stm32h7xx_hal_msp.c:435-447`). `PG9` (`MISO`) flotte quand `NSS = HIGH` → un `GPIO_PULLDOWN` (ou `GPIO_PULLUP`) sur `PG9` évite toute consommation flottante. *(Note hors pull-up : `MX_SPI1_Init()` configure `DataSize = SPI_DATASIZE_4BIT` à `main.c:642`, à corriger en `8BIT`.)*
- **`PG12` (`LoRa_DIO0_STM_GPIO_EXTI12` → `U2.14`) :** configuré en `GPIO_MODE_IT_RISING`, **`GPIO_NOPULL`** (`main.c:1351-1352`). Lorsque `U2` est en reset (ou absent), `DIO0` est Hi-Z → risque d'interruptions EXTI12 parasites. **Recommandation :** activer **`GPIO_PULLDOWN`** sur `PG12` (consommation `82 µA` quand `DIO0 = HIGH`, sans conflit avec la sortie numérique push-pull `DIO0`).

---

## 7. Interfaces UART (`UART5` GNSS, `UART7` ESP32-C3, `UART8` LIDAR, `UART9` Debug)

### 7.1 Synthèse des lignes UART (hors TMC2209)

| Périphérique | Usage | Broches STM32 | Matériel (`PCB_Mere` / cible) | Pull firmware (`msp.c`) | Risque ligne `RX` flottante | Recommandation |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **`UART5`** | GNSS (`CN2`) | `PB12` (RX), `PB13` (TX) | Direct → `CN2` (`+5V`, `GND`, `TX`, `RX`). Aucune pull sur `PCB_Mere`. | `GPIO_NOPULL` (l. 743) | **OUI** si GNSS débranché de `CN2` | **`GPIO_PULLUP` sur `PB12` (RX)** |
| **`UART7`** | ESP32-C3 (`U3`) | `PA8` (RX), `PA15` (TX) | `R18` (1 kΩ) sur `PA8`→`GPIO6`, `R17` (1 kΩ) sur `PA15`→`GPIO5`. | `GPIO_NOPULL` (l. 777) | **OUI** si ESP32 en reset / absent | **`GPIO_PULLUP` sur `PA8` (RX)** |
| **`UART8`** | LIDAR (`U6`→`PCB_Fils`→`U1`) | `PE0` (RX), `PE1` (TX) | Direct via faisceau `U6` et connecteur magnétique `U1`. Aucune pull. | `GPIO_NOPULL` (l. 811) | **OUI** dès que module magnétique débranché ou `TPS` OFF | **`GPIO_PULLUP` sur `PE0` (RX)** |
| **`UART9`** | Debug (`CN1` STDC14) | `PG0` (RX), `PG1` (TX) | Direct → `CN1.13`/`CN1.14`. Aucune pull. | `GPIO_NOPULL` (l. 845) | **OUI** dès que sonde ST-Link débranchée | **`GPIO_PULLUP` sur `PG0` (RX)** |

L'activation de **`GPIO_PULLUP`** (`30–50 kΩ`, typ. `40 kΩ`) uniquement sur les broches **`RX`** maintient chaque récepteur à l'état **IDLE UART (`HIGH`)** lorsqu'aucun émetteur n'est branché, supprimant les faux bits de START (`FE`/`NE`/`ORE`) et la consommation du trigger de Schmitt (`STM32H723ZGT6.pdf`, p. 103), tout en ne tirant que `~82 µA` (négligeable) quand l'émetteur distant force `LOW`.

### 7.2 Détails spécifiques `UART5` (GNSS Quectel `LG290P` & `PCB_Cousin`)
- **Niveaux logiques `LG290P` (`GNSS LQ290P Quectel (Cousin).pdf`, p. 12, Table 6 p. 21, p. 38) :** `VCC = 3,0–3,6 V` (typ. `3,3 V`), I/O indexées sur `VCC` (`V_OH(min) = VCC − 0,7 V = 2,6 V`, `V_OH(nom) = 3,0 V`, `V_OL(max) = 0,4 V`, `V_IH(min) = 0,7·VCC = 2,31 V`, `V_IL(max) = 0,2·VCC = 0,66 V`, `V_IN_IO(max) = VCC + 0,3 V = 3,6 V`). Pleinement compatible 3,3 V avec `PB12`/`PB13` (`FT_h`).
- **Pull-ups internes du `LG290P` :**
  - **UART1–3 (`Fig. 11–13`, p. 30–32 ; historique p. 5) :** le module intègre une **pull-up interne `10 kΩ` vers `VCC` sur `RXD`** et une **résistance série `510 Ω` sur `TXD`**. Avec `GPIO_PULLUP` (`40 kΩ` typ., `30 kΩ` min) activé sur `PB12` (`UART5_RX`), lorsque `TXD` du `LG290P` sort `0 V` à travers `510 Ω`, le pont diviseur donne $V_{PB12} = 3{,}3 \times \frac{510}{510 + 30000} = 0{,}055\text{ V} \ll V_{IL,\max} = 0{,}99\text{ V}$ → **aucun conflit !**
  - **`RESET_N` (pin 8, Section 4.2.1 p. 34 & `Reference Design` p. 9) :** pull-up interne **`20 kΩ` vers `VCC`** (*« thus no external pull-up circuit is allowed for this pin »*, commande Open-Collector recommandée).
  - **I2C (`LG290P (03)`, Section 4.1.1.4, p. 32) :** pull-ups internes `2,2 kΩ` intégrées (non utilisées ici).
- **Attention alimentation `CN2` (`PCB_Mere_V1.kicad_pcb`) :** `CN2.2` délivre **`+5V`** (pas de `+3.3V`), donc la carte GNSS connectée sur `CN2` doit impérativement réguler en `3,3 V` (comme `U3 AP2112K-3.3` prévu sur `PCB_Cousin`) et ne jamais exposer `5 V` sur les broches du `LG290P`.
- **État de `PCB_Cousin_V1.kicad_pcb` :** seuls `P1` (USB-C avec pull-down **`R1 = 5,1 kΩ`** sur `CC_A5`, conforme USB-C UFP ; noter `VCONN_B5` non connecté), `C1` (`10 µF`) et `U3` (`AP2112K-3.3`) sont connectés. Toutes les broches de `U1` (`LG290P`) et `U2` (`SX1276S8S+T-X1`) sont `unconnected` (carte encore en cours de conception).

### 7.3 Détails spécifiques `UART7` (ESP32-C3 SuperMini `U3`)
- **Résistances série `R17` et `R18` (`1 kΩ`, `PCB_Mere_V1.kicad_pcb`) :**
  - `PA15 (pin 110)` → `R17 (1 kΩ)` → `U3.1 (GPIO5)` ; `PA8 (pin 100)` → `R18 (1 kΩ)` → `U3.2 (GPIO6)`.
  - Limitent tout courant de back-powering entre domaines `3,3 V` (STM32 vs LDO interne SuperMini alimenté via diode Schottky `D1 SS34`) à `≤ 3,3 mA`.
  - Avec `GPIO_PULLUP` activé sur `PA8` (`R_PU ≥ 30 kΩ`), lorsque `GPIO6` tire à `0 V` via `R18 = 1 kΩ`, $V_{PA8} = 3{,}3 \times \frac{1\text{ k}\Omega}{1\text{ k}\Omega + 30\text{ k}\Omega} = 0{,}106\text{ V} \ll V_{IL,\max} = 0{,}99\text{ V}$ → **aucun conflit**.
- **État au reset de `PA15 (JTDI)` (`STM32H723ZGT6.pdf`, Table 7, p. 67) :** au reset, `PA15` reste en AF0 `JTDI` (pull-up interne actif), maintenant la ligne `TX` à `HIGH` jusqu'à `HAL_UART_MspInit()` (`stm32h7xx_hal_msp.c:775-780`) → transition propre sans glitch bas.
- **Strapping pins ESP32-C3 (`GPIO5` / `GPIO6`) :** *(source externe au dépôt — Espressif ESP32-C3 Datasheet)* les broches de strapping de l'ESP32-C3 sont **`GPIO2`, `GPIO8` et `GPIO9`** (toutes `unconnected` sur `U3`, `PCB_Mere_V1.kicad_pcb`). **`GPIO5` et `GPIO6` ne sont PAS des strapping pins** → **aucun conflit de boot ESP32-C3**.

---

## 8. SPI5, SPI6, EXTI, Boutons/Entrées, `BOOT0`, `NRST`, SWD, ADC, LED & Broches inutilisées

### 8.1 SPI5 (Écran → `U7`) et SPI6 (Tactile → `U5`) — ANOMALIES D'ÉTAT INITIAL `NSS`/`RST`
- **Matériel (`PCB_Mere_V1.kicad_pcb`) :** aucune résistance pull-up/pull-down sur `PF6..PF10` (`U7`) ni sur `PA4..PA7` (`U5`). Note : `PA7` (`TACTIL_SPI6_MOSI`) est `TT_ha` (3,3 V max).
- **Anomalies firmware (`main.c:1238,1241`) :**
  - `PF6` (`SCREEN_SPI5_NSS`) initialisé à **`GPIO_PIN_RESET` (LOW = actif/sélectionné)** au lieu de `GPIO_PIN_SET` !
  - `PF10` (`SCREEN_RST_GPIO_Output`) initialisé à **`GPIO_PIN_RESET` (LOW = en reset si actif-bas)** !
  - `PA4` (`TACTIL_SPI6_NSS`) initialisé à **`GPIO_PIN_RESET` (LOW = actif/sélectionné)** au lieu de `GPIO_PIN_SET` !
- **Lignes `MISO` (`PF8` SPI5, `PA6` SPI6) :** en `GPIO_NOPULL` (`stm32h7xx_hal_msp.c:479,514`) ; flottantes dès que `NSS = HIGH` (esclave en Hi-Z) ou module débranché → `GPIO_PULLDOWN` (ou `GPIO_PULLUP`) recommandé.
- *(Note hors pull-up : `MX_SPI5_Init()` et `MX_SPI6_Init()` ont `SPI_DATASIZE_4BIT` par défaut à `main.c:690,738`.)*

### 8.2 Interruptions EXTI (`PE2`, `PC4`, `PG12`)
- **`PE2` (`IMU_M_EXTI2` ← `U4.14 BNO055 INT`) :** `GPIO_MODE_IT_RISING`, `GPIO_NOPULL` (`main.c:1262-1265`). D'après `IMU BNO055 Bosh 9axes.pdf` (Section 3.8.1, p. 38 ; Table 5-1, p. 97 ; Fig. 9, p. 98), `INT` est une sortie numérique active **front montant / niveau haut** sans pull-up requis. **Compatible**, mais l'ajout de **`GPIO_PULLDOWN`** sécurise la broche pendant le reset du BNO055 (`82 µA` à `HIGH` vs `10 mA` `I_OH`, Table 0-1 p. 12).
- **`PC4` (`TACTIL_GPIO_EXTI4` ← `U5.4`, `TT_ha` 3,3 V uniquement) :** **`GPIO_MODE_IT_RISING`**, **`GPIO_NOPULL`** (`main.c:1288-1291`), **aucune pull externe sur `PCB_Mere`**.
  - **Risque élevé :** sur la majorité des contrôleurs tactiles SPI (XPT2046, TSC2046, etc. — *référence externe*), la sortie `T_IRQ`/`PENIRQ` est **active-bas (`FALLING`)** et fréquemment **open-drain**. En `GPIO_NOPULL`, une sortie open-drain sans pull-up sur la carte fille ne remontera jamais à `HIGH` ; si le connecteur `U5` est débranché, `PC4` flotte en mode EXTI.
  - **Action :** vérifier le schéma du module tactile branché sur `U5` ; si open-drain / actif-bas, configurer **`GPIO_MODE_IT_FALLING` + `GPIO_PULLUP`**.
- **`PG12` (`LoRa_DIO0`, EXTI12) :** voir Section 6.2 (**`GPIO_PULLDOWN`** recommandé).

### 8.3 Boutons / Entrées (`PC2_C`, `PC3_C` + doublon `PC5`)
- **`PC2_C` (`U1.28`, `JOYSTICK_GPIO_Input` ← `U7.3`) :**
  - Aucune pull-up/pull-down sur `PCB_Mere`, configurée en `GPIO_MODE_INPUT` + **`GPIO_NOPULL`** (`main.c:1275-1278`).
  - **Problème :** un bouton-poussoir de joystick est normalement un contact sec vers `GND` (ou `+3.3V`) → **entrée flottante au repos** si le module joystick externe n'intègre pas de pull-up. Activer **`GPIO_PULLUP`** (si bouton vers GND) ou `GPIO_PULLDOWN` (si vers `+3.3V`).
  - **Structure `TT_a` + interrupteur analogique (`STM32H723ZGT6.pdf`, Table 7 p. 59 ; `stm32h723xx.h:18782-18787` ; `stm32h7xx_hal.h:189-192`) :** `PC2_C` et `PC3_C` ne sont **pas tolérants 5 V** (`TT_a`) et passent par l'interrupteur analogique interne `SYSCFG->PMCR` (`PC2SO`/`PC3SO`). Par défaut au reset (`PC2SO = PC3SO = 0`), l'interrupteur est **fermé** (`SYSCFG_SWITCH_PC2_CLOSE`), permettant la lecture GPIO normale via `GPIOC`.
- **Doublon matériel `PC3_C` (`U1.29`) + `PC5` (`U1.45`) sur `ETAT-B-ON/OFF_GPIO_Input` (`U5.3`) :**
  - Dans `PCB_Mere_V1.kicad_pcb`, le net `ETAT-B-ON{slash}OFF_GPIO_Input` relie **ensemble** `U5.3`, `U1.29 (PC3_C, TT_a)` et `U1.45 (PC5, TT_ha)`.
  - Dans le firmware (`ProjetMSC.ioc:258-261`, `main.c:1275-1278`), seule `PC3_C` est initialisée (`GPIO_MODE_INPUT`, **`GPIO_NOPULL`**) ; `PC5` n'est pas configurée et reste en **mode Analog (Hi-Z, `I_leak ≤ ±250 nA`)**.
  - **Bilan :**
    1. **Pas de conflit électrique actuellement** entre `PC3_C` et `PC5`, mais **risque latent de court-circuit** si `PC5` était un jour configurée en sortie. *(Alternative propre en firmware : lire `ETAT-B-ON/OFF` sur `PC5`, vrai GPIO sans interrupteur analogique, et laisser `PC3_C` en mode Analog.)*
    2. **Absence de pull (`GPIO_NOPULL`) :** aucune résistance sur `PCB_Mere` → si la carte Fille reliée à `U5.3` ne fournit qu'un contact sec, l'entrée flotte. Activer **`GPIO_PULLUP`** (ou `GPIO_PULLDOWN` selon câblage carte Fille) sur la broche lue — en s'assurant que le signal ne dépasse jamais `3,3 V` (`TT_a`/`TT_ha`).

### 8.4 `BOOT0`, `NRST`, SWD, ADC, LED, Bonus & Broches inutilisées — VALIDÉS
- **`BOOT0` (`U1.138`) :** `R14 = 10 kΩ` vers `GND` + `C30 = 10 nF` vers `GND` + `SW2` vers `+3.3V`. Chute de tension max due à `I_leak(BOOT0) ≤ 15 µA` (`Table 49`, p. 120) = `0,15 V << V_IL(max, BOOT0) = 0,727 V` (`Table 49`, p. 119). **VALIDÉ.**
- **`NRST` (`U1.25`) :** `C7 = 100 nF` vers `GND` + `SW1` vers `GND` + `CN1.12` (ST-Link). Pull-up interne permanente `R_PU = 30..50 kΩ` (`Table 54`, p. 127). Strictement conforme à **Figure 18** (`STM32H723ZGT6.pdf`, p. 127). **VALIDÉ.**
- **Debug SWD (`PA13` SWDIO, `PA14` SWCLK, `PB3` SWO → `CN1`, `PB4` NC) :** aucune pull externe, gérées en AF0 par le reset STM32 (`Table 7`, p. 67, 69–70). **VALIDÉ.**
- **ADC1 (`PC0`, `PC1`, `PA2`) :** `GPIO_MODE_ANALOG`, `GPIO_NOPULL` (`stm32h7xx_hal_msp.c:123-131`) — aucune perturbation d'impédance ni surconsommation si capteur débranché. **VALIDÉ.**
- **LED bicolore `U8` (`A-SP1102AR6GHC-A01-2C`) :** `PD12` (`LED1_ETAT`, `OUTPUT_PP`) → `R15 = 330 Ω` → `U8.2` (`I ≈ 1,5–4,2 mA`, largement `≤ 8 mA` STM32 et `≤ 25 mA` LED, `LED bicolore.pdf`, p. 3) ; `R16 = 1 kΩ` depuis `+3.3V` → `U8.1` (`I ≈ 0,5–1,5 mA`). **VALIDÉ.**
- **Broches Bonus (`PB0`, `PB1` → `U5.2`, `U5.1`) :** `PB0` est `OUTPUT_PP` à `LOW` (`main.c:1244,1294-1298`) — vérifier que la carte Fille ne pilote pas `U5.2` en sortie. `PB1` n'est pas initialisée → reste en mode Analog (Hi-Z, sans risque).
- **40 broches `unconnected` du `STM32H723ZGT6` :** non touchées par `MX_GPIO_Init()`, donc conservées en **mode Analog** au reset (`Section 3.10`, p. 28) — conforme à la recommandation ST (p. 103).

---

## 9. Plan d'actions correctives recommandé

### Statut d'application dans `Software/ProjetMSC/ProjetMSC.ioc` (2026-12-27)

| Élément | Statut | Détail |
| :--- | :--- | :--- |
| `PD0` (`LoRa_NRST`) en `OUTPUT_OD` + `GPIO_PIN_SET` | **Déjà corrigé** | Présent dans `ProjetMSC.ioc` et `Core/Src/main.c` |
| `PF6`, `PF10`, `PA4` (`NSS` / `RST` écran & tactile) à `GPIO_PIN_SET` | **Déjà corrigé** | Présent dans `ProjetMSC.ioc` et `Core/Src/main.c` |
| `SPI1`, `SPI5`, `SPI6` en `SPI_DATASIZE_8BIT` | **Déjà corrigé** | Présent dans `ProjetMSC.ioc` et `Core/Src/main.c` |
| `I2C2` (`PF0`, `PF1`) → `GPIO_PULLUP` | **Appliqué (`.ioc`)** | Protège le bus lorsque `PCB_Fils` est débranché |
| `UART5/7/8/9_RX` (`PB12`, `PA8`, `PE0`, `PG0`) → `GPIO_PULLUP` | **Appliqué (`.ioc`)** | Évite les faux `START` si module absent / en reset |
| `IMU_M_EXTI2` (`PE2`), `LoRa_DIO0` (`PG12`) → `GPIO_PULLDOWN` | **Appliqué (`.ioc`)** | Sécurise les lignes EXTI lorsque les capteurs sont en reset |
| `TMC2209_DIAG` (`PG2`, `PE15`) → `GPIO_Input` + `GPIO_PULLDOWN` | **Appliqué (`.ioc`)** | **Conflit `EXTI2` (`PE2` vs `PG2`)** : scrutation symétrique 1 kHz dans `TIM7` au lieu d'EXTI |
| `TMC2209_INDEX` (`PD15`, `PB10`) → `GPIO_PULLDOWN` | **Appliqué (`.ioc`)** | Évite le flottement si `PCB_Pere` est absent |
| `PC4` (`TACTIL_GPIO_EXTI4`), `PC2_C` (`JOYSTICK`), `PC3_C` (`ETAT-B-ON/OFF`) | **À vérifier** | Dépend du câblage électrique des cartes externes (contacts secs / drain ouvert) |
| `SPI1/5/6_MISO` (`PG9`, `PF8`, `PA6`) | **Différé (V2)** | À traiter lors de l'activation des drivers LoRa / écran / tactile |

### A. Correctifs firmware immédiats (aucune modification PCB requise)
1. **`PD0` (`LoRa_NRST_STM_GPIO_Output`) — PRIORITÉ 1 :** passer en **`GPIO_MODE_OUTPUT_OD`**, `GPIO_NOPULL` (ou `GPIO_PULLUP`), avec niveau initial **`GPIO_PIN_SET`** dans `.ioc` / `MX_GPIO_Init()` pour libérer le LoRa du reset permanent et respecter le POR open-drain du SX1276.
2. **`PF6` (`SCREEN_SPI5_NSS`), `PA4` (`TACTIL_SPI6_NSS`), `PF10` (`SCREEN_RST`) — PRIORITÉ 1 :** initialiser à **`GPIO_PIN_SET`** dans `.ioc` / `MX_GPIO_Init()`.
3. **`PC4` (`TACTIL_GPIO_EXTI4`) — PRIORITÉ 2 :** vérifier la polarité/sortie IRQ de l'écran tactile sur `U5.4` ; si open-drain actif-bas, basculer en **`GPIO_MODE_IT_FALLING` + `GPIO_PULLUP`**.
4. **`PC2_C` (`JOYSTICK_GPIO_Input`) et `PC3_C` (`ETAT-B-ON/OFF`) — PRIORITÉ 2 :** activer **`GPIO_PULLUP`** (si contacts secs vers `GND` ; vérifier le schéma des cartes externes) et verrouiller **`PC5`** comme inutilisée/Analog (ou basculer la lecture sur `PC5` et laisser `PC3_C` en Analog).
5. **Anti-flottement des entrées périphériques — PRIORITÉ 3 :**
   - `UART5_RX` (`PB12`), `UART7_RX` (`PA8`), `UART8_RX` (`PE0`), `UART9_RX` (`PG0`) → **`GPIO_PULLUP`**.
   - `I2C2` (`PF0`, `PF1`) → **`GPIO_PULLUP`** (sûr avec `R6/R7 = 2,2 kΩ` sur `PCB_Fils` : `R_eq ≥ 2,05 kΩ`, `I_OL ≤ 1,61 mA`, et protège le bus si `PCB_Fils` est débranché).
   - `LoRa_DIO0` (`PG12`), `IMU_M_EXTI2` (`PE2`) → **`GPIO_PULLDOWN`**.
   - `SPI1_MISO` (`PG9`), `SPI5_MISO` (`PF8`), `SPI6_MISO` (`PA6`) → **`GPIO_PULLDOWN`** (ou `GPIO_PULLUP`).
   - `TMC2209` `DIAG` (`PG2`, `PE15`) et `INDEX` (`PD15`, `PB10`) → **`GPIO_PULLDOWN`** optionnel pour sécuriser le fonctionnement si `PCB_Pere` est débranché.
6. *(Hors pull-up, relevé au passage)* : corriger `SPI_DATASIZE_4BIT` → `SPI_DATASIZE_8BIT` sur `SPI1`, `SPI5`, `SPI6` (`main.c:642,690,738`).

### B. Correctifs matériels recommandés pour la révision PCB V2
1. **`PCB_Pere` (CRITIQUE) :** ajouter des **pull-ups `10 kΩ` vers `+3V3` sur `ENN`** (`U2.2` et `U7.2`) et des **pull-downs `100 kΩ` vers `GND` sur `STEP`** (`U2.16` et `U7.16`) pour garantir l'inhibition des moteurs dès la montée du `+20V` pendant le reset/flash du MCU.
2. **`PCB_Mere` :** supprimer le doublon matériel `PC5` sur le net `ETAT-B-ON/OFF_GPIO_Input` (ne conserver qu'une seule broche, idéalement `PC5` ou un GPIO `FT` plutôt que `PC3_C` `TT_a`). Optionnellement, ajouter des pull-ups `10 kΩ` sur `NSS` (`PG10`, `PF6`, `PA4`).
3. **`PCB_Fils` :** vérifier si l'alimentation par défaut **ON** de `+3V3 ENN` et `+5V ENN` via `R11`/`R12` (`10 kΩ` pull-up sur `TPS22918 ON`) est bien souhaitée ; sinon remplacer par des pull-downs `10 kΩ` vers `GND`.
4. **`PCB_Cousin` :** finaliser le routage de `U1` (`LG290P`) et `U2` (`SX1276S8S`) en respectant l'interdiction de pull-up externe sur `LG290P RESET_N` (pull-up interne `20 kΩ`, `GNSS LQ290P Quectel (Cousin).pdf`, p. 34) et la tension `3,3 V` stricte sur toutes les I/O du `LG290P`.
