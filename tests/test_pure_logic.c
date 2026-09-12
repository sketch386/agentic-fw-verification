/*
 * test_pure_logic.c
 *
 * Host-executable characterization tests for the pure-logic rules added/touched by the 2026-09-12
 * independent verification pass (SW-001 through SW-014, see docs/software_issues.md). These
 * mirror the algorithmic rules from the real firmware source as small, HAL-independent standalone
 * functions -- they do NOT link against or exercise the actual firmware object code (arm-none-eabi
 * output cannot run natively on this Windows host without an emulator, and no host C compiler
 * other than MSVC's cl.exe was available in this environment). Treat these as characterization
 * tests of the extracted rules, not integration tests of the linked firmware -- full behavior is
 * only verifiable on real hardware or with a HAL-mocking framework this repo does not have.
 *
 * Build & run (from the repository root, with MSVC's cl.exe on PATH):
 *   cl /nologo /W4 /std:c11 tests\test_pure_logic.c /Fe:tests\test_pure_logic.exe
 *   tests\test_pure_logic.exe
 */

#include <stdio.h>
#include <stdint.h>
#include <math.h>

static int g_failures = 0;

#define CHECK(cond, msg) \
  do { \
    if (!(cond)) { \
      printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); \
      g_failures++; \
    } else { \
      printf("pass: %s\n", msg); \
    } \
  } while (0)

/* --- Mirrors mode_state_machine.c's clampWatchdogTimeoutMs() -- independent verification finding
 * #12, and unchanged by this pass, but exercised here since SW-008's deferred design references
 * the same error-word conventions. --- */
#define WATCHDOG_TIMEOUT_MIN_MS 10U
#define WATCHDOG_TIMEOUT_MAX_MS 60000U
static uint32_t clampWatchdogTimeoutMs(uint32_t timeout_ms) {
  if (timeout_ms < WATCHDOG_TIMEOUT_MIN_MS) { return WATCHDOG_TIMEOUT_MIN_MS; }
  if (timeout_ms > WATCHDOG_TIMEOUT_MAX_MS) { return WATCHDOG_TIMEOUT_MAX_MS; }
  return timeout_ms;
}

static void test_watchdog_clamp(void) {
  CHECK(clampWatchdogTimeoutMs(0) == WATCHDOG_TIMEOUT_MIN_MS, "watchdog clamp: 0 -> floor");
  CHECK(clampWatchdogTimeoutMs(5) == WATCHDOG_TIMEOUT_MIN_MS, "watchdog clamp: below floor -> floor");
  CHECK(clampWatchdogTimeoutMs(10) == 10U, "watchdog clamp: floor itself unchanged");
  CHECK(clampWatchdogTimeoutMs(1000) == 1000U, "watchdog clamp: typical value unchanged");
  CHECK(clampWatchdogTimeoutMs(60000) == 60000U, "watchdog clamp: ceiling itself unchanged");
  CHECK(clampWatchdogTimeoutMs(70000) == WATCHDOG_TIMEOUT_MAX_MS, "watchdog clamp: above ceiling -> ceiling");
  CHECK(clampWatchdogTimeoutMs(0xFFFFFFFFU) == WATCHDOG_TIMEOUT_MAX_MS, "watchdog clamp: max uint32 -> ceiling");
}

/* --- Mirrors config_store.c's isConfigDataValid()'s new SW-011 current-limit structural bound. --- */
static uint8_t isCurrentLimitStructurallyValid(uint32_t current_limit_placeholder_mA) {
  if (current_limit_placeholder_mA == 0U || current_limit_placeholder_mA > 100000U) {
    return 0U;
  }
  return 1U;
}

static void test_current_limit_bound(void) {
  CHECK(isCurrentLimitStructurallyValid(0) == 0U, "current-limit bound: 0 rejected");
  CHECK(isCurrentLimitStructurallyValid(1) == 1U, "current-limit bound: 1mA accepted");
  CHECK(isCurrentLimitStructurallyValid(5000) == 1U, "current-limit bound: default 5000mA accepted");
  CHECK(isCurrentLimitStructurallyValid(100000) == 1U, "current-limit bound: ceiling itself accepted");
  CHECK(isCurrentLimitStructurallyValid(100001) == 0U, "current-limit bound: just above ceiling rejected");
  CHECK(isCurrentLimitStructurallyValid(0xFFFFFFFFU) == 0U, "current-limit bound: max uint32 rejected");
}

/* --- Mirrors mode_state_machine.c's SW-001 readiness-gate boolean combination. --- */
static uint8_t isReadyForClosedLoopMode(uint8_t calibration_valid, uint8_t encoder_healthy,
                                         uint8_t current_offsets_valid) {
  return (calibration_valid && encoder_healthy && current_offsets_valid) ? 1U : 0U;
}

static void test_readiness_gate(void) {
  CHECK(isReadyForClosedLoopMode(1, 1, 1) == 1U, "readiness: all three true -> ready");
  CHECK(isReadyForClosedLoopMode(0, 1, 1) == 0U, "readiness: calibration_valid false -> not ready");
  CHECK(isReadyForClosedLoopMode(1, 0, 1) == 0U, "readiness: encoder unhealthy -> not ready");
  /* This is the exact SW-001 regression case: a persisted calibration from a prior boot with a
   * healthy encoder, but current offsets never (re-)established this session. */
  CHECK(isReadyForClosedLoopMode(1, 1, 0) == 0U,
        "readiness: SW-001 case (persisted-calibrated, healthy encoder, stale current offsets) -> not ready");
  CHECK(isReadyForClosedLoopMode(0, 0, 0) == 0U, "readiness: all false -> not ready");
}

/* --- Mirrors foc_controller.c's SW-012 circular-mean degeneracy/liveness checks. --- */
static uint8_t isCalibrationResultDegenerate(float sum_cos, float sum_sin, float theta_min,
                                              float theta_max) {
  if (sum_cos == 0.f && sum_sin == 0.f) { return 1U; }
  if (theta_min == theta_max) { return 1U; }
  return 0U;
}

static uint8_t isFluxOffsetFinite(float candidate) {
  return isfinite(candidate) ? 1U : 0U;
}

static void test_calibration_degeneracy(void) {
  CHECK(isCalibrationResultDegenerate(10.f, 5.f, 0.f, 6.28f) == 0U,
        "calibration degeneracy: healthy sweep (nonzero vector, moving encoder) accepted");
  CHECK(isCalibrationResultDegenerate(0.f, 0.f, 0.f, 6.28f) == 1U,
        "calibration degeneracy: exact-zero resultant vector rejected");
  CHECK(isCalibrationResultDegenerate(10.f, 5.f, 1.57f, 1.57f) == 1U,
        "calibration degeneracy: stuck encoder (theta_min == theta_max) rejected");

  /* volatile zero prevents the compiler from constant-folding (and erroring on) a literal 0.f/0.f
   * or 1.f/0.f divide-by-zero at compile time -- these must be genuine runtime NaN/Inf values. */
  volatile float zero = 0.f;
  float nan_val = zero / zero;
  float inf_val = 1.f / zero;
  CHECK(isFluxOffsetFinite(1.23f) == 1U, "flux offset finiteness: ordinary value accepted");
  CHECK(isFluxOffsetFinite(nan_val) == 0U, "flux offset finiteness: NaN rejected");
  CHECK(isFluxOffsetFinite(inf_val) == 0U, "flux offset finiteness: Inf rejected");
}

/* --- Mirrors foc_controller.c's wraparound-safe unsigned dt subtraction (used for both the old
 * millisecond timebase and the new SW-005 microsecond DWT timebase -- same math, different
 * units/wrap period). --- */
static float computeDtSeconds(uint32_t sample_tick, uint32_t prev_tick, float units_per_second) {
  return (float)(sample_tick - prev_tick) / units_per_second;
}

static void test_dt_wraparound(void) {
  /* Ordinary forward progress, no wraparound. */
  float dt = computeDtSeconds(1000200U, 1000000U, 1000000.f);
  CHECK(fabsf(dt - 0.0002f) < 1e-6f, "dt: ordinary forward delta (200us) computed correctly");

  /* Wraparound case: prev_tick close to UINT32_MAX, sample_tick wrapped to a small value. Unsigned
   * subtraction (sample_tick - prev_tick) is correct modulo 2^32 regardless of which side of the
   * wrap either value falls on, as long as the TRUE elapsed time is much smaller than the wrap
   * period (true here: ~200us vs. a ~26.8s DWT wrap or ~49.7-day HAL_GetTick() wrap). */
  uint32_t prev_tick = 0xFFFFFFFFU - 99U;   /* 100 units before wraparound */
  uint32_t sample_tick = 100U;              /* 100 units after wraparound */
  dt = computeDtSeconds(sample_tick, prev_tick, 1000000.f);
  CHECK(fabsf(dt - 0.0002f) < 1e-6f, "dt: wraparound-safe delta (200us across a 2^32 wrap) computed correctly");
}

int main(void) {
  test_watchdog_clamp();
  test_current_limit_bound();
  test_readiness_gate();
  test_calibration_degeneracy();
  test_dt_wraparound();

  printf("\n%s: %d failure(s)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
  return g_failures == 0 ? 0 : 1;
}
