## Agent skills

### Issue tracker

Issues and specs are tracked as local markdown files under `.scratch/<feature>/`. See `docs/agents/issue-tracker.md`.

### Triage labels

Uses the five default triage labels (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### Domain docs

Single-context layout (`GLOSSARY.md` and `docs/adr/` at the repo root). See `docs/agents/domain.md`.

## Firmware STM32

- Architecture & design decisions: read `docs/firmware-architecture.md` and `docs/adr/0001..0003` before changing tasks, buses, timers, or protocols.
- Judgement-call rules for review: `CODING_STANDARDS.md`.
- Automated checks (run before committing firmware): `make -C Software/ProjetMSC/tests check` (runs unit tests + C11 purity, zero-`malloc`, no-`%f`, `IWDG1`/`RTC` ownership, `TIM6` timebase, and `.dma_buf` guards).
- STM32H7 Debug build (outside sandbox): `cmake --build Software/ProjetMSC/build/Debug` (toolchain `/opt/st/stm32cubeclt_1.23.0/GNU-tools-for-STM32/bin`). Delete `Software/ProjetMSC/build/Debug/ProjetMSC.elf` after editing `STM32H723xG_flash.ld` so Ninja relinks.
- CubeMX isolation: keep `Software/ProjetMSC/Core/` limited to generated code and `USER CODE` blocks; place application code under `Software/ProjetMSC/App/`.
- Bench UART9 snapshot: `bash Software/ProjetMSC/scripts/bench_snapshot.sh /dev/ttyUSB0 115200`.
