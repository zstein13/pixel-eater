# Pixel Eater: Active, Idle, and Sleep Behavior Implementation Plan

**Source Specification:** [Zachary_Steinberg_Final_Project_Assignment.docx](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/Zachary_Steinberg_Final_Project_Assignment.docx)  
**Target Platform:** Raspberry Pi Pico (RP2040), Pico SDK `2.3.1` ([low-power/CMakeLists.txt](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/CMakeLists.txt))  
**Reference Roadmap:** [project_plan.md](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/project_plan.md)

> [!NOTE]
> **SDK `2.3.1` Discovery:** Your installed Pico SDK (`2.3.1`) includes the native **`pico_low_power`** library ([low_power.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/pico_low_power/include/pico/low_power.h)), which natively supports RP2040 light sleep, clock gating, low-leakage GPIO setup, and dormant GPIO wake (`low_power_dormant_until_gpio_pin_state`) with automatic USB/clock restoration (`runtime_init_clocks()`). You do **not** need the older external `pico-extras` `pico_sleep` library unless you choose to implement raw register/clock transitions manually.

---

## Current Codebase Snapshot & Hardware Baseline

Before changing behavior, note the existing wiring and code structure in [main.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/main.c) and [game.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/game-lib/game.h):

| Peripheral | GPIO / Pin | Current Driver / Usage | Notes for Power Management |
|---|---|---|---|
| **SSD1306 OLED (128×64)** | `GP4` (SDA), `GP5` (SCL) on `i2c0` (400 kHz) | [ssd1306.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/ssd1306-lib/ssd1306.c) (`ssd1306_poweroff` / `ssd1306_poweron` already exist) | `ssd1306_show()` transmits the full 1024-byte buffer every loop; `drawAvatar()` calls `sleep_ms(25)`. |
| **Push Button** | `GP15` (`PAUSE_BUTTON_PIN`) | Polled via `gpio_get(15)` with `gpio_pull_up` + `sleep_ms(250)` | Active-low; needs ~20 ms debounce and GPIO IRQ + dormant wake support. |
| **Analog Joystick** | `GP26` (ADC0), `GP27` (ADC1) | `adc_select_input(0)` / `(1)` in `readJoyStick()`, thresholds `< 1500` / `> 2500` | Verified on hardware: `readJoyStick()` (`ADC0`→X, `ADC1`→Y) and `1500..2500` resting deadband work properly (`game.h` macros left as-is). |
| **Onboard LED** | `GP25` (`PICO_DEFAULT_LED_PIN`) | Turned solid ON at boot | Must be turned off (or controlled consistently across `B0`–`B3`) so it does not skew sleep current. |

---

## Phase 1: Isolated Hardware Proofs (Before Full Integration)

The assignment recommends proving dormant button wake and display power control in minimal standalone tests before integrating drivers one at a time.

- [x] **Task 1.1 — Verify exact hardware & board variant**
  - Confirm the board is a standard Raspberry Pi Pico (`RP2040`, `PICO_BOARD=pico`), confirm the OLED controller (`SSD1306` vs. `SH1106`) and I²C pull-up configuration, and verify joystick ADC channels (`GP26` = ADC0, `GP27` = ADC1) against your physical wiring.
  - Confirm `PAUSE_BUTTON_PIN` (`GP15`) wiring and polarity (active-low to `GND` using internal `gpio_pull_up`).

- [x] **Task 1.2 — Prove SSD1306 display-off/on sequence**
  - Test calling `ssd1306_poweroff(&display)` (`0xAE`) and `ssd1306_poweron(&display)` (`0xAF`) from [ssd1306.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/ssd1306-lib/ssd1306.h) after drawing a scene.
  - Verify that display RAM/framebuffer contents recover cleanly after `ssd1306_poweron()` and a redraw (`ssd1306_show()`), with no I²C hangs or address NACKs.

- [ ] **Task 1.3 — Prove minimal RP2040 Dormant Mode + `GP15` wake**
  - [x] Link `pico_low_power` in [CMakeLists.txt](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/CMakeLists.txt) and integrate `low_power_dormant_until_gpio_pin_state(..., DORMANT_CLOCK_SOURCE_ROSC, NULL)` in [main.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/main.c).
  - [ ] Verify wake works **on battery power without USB connected**, without pressing `RESET`, and without reprogramming.
  - [ ] Confirm I²C and ADC continue working reliably immediately after `runtime_init_clocks()` wakes from dormant mode.

---

## Phase 2: Architecture, State Encapsulation & Build Variants

Refactor [main.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/main.c) so power management is centralized rather than scattered across `START_SCREEN`, `PAUSE`, and `GAME` `while` loops.

- [x] **Task 2.1 — Add CMake build flags for `B0`–`B3` comparison variants**
  - [x] Add `POWER_BUILD` (`0`–`3`) compile definition in [CMakeLists.txt](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/CMakeLists.txt) and link `pico_low_power`, `hardware_sync`, and `hardware_timer`.
  - [x] Gate OLED power control and CPU sleep via `POWER_USE_OLED_GATING` and `POWER_USE_CPU_SLEEP` in [power_mgr.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/power_mgr/power_mgr.h), [power_mgr.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/power_mgr/power_mgr.c), and [main.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/main.c) (`B0`–`B3` all compile cleanly).

- [x] **Task 2.2 — Separate game state into an encapsulated RAM struct**
  - [x] Move scattered globals into `game_state_t` in [game.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/game-lib/game.h) and extract game helpers (`game_state_init`, `fill_dots`, `quit_game`, `increaseScore`, `checkX`, `checkY`, `checkCollision`) into [game.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/game-lib/game.c).
  - [x] Add deterministic xorshift32 PRNG (`rng_state` in `game_state_t`, `game_next_rand()` / `getRandomDot()` in [dots.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/game-lib/dots.c)).
  - [x] Add `display_dirty` flag to gate `ssd1306_show()` calls.

- [x] **Task 2.3 — Create a dedicated `power_mgr` module**
  - [x] Define `power_state_t` (`POWER_ACTIVE`, `POWER_IDLE`, `POWER_SLEEP`) and build-policy macros in [power_mgr.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/power_mgr/power_mgr.h).
  - [x] Move threshold checks (`10 s` → `IDLE`, `60 s` → `SLEEP`), RAM dwell-time accumulators (`dwell_us[]`), `sleep_wake_count`, and transition-cause log (`log[64]`) into [power_mgr.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/power_mgr/power_mgr.c).

---

## Phase 3: Input Handling, Debounce & Joystick Calibration

Replace blocking `sleep_ms(250)` delays and raw ADC thresholds with interrupt-driven/timestamped input handling.

- [x] **Task 3.1 — Implement interrupt-driven, ~20 ms debounced button input (`GP15`)**
  - [x] Configure `GP15` GPIO interrupt (`GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE`) via `gpio_set_irq_enabled_with_callback()` in [main.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/main.c).
  - [x] Implement 20 ms `absolute_time_t` debounce (`BUTTON_DEBOUNCE_US`) inside `button_gpio_irq_callback()`.
  - [x] Track `g_button_is_down` and `g_button_irq_event` so held buttons do not spam toggles and wake presses from `IDLE`/`SLEEP` are consumed cleanly.

- [ ] **Task 3.2 — Implement joystick center calibration and noise deadband**
  - [ ] *(Optional/deferred)* Sample joystick X/Y at startup to calibrate center offsets (currently using the original fixed `1500`..`2500` resting deadband in `readJoyStick()`).
  - [x] Require movement outside the deadband (`< 1500` or `> 2500`) to count as valid input that resets `last_input_time`.
  - [x] Hardware-verify `JOYSTICK_X_PIN` (`27`) / `JOYSTICK_Y_PIN` (`26`) vs. `adc_select_input(0/1)` polarity and resting noise immunity on the physical breadboard (`readJoyStick()` `0`→X, `1`→Y mapping and `10 s` `Idle` verified working as-is).

---

## Phase 4: Implementing `ACTIVE` Mode Behavior

**Entry/Behavior:** Normal gameplay, prompt input processing, ≥ 20 Hz display updates while scene changes, wait between scheduled work.  
**Exit:** No valid input for **10 s** (±1 s) → `IDLE`.

- [x] **Task 4.1 — Replace nested blocking `while` loops with a single non-blocking main loop**
  - [x] Replace nested `while` loops and blocking `sleep_ms()` frame delays in [main.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/main.c) with `start_frame`, `pause_frame`, `play_frame` paced by `ACTIVE_FRAME_PERIOD_MS` (`33 ms` / ~30 Hz).

- [x] **Task 4.2 — Gate OLED I²C transfers with a dirty flag**
  - [x] Only call `ssd1306_show()` in `start_frame`, `pause_frame`, and `play_frame` when `display_dirty` or scene state (`pixelEater`, `dots`, `score`) actually changed.

- [x] **Task 4.3 — Wait efficiently between `ACTIVE` ticks & manage debug overhead**
  - [x] Pace active loop with `best_effort_wfe_or_timeout(next_tick)` for `B2`/`B3` and `tight_loop_contents()` for `B0`/`B1`.
  - [x] Disable USB and UART stdio (`0`) in [CMakeLists.txt](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/CMakeLists.txt) and keep onboard LED `GP25` OFF after display discovery consistently across `B0`–`B3`.
  - [x] Reset `last_input_time` on valid joystick/button input and transition to `IDLE` at `10 s`.

---

## Phase 5: Implementing `IDLE` Mode Behavior

**Entry/Behavior:** Pause gameplay, preserve session in RAM, stop animation, turn OLED off by command (`B1`/`B3`), light CPU sleep between periodic input checks (`B2`/`B3`).  
**Exit:** Valid joystick movement or debounced button → `ACTIVE`; **60 s total inactivity** (from last valid input, i.e., 50 s after `IDLE` entry) → `SLEEP`.

- [x] **Task 5.1 — Implement `IDLE` entry actions**
  - [x] Freeze session in RAM (`if (game->screen_state == PLAY) game->screen_state = PAUSE;`), halt simulation/redraw ticks, turn OLED off via `ssd1306_poweroff()` for `B1`/`B3` only, and log transition/cause/dwell time in `pm->log[]`.

- [x] **Task 5.2 — Implement light CPU sleep with periodic joystick polling (`B2`/`B3`)**
  - [x] Sleep CPU for `40 ms` via `low_power_sleep_for_ms(40, NULL, false)` for `B2`/`B3` (or `sleep_ms(40)` for `B0`/`B1`) and check button IRQ event + calibrated joystick on wakeup.

- [ ] **Task 5.3 — Implement `IDLE` → `ACTIVE` exit & `IDLE` → `SLEEP` threshold**
  - [x] Restore OLED (`ssd1306_poweron` + `ssd1306_show` for `B1`/`B3`), reset `last_input_time`, and return to `ACTIVE` on input; transition to `SLEEP` at `60 s` for `B2`/`B3` only.
  - [ ] Hardware-verify wake-from-Idle consistency across `B0`–`B3` (`IDLE` entry at `10 s` and joystick wake verified on `B3`).

---

## Phase 6: Implementing `SLEEP` Mode & Wake Restoration

**Entry/Behavior:** Documented hardware sleep/dormant mode (`B2`/`B3`), OLED off (`B3`), stop joystick sampling, unnecessary timers, and debug output, preserve session in RAM.  
**Exit:** Existing button (`GP15`) wakes device; restore clocks, drivers, display, and paused session within **≤ 500 ms** (including debounce).

- [ ] **Task 6.1 — Implement pre-sleep peripheral & race-condition shutdown**
  - [x] Stop `clk_adc` (via `pico_low_power`), disable USB/UART stdio (`POWER_DIAG_LOG=0`), keep `GP25` LED OFF, gate OLED power-off (`B3` off, `B2` on), wait for `GP15` release if held, and guard the sleep-entry race window directly on transition + `save_and_disable_interrupts()` check in `power_mgr_step()` / `power_mgr_enter_dormant()`.
  - [x] Pre-dormant low-leakage pin setup: call `low_power_set_pins_low_leakage_exclude_mask(LOW_LEAKAGE_EXCLUDE_MASK)` before dormant sleep and restore I²C/ADC/LED/IRQ in `wake_restore_peripherals()` (pending hardware sleep-current verification).

- [ ] **Task 6.2 — Enter RP2040 Dormant Mode**
  - [x] Enter Dormant mode via `low_power_dormant_until_gpio_pin_state(GP15, false, false, DORMANT_CLOCK_SOURCE_ROSC, NULL)` in [power_mgr.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/power_mgr/power_mgr.c).
  - [ ] Hardware-verify `edge = false` (low level) vs. `edge = true` (falling edge) on battery power and confirm SRAM session state survives Dormant mode cleanly (`GP15` wakeup from `SLEEP` verified; confirm battery-only without USB).

- [ ] **Task 6.3 — Implement post-wake clock, driver, and display restoration**
  - [x] Let `pico_low_power` run `runtime_init_clocks()`, run `wake_restore_peripherals()` (re-init ADC, 400 kHz I²C + pins, LED OFF, and `GP15` GPIO IRQ), debounce `20 ms` + consume wake press, restore OLED (`ssd1306_poweron` + single clean `render_screen_frame()` redraw in `main.c`), reset `last_input_time`, and log wake transition (plus optional `-DPOWER_DIAG_LOG=1` RAM telemetry dump).
  - [ ] Hardware-verify wake latency ≤ 500 ms on battery power.

---

## Phase 7: Behavioral Verification & Acceptance Testing (Experiments A & C)

- [ ] **Task 7.1 — Add GPIO timing markers & optional input-replay hooks**
  - Dedicate a spare GPIO pin as a timing marker for Experiment C:
    - **Wake latency (target ≤ 500 ms incl. debounce):** Assert marker HIGH inside the wake path / button IRQ handler; pull LOW immediately after `ssd1306_show()` finishes transmitting the restored frame over I²C.
    - **Input response latency (target ≤ 100 ms):** Assert marker HIGH when joystick/button threshold triggers in `ACTIVE` or `IDLE`; pull LOW after `ssd1306_show()` completes.
  - [x] Add a compile-time/runtime deterministic input-replay hook for Experiment B (`-DPOWER_REPLAY_MODE=1` in [replay.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/replay/replay.h) / [replay.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/replay/replay.c): `0–120 s` active, `120–480 s` idle/sleep with injection disabled, `480–600 s` physical button wake + wake-anchored active replay).

- [ ] **Task 7.2 — Execute Experiment A edge-case & endurance tests**
  - Verify `10 s ± 1 s` `ACTIVE` → `IDLE` transition and `60 s ± 1 s` (from last valid input) `IDLE` → `SLEEP` transition.
  - Test centered joystick noise immunity during `IDLE` (must not falsely reset inactivity timer).
  - Test held `GP15` button past the 60 s mark (must not rapidly wake/sleep loop).
  - Test input arriving right at the 60 s `SLEEP` entry boundary.
  - Confirm wake button press is consumed (no unintended menu selection or pause toggle).
  - Run **30 consecutive Sleep/Wake cycles** on battery power without USB: verify score, avatar position, dots, and OLED recover cleanly every cycle with zero hangs or corruption.
  - Run **10 physical Off/On cycles** using the mechanical battery switch: verify clean boot and zero I²C bus lockups.

---

## Relevant Pico SDK (`2.3.1`) & Hardware Documentation Links

### Official Raspberry Pi Pico SDK Documentation (Online)
- **Pico-series C/C++ SDK Overview:** [Raspberry Pi C/C++ SDK Documentation](https://www.raspberrypi.com/documentation/microcontrollers/c_sdk.html)
- **High-Level APIs (`pico_low_power`, `pico_time`, `pico_stdio_usb`):** [Pico SDK High-Level APIs](https://www.raspberrypi.com/documentation/pico-sdk/high_level.html)
- **Hardware APIs (`hardware_clocks`, `hardware_gpio`, `hardware_adc`, `hardware_i2c`, `hardware_sync`, `hardware_timer`, `hardware_xosc`, `hardware_rosc`, `hardware_pll`):** [Pico SDK Hardware APIs](https://www.raspberrypi.com/documentation/pico-sdk/hardware.html)
- **Official Low-Power Examples (`low_power_sleep_gpio`, `low_power_sleep_timer`, `low_power_dormant_gpio`):** [raspberrypi/pico-examples](https://github.com/raspberrypi/pico-examples)
- **Legacy `pico_sleep` Reference (for context on older RP2040 tutorials):** [raspberrypi/pico-extras](https://github.com/raspberrypi/pico-extras)

### RP2040 & Raspberry Pi Pico Datasheets
- **RP2040 Datasheet** (Clocks, Dormant mode `DORMANT` registers, GPIO dormant wake, ADC, power consumption): [rp2040-datasheet.pdf](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf)
- **Raspberry Pi Pico Datasheet** (Board schematic, `VSYS` input, RT6150B buck-boost regulator, `3V3_EN`, `GP25` LED, pinout): [pico-datasheet.pdf](https://datasheets.raspberrypi.com/pico/pico-datasheet.pdf)

### Local Pico SDK `2.3.1` Headers (Installed on Your Machine)
Click directly to inspect exact function signatures, parameters, and doc comments for your installed SDK version:
- **Low-Power Sleep & Dormant API (`pico_low_power`):** [low_power.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/pico_low_power/include/pico/low_power.h) & implementation [low_power.c](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/pico_low_power/low_power.c)
- **Time, Timestamps & Alarms (`pico_time`):** [time.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/common/pico_time/include/pico/time.h)
- **Low-Level Hardware Timer (`hardware_timer`):** [timer.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/hardware_timer/include/hardware/timer.h)
- **Processor Sleep Instructions `__wfi()` / `__wfe()` & Interrupt Masking (`hardware_sync`):** [sync.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/hardware_sync/include/hardware/sync.h)
- **Clocks & Sleep Clock Gating (`hardware_clocks`):** [clocks.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/hardware_clocks/include/hardware/clocks.h)
- **GPIO Interrupts & Dormant Wake (`hardware_gpio`):** [gpio.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/hardware_gpio/include/hardware/gpio.h)
- **ADC Control (`hardware_adc`):** [adc.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/hardware_adc/include/hardware/adc.h)
- **I²C Bus Control (`hardware_i2c`):** [i2c.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/hardware_i2c/include/hardware/i2c.h)
- **Crystal & Ring Oscillators / PLLs (`hardware_xosc`, `hardware_rosc`, `hardware_pll`):** [xosc.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/hardware_xosc/include/hardware/xosc.h), [rosc.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/hardware_rosc/include/hardware/rosc.h), [pll.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/hardware_pll/include/hardware/pll.h)
- **USB Stdio Init/Deinit (`pico_stdio_usb`):** [stdio_usb.h](file:///Users/zsteinberg/.pico-sdk/sdk/2.3.1/src/rp2_common/pico_stdio_usb/include/pico/stdio_usb.h)
