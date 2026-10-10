#!/bin/bash
# Flash an elf (default: the hook build) with STM32CubeProgrammer, connect under reset, verify.
. "$(dirname "${BASH_SOURCE[0]}")/env.sh"
ELF="${1:-$BENCH_WORK/build/custom-motor-controller-fw.elf}"
"$PROG_BIN/STM32_Programmer_CLI.exe" -c port=SWD mode=UR -w "$ELF" -v -rst 2>&1 | grep -E "verified|Error|error|reset"
