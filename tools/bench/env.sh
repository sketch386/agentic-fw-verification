# Sourced by the bench scripts. Override any of these before sourcing.
BENCH_REPO="${BENCH_REPO:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)}"
BENCH_WORK="${BENCH_WORK:-${TEMP:-/tmp}/motor-bench}"
CUBEIDE_PLUGINS="${CUBEIDE_PLUGINS:-/c/ST/STM32CubeIDE_2.2.0/STM32CubeIDE/plugins}"
# Serial number of the ST-LINK on a board (tools/bench/probes.cfg): probe_serial board1|board2|<serial>|"" (empty = default board)
probe_serial() {
  local cfg="$(dirname "${BASH_SOURCE[0]}")/probes.cfg" b="${1:-${BENCH_BOARD:-}}"
  [ -z "$b" ] && b=$(sed -n 's/^default=//p' "$cfg")
  local sn=$(sed -n "s/^$b=//p" "$cfg" | head -1)
  [ -z "$sn" ] && sn=$(echo "$b" | grep -E '^[0-9A-Fa-f]{24}$')
  [ -z "$sn" ] && { echo "unknown board '$b'" >&2; return 1; }
  echo "$sn"
}
_first() { ls -d $1 2>/dev/null | head -1; }
GCC_BIN="${GCC_BIN:-$(_first "$CUBEIDE_PLUGINS/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.*/tools/bin")}"
NINJA_BIN="${NINJA_BIN:-$(_first "$CUBEIDE_PLUGINS/com.st.stm32cube.ide.mcu.externaltools.ninja.*/tools/bin")}"
CMAKE_BIN="${CMAKE_BIN:-$(_first "$CUBEIDE_PLUGINS/com.st.stm32cube.ide.mcu.externaltools.cmake.*/tools/bin")}"
PROG_BIN="${PROG_BIN:-$(_first "$CUBEIDE_PLUGINS/com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.*/tools/bin")}"
export PATH="$GCC_BIN:$NINJA_BIN:$CMAKE_BIN:$PATH"
