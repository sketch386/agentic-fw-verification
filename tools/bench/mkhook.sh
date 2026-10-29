#!/bin/bash
# Build the repo firmware plus the scratch test hooks (tools/bench/hookpatch.py) in $BENCH_WORK. The repo is not touched.
# Result: $BENCH_WORK/build/custom-motor-controller-fw.elf
set -e
. "$(dirname "${BASH_SOURCE[0]}")/env.sh"
SRC="$BENCH_WORK/src"; mkdir -p "$BENCH_WORK"
rm -rf "$SRC/Core"; mkdir -p "$SRC"
cp -r "$BENCH_REPO/Core" "$SRC/Core"
cp "$BENCH_REPO/STM32G431xx_FLASH.ld" "$SRC/STM32G431xx_FLASH.ld"
for f in Drivers cmake CMakeLists.txt CMakePresets.json startup_stm32g431xx.s; do
  [ -e "$SRC/$f" ] || cp -r "$BENCH_REPO/$f" "$SRC/$f"
done
python "$BENCH_REPO/tools/bench/hookpatch.py" "$SRC/Core/Src/main.c" "$SRC/Core/Src/foc_controller.c" \
  "$SRC/Core/Src/mode_state_machine.c" "$SRC/Core/Src/config_store.c" "$SRC/Core/Src/as5600.c" "$SRC/Core/Src/motor_hal.c" "$SRC/Core/Src/can_dispatch.c"
[ -f "$BENCH_WORK/build/build.ninja" ] || cmake -S "$SRC" -B "$BENCH_WORK/build" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake
cmake --build "$BENCH_WORK/build" 2>&1 | tail -4
