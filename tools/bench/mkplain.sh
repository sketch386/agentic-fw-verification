#!/bin/bash
# Build the repo firmware WITHOUT test hooks (the plain master image) in $BENCH_WORK/plain; the repo is not touched.
# Result: $BENCH_WORK/plain/build/custom-motor-controller-fw.elf  (flash.sh <that elf>; pass the same path as -Elf to run_tcl.ps1: it takes the symbol addresses from -Elf, the default is the HOOK build)
set -e
. "$(dirname "${BASH_SOURCE[0]}")/env.sh"
P="$BENCH_WORK/plain"; SRC="$P/src"; mkdir -p "$SRC"
rm -rf "$SRC/Core"; cp -r "$BENCH_REPO/Core" "$SRC/Core"
cp "$BENCH_REPO/STM32G431xx_FLASH.ld" "$SRC/STM32G431xx_FLASH.ld"
for f in Drivers cmake CMakeLists.txt CMakePresets.json startup_stm32g431xx.s; do
  [ -e "$SRC/$f" ] || cp -r "$BENCH_REPO/$f" "$SRC/$f"
done
[ -f "$P/build/build.ninja" ] || cmake -S "$SRC" -B "$P/build" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake >/dev/null
cmake --build "$P/build" 2>&1 | tail -3
arm-none-eabi-objcopy -O binary "$P/build/custom-motor-controller-fw.elf" "$P/plain.bin"
echo "plain.bin $(stat -c %s "$P/plain.bin") bytes sha256 $(sha256sum "$P/plain.bin" | tr -d '\' | cut -c1-64)"
