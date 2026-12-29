# Microstepping adaptatif en pos_u256, scrutation DIAG à 1 kHz et modes BNO055

Les deux axes de l'Index Stellaire sont équipés de slip rings (rotation continue 360°/360°), mais les PCB V1 ne comportent pas d'encodeurs rotatifs absolus : seuls deux BNO055 (précision intrinsèque ~1–3°) et le comptage de pas des TMC2209 sont disponibles. Nous pilotons les mouvements exclusivement en `STEP/DIR` via `TIM1`/`TIM8` (`ARPE = 1`) avec une position interne universelle `int64_t pos_u256` (1/256 de pas) qui permet de changer dynamiquement le microstepping (`MRES` via UART, uniquement sous un seuil de vitesse bas avec hystérésis et couplé au seuil matériel `TPWMTHRS` StealthChop ↔ SpreadCycle) sans perdre de pas. En mode nominal (`MODE_STEP_TRACKING`), les BNO055 (lus en quaternions) fournissent l'initialisation/référence base et la détection de choc tandis que le comptage de pas assure la précision fine ; un mode bonus (`MODE_BNO_PID`) permet de compenser dynamiquement l'orientation de la base (PID fermé sur `IMU-F`, ou feedforward sur `IMU-M` seul tant que `imu_f_enabled = false`).

## Considered Options

- **Pilotage UART `VACTUAL` ou hybride `STEP/DIR` + `VACTUAL`** : écarté car plus complexe et sujet à des sauts de phase / pertes de comptage lors des transitions.
- **PID permanent sur les BNO055** : écarté comme mode nominal car le bruit et la dérive magnétique (~1–3°) empêchent d'approcher la minute d'arc.
- **Interruptions `EXTI` sur `TMC2209_DIAG` (`PG2` et `PE15`)** : impossible sur `PCB_Mere_V1` car `PG2` (`TMC2209_AZ_DIAG`) partage la ligne `EXTI2` avec `PE2` (`IMU-M_EXTI2`). Les deux broches `DIAG` restent en `GPIO_Input` + `GPIO_PULLDOWN` et sont scrutées symétriquement à 1 kHz dans `TIM7`.

## Consequences

- `intpol = 1` est activé dans les TMC2209 pour conserver une interpolation 256 micro-pas quel que soit le palier `MRES` actif.
- Le drapeau `imu_f_enabled` (persisté en Flash et modifiable à chaud) permet de valider l'ensemble du firmware sur banc tant que le bras (`PCB_Fils`) n'est pas assemblé.
- L'interface capteur d'angle reste abstraite afin d'accueillir d'éventuels encodeurs absolus (AS5600/AS5048A) sur une révision PCB V2 sans refondre `MotionTask`.
