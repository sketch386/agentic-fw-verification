#!/bin/bash
# Flash an elf (default: the hook build) with STM32CubeProgrammer, connect under reset, verify. Usage: flash.sh [elf] [board1|board2|<serial>]
# The board defaults to BENCH_BOARD or the default in probes.cfg (board 2): two ST-LINKs are connected, so the probe is always chosen by serial number.
. "$(dirname "${BASH_SOURCE[0]}")/env.sh"
ELF="${1:-$BENCH_WORK/build/custom-motor-controller-fw.elf}"
SN=$(probe_serial "${2:-}") || exit 1
echo "flashing probe $SN"
"$PROG_BIN/STM32_Programmer_CLI.exe" -c port=SWD sn=$SN mode=UR -w "$ELF" -v -rst 2>&1 | grep -E "verified|Error|error|reset"
