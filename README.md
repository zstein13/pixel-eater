# pixel-eater

## Building (`low-power`)

The `low-power/` directory contains a Raspberry Pi Pico CMake project using the Pico SDK (`2.3.1`).

### Prerequisites

- CMake (`3.13+`)
- Ninja (or Make)
- ARM GCC toolchain (`arm-none-eabi-gcc`) & Raspberry Pi Pico SDK (installed via the VS Code Raspberry Pi Pico extension under `~/.pico-sdk/`)

### Build with CMake + Ninja

From the repository root:

```zsh
cd low-power
~/.pico-sdk/cmake/v4.3.4/bin/cmake -B build -G Ninja
~/.pico-sdk/ninja/v1.13.2/ninja -C build
```

If `cmake` and `ninja` are already on your `PATH` (e.g., inside the VS Code integrated terminal):

```zsh
cd low-power
cmake -B build -G Ninja
cmake --build build
```

This generates `low-power/build/pixel_eater.elf` and `low-power/build/pixel_eater.uf2`.

### Flashing to the Pico

- **Using `picotool`:**
  ```zsh
  ~/.pico-sdk/picotool/2.3.1/picotool/picotool load low-power/build/pixel_eater.elf -fx
  ```
- **Using BOOTSEL mode:** Hold the `BOOTSEL` button while plugging in the Pico, then copy `low-power/build/pixel_eater.uf2` to the mounted `RPI-RP2` drive.
