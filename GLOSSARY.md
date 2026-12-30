# Index Stellaire

Two-axis astronomical pointer controlled by an STM32H723ZGT6 firmware (`Software/ProjetMSC/`), paired with an ESP32-C3 gateway and a Django web application (`Application/`).

## Language

### Hardware Boards & Sensors

**PCB_Mere_V1**:
Main control board hosting the STM32H723ZGT6, power rails, GNSS receiver (`UART5`), ESP32-C3 link (`UART7`), debug console (`UART9`), and **IMU-M** (`I2C1`).
_Avoid_: Mother board, main PCB

**PCB_Pere_V1**:
Power driver board hosting the two TMC2209 stepper drivers (`USART1`/`TIM8` azimuth, `USART3`/`TIM1` elevation), `120 mΩ` sense resistors, and the shared `10 MHz` TCXO.
_Avoid_: Driver shield, stepper board

**PCB_Fils**:
Arm-mounted sensor board connected over `I2C2`, carrying **IMU-F** and the `MCP23008` GPIO expander controlling the **Embout** power rails.
_Avoid_: Daughter board, arm PCB

**IMU-M**:
Base BNO055 inertial sensor on `I2C1` measuring the 3D orientation of **PCB_Mere_V1** relative to Earth.
_Avoid_: Base IMU, master gyro

**IMU-F**:
Arm BNO055 inertial sensor on **PCB_Fils** (`I2C2`) measuring pointing orientation; disabled when the arm is not assembled.
_Avoid_: Child IMU, tip sensor

**Embout**:
Interchangeable pointing attachment powered through the `+3.3V`/`+5V` rails switched by `MCP23008` on **PCB_Fils**.
_Avoid_: Tip module, accessory head

### Motion & TMC2209

**pos_u256**:
Signed 64-bit internal axis position expressed in `1/256` full steps (`±32` per pulse at `1/8`, `±4` at `1/64`), invariant across adaptive microstepping changes.
_Avoid_: Step count, ticks

**FINE / FAST**:
The two discrete microstepping gears (`1/64` for slow tracking and final settling, `1/8` for high-speed slews) switched only below the velocity guard with aligned **pos_u256**.
_Avoid_: Low/high gear, microstep mode

**Mode AUTO / SILENT / SPREAD**:
TMC2209 chopper strategy: `AUTO` switches StealthChop to SpreadCycle at `TPWMTHRS` with **FINE / FAST** microstepping; `SILENT` forces StealthChop (`TPWMTHRS = 0`) locked in **FINE** (`1/64`); `SPREAD` forces SpreadCycle.
_Avoid_: Quiet mode, stealth mode

**goto**:
Absolute pointing command taking the shortest path modulo `360°` across the full `0..360°` range on both slip-ring axes.
_Avoid_: Move to, slew command

**move**:
Relative displacement command in degrees without modulo-`360°` wrapping (e.g. `move 360 0 silent` executes one exact revolution).
_Avoid_: Jog, step test

**DIAG**:
Active-HIGH fault pin on each TMC2209 (`PG2` azimuth, `PE15` elevation), polled symmetrically at 1 kHz in `TIM7` because `PE2` occupies `EXTI2`.
_Avoid_: Fault IRQ, stall pin

**ENN**:
Active-LOW enable pin on each TMC2209 (`HIGH` = power stage cut off, `LOW` = energized).
_Avoid_: Enable pin, motor power

### Control & Time

**STEP_TRACKING**:
Nominal open-loop pointing mode driven by exact **pos_u256** pulse counting, with **IMU-F** reserved for shock/drift guarding when mounted.
_Avoid_: Open loop, step mode

**BNO_PID**:
Dynamic compensation mode running a 50 Hz closed-loop PID on **IMU-F** (or real-time feedforward on **IMU-M** when **IMU-F** is disabled).
_Avoid_: PID mode, closed loop

**Cold Boot RTC**:
Boot state where `time_valid` is `false` because `VBAT = +3.3V` lacks battery/supercapacitor backup, allowing local `AZALT` moves while gating astronomical targets until GNSS or ESP32 time sync.
_Avoid_: Invalid clock, unsynced boot
