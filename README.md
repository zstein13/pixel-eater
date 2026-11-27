# pixel-eater

## Building (`low-power`)

The `low-power/` directory contains a Raspberry Pi Pico CMake project using the Pico SDK (`2.3.1`).

### Prerequisites

- CMake (`3.13+`)
- Ninja (or Make)
- ARM GCC toolchain (`arm-none-eabi-gcc`) & Raspberry Pi Pico SDK (installed via the VS Code Raspberry Pi Pico extension under `~/.pico-sdk/`)

### Build Variants (`B0`–`B3`)

Use `-DPOWER_BUILD=<0|1|2|3>` when configuring CMake in `low-power/`:

| Build Flag | Variant | Behavior |
|---|---|---|
| `-DPOWER_BUILD=0` | **B0 (Reference)** | Pause logic at 10 s; CPU stays awake (`tight_loop_contents`), OLED stays on |
| `-DPOWER_BUILD=1` | **B1 (Display)** | B0 + OLED off (`0xAE`) at 10 s inactivity; CPU stays awake |
| `-DPOWER_BUILD=2` | **B2 (CPU)** | B0 + CPU light sleep at 10 s and dormant at 60 s; OLED stays on |
| `-DPOWER_BUILD=3` | **B3 (Combined, default)** | OLED gating + CPU light sleep + dormant sleep |

Optional diagnostic flag (keep `0` during all power/latency measurements):

- `-DPOWER_DIAG_LOG=1`: Enables USB CDC stdio and prints the RAM `power_mgr` dwell times and transition ring buffer (`power_mgr_dump_log`) on state transitions/wake. For battery-only runs (`POWER_DIAG_LOG=0`), transition logs and dwell times remain in RAM (`pm.log[]`, `pm.dwell_us[]`, `pm.sleep_wake_count`) for SWD/GDB inspection.

### Build with CMake + Ninja

From the repository root:

```zsh
cd low-power
~/.pico-sdk/cmake/v4.3.4/bin/cmake -B build -G Ninja -DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0
~/.pico-sdk/ninja/v1.13.2/ninja -C build
```

If `cmake` and `ninja` are already on your `PATH` (e.g., inside the VS Code integrated terminal):

```zsh
cd low-power
cmake -B build -G Ninja -DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0
cmake --build build
```

### Firmware Layout (`low-power/src/`)

- `main.c`: Hardware setup, fixed-deadband joystick reading, `GP15` IRQ debouncing, dirty-flag OLED rendering, and 30 Hz superloop
- `power_mgr/`: Centralized `POWER_ACTIVE` / `POWER_IDLE` / `POWER_SLEEP` state machine, `B0`–`B3` policy flags, and RAM transition/dwell log
- `game-lib/`: Encapsulated `game_state_t` (`game.h`, `game.c`) and deterministic xorshift32 dot logic (`dots.c`)
- `ssd1306-lib/`: SSD1306 I²C OLED driver (`0xAE` / `0xAF` display power gating)

This generates `low-power/build/pixel_eater.elf` and `low-power/build/pixel_eater.uf2`.

### Flashing to the Pico

- **Using `picotool`:**
  ```zsh
  ~/.pico-sdk/picotool/2.3.1/picotool/picotool load low-power/build/pixel_eater.elf -fx
  ```
- **Using BOOTSEL mode:** Hold the `BOOTSEL` button while plugging in the Pico, then copy `low-power/build/pixel_eater.uf2` to the mounted `RPI-RP2` drive.
