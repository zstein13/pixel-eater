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
| **Analog Joystick** | `GP26` (ADC0), `GP27` (ADC1) | `adc_select_input(0)` / `(1)` in `readJoyStick()`, thresholds `< 1500` / `> 2500` | Note: [game.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/game-lib/game.h) defines `JOYSTICK_X_PIN 27` (`ADC1`) and `JOYSTICK_Y_PIN 26` (`ADC0`), while `readJoyStick()` reads channel `0` for `x` and `1` for `y`—verify wiring vs. ADC channel mapping. |
| **Onboard LED** | `GP25` (`PICO_DEFAULT_LED_PIN`) | Turned solid ON at boot | Must be turned off (or controlled consistently across `B0`–`B3`) so it does not skew sleep current. |

---

## Phase 1: Isolated Hardware Proofs (Before Full Integration)

The assignment recommends proving dormant button wake and display power control in minimal standalone tests before integrating drivers one at a time.

- [ ] **Task 1.1 — Verify exact hardware & board variant**
  - Confirm the board is a standard Raspberry Pi Pico (`RP2040`, `PICO_BOARD=pico`), confirm the OLED controller (`SSD1306` vs. `SH1106`) and I²C pull-up configuration, and verify joystick ADC channels (`GP26` = ADC0, `GP27` = ADC1) against your physical wiring.
  - Confirm `PAUSE_BUTTON_PIN` (`GP15`) wiring and polarity (active-low to `GND` using internal `gpio_pull_up`).

- [ ] **Task 1.2 — Prove SSD1306 display-off/on sequence**
  - Test calling `ssd1306_poweroff(&display)` (`0xAE`) and `ssd1306_poweron(&display)` (`0xAF`) from [ssd1306.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/ssd1306-lib/ssd1306.h) after drawing a scene.
  - Verify that display RAM/framebuffer contents recover cleanly after `ssd1306_poweron()` and a redraw (`ssd1306_show()`), with no I²C hangs or address NACKs.

- [ ] **Task 1.3 — Prove minimal RP2040 Dormant Mode + `GP15` wake**
  - Create a small standalone test target (or temporary proof) linking `pico_low_power` in [CMakeLists.txt](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/CMakeLists.txt).
  - Test `low_power_dormant_until_gpio_pin_state()` on `GP15` using falling-edge/low-level detection and `DORMANT_CLOCK_SOURCE_ROSC` (lowest power on RP2040, since GPIO dormant wake does not require a clock).
  - Verify wake works **on battery power without USB connected**, without pressing `RESET`, and without reprogramming.
  - Inspect how `pico_low_power` restores clocks (`runtime_init_clocks()`) and check whether I²C and ADC continue working immediately after waking.

---

## Phase 2: Architecture, State Encapsulation & Build Variants

Refactor [main.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/main.c) so power management is centralized rather than scattered across `START_SCREEN`, `PAUSE`, and `GAME` `while` loops.

- [ ] **Task 2.1 — Add CMake build flags for `B0`–`B3` comparison variants**
  - Add compile definitions in [CMakeLists.txt](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/CMakeLists.txt) (e.g., `-DPOWER_BUILD=0|1|2|3` or separate feature flags for display gating and CPU sleep) and link `pico_low_power`, `hardware_sync`, and `hardware_timer`.
  - Ensure all four variants share identical game logic, timing base, random seed, scene layout, compiler optimization, and pause thresholds:
    - **`B0` (Reference):** Same game tick, pause-at-10s behavior, and input trace; CPU stays awake, OLED stays on.
    - **`B1` (Display):** `B0` + OLED command off (`0xAE`) at 10 s inactivity; CPU stays awake.
    - **`B2` (CPU):** `B0` + CPU light sleep (`Idle`) at 10 s and dormant `Sleep` at 60 s; OLED remains on; stop nonessential sampling in `Sleep`.
    - **`B3` (Combined):** Full power policy (display control + CPU light sleep + dormant `Sleep` + peripheral/timer/stdio cleanup).

- [ ] **Task 2.2 — Separate game state into an encapsulated RAM struct**
  - Move scattered globals (`START_SCREEN`, `GAME`, `PAUSE`, `continue_game`, `SCORE`, `x`, `y`, `dots[10]`) into a single `game_state_t` struct in [game.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/game-lib/game.h) / `game.c`.
  - Include deterministic PRNG state or seed tracking (so `rand()` / `srand()` in [dots.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/game-lib/dots.c) behaves reproducibly across runs and survives Idle/Sleep).
  - Add a "display dirty" flag so `ssd1306_show()` only runs when pixels actually change.

- [ ] **Task 2.3 — Create a dedicated `power_mgr` module**
  - Define explicit states: `POWER_ACTIVE`, `POWER_IDLE`, `POWER_SLEEP` (note: physical `OFF` is the external mechanical switch, not a software state).
  - Store the last valid activity timestamp (`absolute_time_t`), current state entry timestamp, cumulative dwell time per state, and transition-cause log in RAM so they can be inspected/logged for Experiment A & B.
  - Keep all threshold checks (`10 s` → `IDLE`, `60 s` from **last valid input** → `SLEEP`) inside `power_mgr`.

---

## Phase 3: Input Handling, Debounce & Joystick Calibration

Replace blocking `sleep_ms(250)` delays and raw ADC thresholds with interrupt-driven/timestamped input handling.

- [ ] **Task 3.1 — Implement interrupt-driven, ~20 ms debounced button input (`GP15`)**
  - Configure a GPIO interrupt on `GP15` using `gpio_set_irq_enabled_with_callback()` (falling and/or rising edge).
  - Implement a ~20 ms debounce filter using `absolute_time_t` / `time_us_64()` (or a one-shot alarm) instead of `sleep_ms(250)`.
  - Track button events cleanly (`pressed_event`, `is_held`) so:
    1. A held button does not spam toggle events.
    2. A wake press from `SLEEP` can be explicitly **consumed** without also triggering `START_SCREEN` start or `GAME` pause.

- [ ] **Task 3.2 — Implement joystick center calibration and noise deadband**
  - Sample joystick X/Y (`ADC0`/`ADC1`) at startup (while centered) to establish calibrated center offsets rather than hardcoding `1500` / `2500`.
  - Measure resting ADC noise and define a deliberate movement deadband around the calibrated center.
  - Require movement outside the deadband (and not just ADC jitter) to count as a **valid input** that resets the inactivity timer.
  - Fix or confirm the `JOYSTICK_X_PIN` / `JOYSTICK_Y_PIN` vs. `adc_select_input(0/1)` mapping in [main.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/main.c) and [game.h](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/game-lib/game.h).

---

## Phase 4: Implementing `ACTIVE` Mode Behavior

**Entry/Behavior:** Normal gameplay, prompt input processing, ≥ 20 Hz display updates while scene changes, wait between scheduled work.  
**Exit:** No valid input for **10 s** (±1 s) → `IDLE`.

- [ ] **Task 4.1 — Replace nested blocking `while` loops with a single non-blocking main loop**
  - Replace the three blocking loops (`while (START_SCREEN)`, `while (PAUSE)`, `while (GAME)`) and all `sleep_ms(25)` / `sleep_ms(50)` / `sleep_ms(250)` calls in [main.c](file:///Users/zsteinberg/UMD/ENPM818L/pixel-eater/low-power/src/main.c) with a single superloop driven by `absolute_time_t` timestamps.
  - Set a consistent game-update and display-refresh tick period ≤ 50 ms (≥ 20 updates/s, e.g., 33 ms / 30 Hz or 40 ms / 25 Hz) so gameplay responsiveness meets the **≤ 100 ms** input-to-visible-response requirement.

- [ ] **Task 4.2 — Gate OLED I²C transfers with a dirty flag**
  - Only call `ssd1306_show()` when the avatar position, dot positions, score, or screen state (`START_SCREEN` / `PAUSE` / `GAME`) has changed since the last frame.
  - Keep the OLED buffer up to date without re-transmitting identical static frames (especially on `START_SCREEN`, `PAUSE`, or stationary `GAME`).

- [ ] **Task 4.3 — Wait efficiently between `ACTIVE` ticks & manage debug overhead**
  - Between scheduled frame ticks, replace busy-wait polling with light waiting (e.g., `best_effort_wfe_or_timeout()` or `__wfi()` woken by the frame timer alarm or button IRQ, gated by build flag `B2`/`B3` vs. `B0`/`B1`).
  - Ensure `PICO_DEFAULT_LED_PIN` (`GP25`) and `printf` / USB stdio debug output are disabled or kept strictly consistent across `B0`–`B3` during power measurements.
  - On each valid joystick movement or debounced button event, update `last_valid_input_time`. When `now - last_valid_input_time >= 10 s`, trigger the transition to `IDLE`.

---

## Phase 5: Implementing `IDLE` Mode Behavior

**Entry/Behavior:** Pause gameplay, preserve session in RAM, stop animation, turn OLED off by command (`B1`/`B3`), light CPU sleep between periodic input checks (`B2`/`B3`).  
**Exit:** Valid joystick movement or debounced button → `ACTIVE`; **60 s total inactivity** (from last valid input, i.e., 50 s after `IDLE` entry) → `SLEEP`.

- [ ] **Task 5.1 — Implement `IDLE` entry actions**
  - Freeze game simulation state in RAM (score, avatar `x`/`y`, dot positions/directions, screen mode, RNG state).
  - Stop game-tick animation updates so no dot movement or frame redraws run during `IDLE`.
  - For builds `B1` and `B3`, turn off the OLED panel via `ssd1306_poweroff(&display)` (SSD1306 command `0xAE`). For `B0` and `B2`, leave the OLED on (preserving the exact frozen scene).
  - Log `IDLE` entry timestamp and transition cause in RAM.

- [ ] **Task 5.2 — Implement light CPU sleep with periodic joystick polling (`B2`/`B3`)**
  - Because the analog joystick (`GP26`/`GP27`) cannot generate digital wake interrupts when moved slightly off-center, wake periodically on a timer (e.g., every 40–50 ms to stay well under the **≤ 100 ms** input-to-visible-response target) while sleeping the CPU in between.
  - Use `low_power_sleep_for_ms()` / `low_power_sleep_until_default_timer()` with `exclusive = false` (or `clock_gate_sleep_en()` + `__wfi()`) so either the periodic timer alarm **or** the `GP15` GPIO interrupt wakes the CPU immediately.
  - On each wakeup, check button state and sample the joystick ADC against the calibrated deadband; return to light sleep if no deliberate input occurred.
  - For `B0` and `B1`, keep the CPU awake while polling at the same cadence.

- [ ] **Task 5.3 — Implement `IDLE` → `ACTIVE` exit & `IDLE` → `SLEEP` threshold**
  - **Exit to `ACTIVE`:** On deliberate joystick movement or debounced button press:
    - Turn OLED back on via `ssd1306_poweron(&display)` (`0xAF`) for `B1`/`B3` and trigger a frame redraw (`ssd1306_show()`).
    - Reset the game-update time base (`last_tick_time = get_absolute_time()`) so `IDLE` duration does not cause a simulation jump.
    - Verify whether the wake-from-Idle button press should resume gameplay cleanly or open/toggle pause consistently across `B0`–`B3`.
  - **Transition to `SLEEP`:** When `now - last_valid_input_time >= 60 s` (in `B2`/`B3`), transition to `SLEEP`. (In `B0`/`B1`, remain in paused/idle state since CPU deep sleep is disabled.)

---

## Phase 6: Implementing `SLEEP` Mode & Wake Restoration

**Entry/Behavior:** Documented hardware sleep/dormant mode (`B2`/`B3`), OLED off (`B3`), stop joystick sampling, unnecessary timers, and debug output, preserve session in RAM.  
**Exit:** Existing button (`GP15`) wakes device; restore clocks, drivers, display, and paused session within **≤ 500 ms** (including debounce).

- [ ] **Task 6.1 — Implement pre-sleep peripheral & race-condition shutdown**
  - Disable/stop ADC conversions (`adc_run(false)` and/or `clock_stop(clk_adc)`—handled during dormant setup by `pico_low_power`, plus ensure no active ADC sampling occurs before entry).
  - Cancel all active `pico_time` alarms / `repeating_timer`s (game tick timer, periodic Idle check timer) so no pending timer interrupts remain.
  - Flush/disable diagnostic output (`stdio_flush()`, `stdio_usb_deinit()` if enabled; `pico_low_power` handles USB deinit/reinit automatically) and ensure onboard LED `GP25` is OFF.
  - For `B3`, confirm `ssd1306_poweroff(&display)` (`0xAE`) has been sent before clocks/I²C are suspended. (For `B2`, leave OLED powered on per baseline comparison rules.)
  - **Coordinate sleep-entry race window:** Disable interrupts (`save_and_disable_interrupts()`) and perform one final check of `GP15` and any pending input flags right before committing to dormant mode so an input arriving during the transition cannot be lost.
  - **Handle held button at Sleep entry:** If `GP15` is currently held low when the 60 s timer expires, either wait for release (or use falling-edge wake rather than low-level wake, or require release before arming dormant wake) so the MCU does not immediately wake-loop.
  - **Optional low-leakage pin audit:** Review `low_power_set_pins_low_leakage_exclude_mask()`, making sure you **exclude** `GP15` (wake button), `GP4`/`GP5` (I²C with external pull-ups—avoid fighting pull-ups or back-powering the OLED), and verify how `GP26`/`GP27` behave with the joystick resistor divider so you don't create extra leakage.

- [ ] **Task 6.2 — Enter RP2040 Dormant Mode**
  - Put the RP2040 into Dormant mode until `GP15` button event using `low_power_dormant_until_gpio_pin_state()` (with `DORMANT_CLOCK_SOURCE_ROSC` for lowest current).
  - Confirm `edge = true, high = false` (falling edge on `GP15` press) vs. `edge = false, high = false` (low level) behavior on your hardware—falling edge avoids immediate re-wake if the button is held, while level-low requires waiting for release first.
  - Verify all session state (`game_state_t` and `power_mgr` logs) stays intact in SRAM across Dormant mode.

- [ ] **Task 6.3 — Implement post-wake clock, driver, and display restoration**
  - Upon wake from Dormant mode:
    1. **Clocks & USB:** Let `pico_low_power` run `rosc_restart()`, `runtime_init_clocks()`, and USB re-init (or call `runtime_init_clocks()` manually if using raw `hardware_xosc`/`hardware_clocks`).
    2. **GPIO & Interrupts:** Clear/acknowledge the dormant IRQ (`gpio_acknowledge_irq()`), disable dormant IRQ (`gpio_set_dormant_irq_enabled(..., false)`), and restore normal runtime `GP15` GPIO IRQ callback.
    3. **Peripherals:** Re-verify or re-initialize `i2c_init(i2c_default, 400 * 1000)` on `GP4`/`GP5` and `adc_init()` / `adc_gpio_init()` on `GP26`/`GP27` (especially because `pico_low_power` stops `clk_adc` before dormant).
    4. **Debounce & Consume Wake Press:** Perform ~20 ms button debounce on `GP15` and mark the wake press as **consumed** so it does **not** trigger an unintended gameplay action (e.g., starting from `START_SCREEN`, pausing `GAME`, or selecting `Continue`/`Quit` on `PAUSE`).
    5. **OLED & Scene Restore:** For `B3`, send `ssd1306_poweron(&display)` (`0xAF`) and call `ssd1306_show(&display)` to redraw the preserved session.
    6. **Time Base Reset:** Reset `last_valid_input_time`, `last_tick_time`, and `power_mgr` state timers to `get_absolute_time()` (while recording Sleep duration in RAM) so the simulation does not fast-forward and `Idle`/`Sleep` timers start fresh.

---

## Phase 7: Behavioral Verification & Acceptance Testing (Experiments A & C)

- [ ] **Task 7.1 — Add GPIO timing markers & optional input-replay hooks**
  - Dedicate a spare GPIO pin as a timing marker for Experiment C:
    - **Wake latency (target ≤ 500 ms incl. debounce):** Assert marker HIGH inside the wake path / button IRQ handler; pull LOW immediately after `ssd1306_show()` finishes transmitting the restored frame over I²C.
    - **Input response latency (target ≤ 100 ms):** Assert marker HIGH when joystick/button threshold triggers in `ACTIVE` or `IDLE`; pull LOW after `ssd1306_show()` completes.
  - Add a compile-time/runtime deterministic input-replay hook for Experiment B (`0–120 s` active, `120–480 s` idle/sleep with injection disabled, `480–600 s` physical button wake + active replay).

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
