# Coding Standards — Firmware STM32H7

Judgement calls reviewed during `/code-review`. Mechanical checks (C11 purity, zero `malloc`, no `%f`, `IWDG1`/`RTC` ownership, `TIM6` timebase, `.dma_buf` retention, leftover debug tags) are enforced deterministically by `Software/ProjetMSC/scripts/check_firmware.sh` (`make -C Software/ProjetMSC/tests check`).

## Bus Ownership & NVIC
- Route every control or shutdown action on a peripheral owned by another task through that task's command queue (never bypass ownership from a helper or BSP function, e.g. stopping/disabling motors via `MotionTask` before Flash erase).
- Whenever a runtime recovery routine calls a CubeMX `MX_*_Init()` function (e.g. `BSP_I2C_RecoverBus()`), explicitly restore the NVIC priorities defined in `docs/firmware-architecture.md` §3.3.

## Concurrency (Cortex-M7 32-bit)
- Protect any multi-word variable (`int64_t`, `double`, struct) shared between an ISR (`TIM1`/`TIM8`/`TIM7`) and a FreeRTOS task with a short critical section (`taskENTER_CRITICAL()`/`taskEXIT_CRITICAL()`) or a `seqlock` to prevent torn reads/writes.

## Hardware-Confirmed State Transitions
- Advance or confirm software state (`motion_axis_confirm_gear_shift`, `rtc_synced_once`, `pid_active`, FSM state) only after the underlying UART/I2C/queue transaction succeeds; cancel cleanly on failure instead of letting software and hardware diverge.

## Stepper Timers & Kinematics
- Test `STEP` ramp changes against a shadow-buffered timer model (`PSC`/`ARR` latched on Update Event), ensuring `EGR.UG` retriggering guards both `UIF == 0` and `CNT > CCR` with zero lost pulses.
- On the double-slip-ring 360°/360° mount, preserve the full `0..360°` elevation range and flipped hemisphere in mechanical transforms rather than folding angles into `[-90°, +90°]` via `asin()`.

## Safety Paths
- Every fatal trap (`HardFault`, `MemManage`, `BusFault`, `UsageFault`, `Error_Handler`, `vApplicationStackOverflowHook`, `configASSERT`) must call `BSP_EmergencyMotorCutoff()` before halting.
