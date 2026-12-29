# NDJSON sur UART7, frontière astro Chebyshev/SGP4 et resynchro RTC au cold boot

Pour garantir l'autonomie hors-ligne de 48 h (étoiles, Soleil, Lune, planètes, ISS) et faciliter la mise au point conjointe STM32/ESP32 sans dépendance `malloc`, nous retenons un protocole **NDJSON tramé avec checksum (`{...}*XX\n`)** sur `UART7`, reçu par DMA circulaire + `IDLE` et parsé par `jsmn` (zéro heap). Le serveur envoie des cibles unifiées (`azalt`, `radec`, polynômes **Chebyshev** 48–72 h pour Soleil/Lune/planètes, **TLE** pour satellites) tandis que le STM32 exécute localement les conversions `RA/Dec → Az/Alt` et un propagateur **SGP4** en C (`double` sur FPU M7) dès la V1. Puisque `VBAT = +3,3V` sans pile bouton ni supercondensateur sur `PCB_Mere_V1`, le `RTC` interne (LSE 32,768 kHz) démarre systématiquement avec `time_valid = false` au cold boot : les cibles astronomiques sont rejetées (`ERR_NO_TIME_SYNC`) jusqu'à resynchro par le GNSS (`UART5`) ou en repli par l'ESP32 (`UART7`).

## Considered Options

- **Protocole binaire COBS/CRC16** : techniquement plus compact, mais écarté au profit de NDJSON pour accélérer le debug et l'intégration entre équipes STM32 et ESP32 (la robustesse étant assurée par DMA+IDLE, `jsmn` statique et le checksum `*XX`).
- **Éphémérides analytiques complètes embarquées (VSOP87/ELP2000)** : écartées car beaucoup plus lourdes en code/validation que des polynômes Chebyshev pré-calculés par Skyfield côté serveur pour 48–72 h.
- **Autoriser le suivi astronomique avant resynchro RTC** : écarté car le `RTC` perd son heure à chaque coupure d'alimentation.

## Consequences

- La dernière position GNSS, les offsets de calibration BNO055 et la configuration capteurs/PID sont persistés avec version et CRC32 dans le dernier secteur Flash (`0x080E0000`, `128 Ko`), écrit uniquement sur changement explicite.
- Les modules `App/astro/` et `App/proto/` restent en C pur sans dépendance HAL/FreeRTOS afin d'être validés par des tests unitaires natifs Linux (`gcc`) sous `tests/`.
