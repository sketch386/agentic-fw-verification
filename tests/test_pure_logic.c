/*
 * test_pure_logic.c
 *
 * Host-executable characterization tests for the pure-logic rules added/touched across two
 * independent verification passes: 2026-09-12 SW-001..SW-014 (see docs/software_issues.md), and
 * the 2026-09-12 follow-up pass covering findings A-I plus the HAL_ADC_Stop defect (SW-015..
 * SW-022). These mirror the algorithmic rules from the real firmware source as small,
 * HAL-independent standalone functions -- they do NOT link against or exercise the actual firmware
 * object code (arm-none-eabi output cannot run natively on this Windows host without an emulator,
 * and no host C compiler other than MSVC's cl.exe was available in this environment). Treat these
 * as characterization tests of the extracted rules, not integration tests of the linked firmware
 * -- full behavior is only verifiable on real hardware or with a HAL-mocking framework this repo
 * does not have.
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

/* --- Mirrors foc_controller.c's wraparound-safe unsigned dt subtraction, CORRECTED domain: the
 * production code (as5600.c/motor_hal.c/foc_controller.c) subtracts two RAW cycle counts FIRST,
 * then converts the resulting delta to seconds -- NOT the other way around. See independent
 * verification finding B/SW-017 for the real regression this replaced (the previous version of
 * this file, and the previous production code, both modeled/used a PRE-DIVIDED microsecond value,
 * which wraps at floor(2^32/clock_mhz) instead of 2^32 -- this test now models the corrected
 * domain, and includes a case reproducing the old bug directly so the fix's necessity is
 * demonstrated, not just asserted. --- */
static float computeDtSecondsFromCycles(uint32_t sample_cycles, uint32_t prev_cycles,
                                         float clock_hz) {
  uint32_t elapsed_cycles = sample_cycles - prev_cycles;   /* subtract FIRST, raw cycle domain */
  return (float)elapsed_cycles / clock_hz;
}

static void test_dt_wraparound(void) {
  const float CLOCK_HZ = 160000000.f;   /* this board's actual SystemCoreClock, 160MHz */

  /* Ordinary forward progress, no wraparound: 200us at 160MHz = 32000 cycles. */
  float dt = computeDtSecondsFromCycles(1032000U, 1000000U, CLOCK_HZ);
  CHECK(fabsf(dt - 0.0002f) < 1e-6f, "dt (cycles): ordinary forward delta (200us) computed correctly");

  /* Wraparound case: prev_cycles close to UINT32_MAX, sample_cycles wrapped to a small value.
   * Unsigned subtraction is correct modulo 2^32 regardless of which side of the wrap either value
   * falls on, as long as the TRUE elapsed time is much smaller than the wrap period (~26.8s at
   * 160MHz) -- true here (200us). This is the CORRECT domain: DWT->CYCCNT itself is a native
   * 32-bit hardware counter that wraps at exactly 2^32. */
  uint32_t prev_cycles = 0xFFFFFFFFU - 31999U;   /* 32000 cycles before wraparound */
  uint32_t sample_cycles = 0U;                    /* wrapped to exactly 0 */
  dt = computeDtSecondsFromCycles(sample_cycles, prev_cycles, CLOCK_HZ);
  CHECK(fabsf(dt - 0.0002f) < 1e-6f,
        "dt (cycles): wraparound-safe delta (200us across the true 2^32 cycle wrap) computed correctly");

  /* *** Bug-reproduction case (independent verification finding B/SW-017) ***: demonstrates the
   * OLD, INCORRECT approach -- pre-dividing each absolute cycle count into microseconds BEFORE
   * subtracting -- produces a wildly wrong delta when the true (undivided) 2^32 wrap falls between
   * two samples, even though the microsecond-domain values themselves look like an ordinary
   * "prev near max, sample near 0" wraparound. At 160MHz, floor(2^32/160) = 26,843,545 -- NOT
   * 2^32 -- so subtracting two such pre-divided values with plain unsigned arithmetic assumes the
   * wrong modulus. */
  uint32_t prev_us_predivided = 26843545U - 99U;   /* ~100us before the PRE-DIVIDED value's own wrap */
  uint32_t sample_us_predivided = 100U;             /* wrapped (of the pre-divided counter, not 2^32) */
  uint32_t buggy_delta_us = sample_us_predivided - prev_us_predivided;   /* the OLD, buggy computation */
  float buggy_dt = (float)buggy_delta_us * 0.000001f;
  /* The true elapsed time was ~199us (99 + 100), but naive unsigned subtraction of two
   * pre-divided values -- which do NOT wrap at 2^32 -- produces an enormous false delta instead
   * (many minutes), demonstrating exactly why SW-017 required switching to raw-cycle subtraction. */
  CHECK(buggy_dt > 1.0f,
        "dt (cycles): BUG REPRODUCTION -- divide-then-subtract on pre-divided values produces a "
        "false multi-second+ delta instead of the true ~199us, confirming SW-017 was a real defect");
}

/* --- Mirrors motor_hal.c's MotorHAL_isSampleFresh() -- independent verification finding C/SW-018.
 * --- */
static uint8_t isSampleFresh(uint32_t sample_cycles, uint32_t now_cycles, uint32_t max_age_cycles) {
  uint32_t age_cycles = now_cycles - sample_cycles;
  return (age_cycles <= max_age_cycles) ? 1U : 0U;
}

static void test_sample_freshness(void) {
  const uint32_t MAX_AGE = 1600000U;   /* 10ms at 160MHz, matching ENCODER_MAX_SAMPLE_AGE_MS */

  CHECK(isSampleFresh(1000000U, 1000000U, MAX_AGE) == 1U,
        "sample freshness: zero age (just sampled) is fresh");
  CHECK(isSampleFresh(1000000U, 1000000U + MAX_AGE, MAX_AGE) == 1U,
        "sample freshness: exactly at the max-age boundary is still fresh");
  CHECK(isSampleFresh(1000000U, 1000000U + MAX_AGE + 1U, MAX_AGE) == 0U,
        "sample freshness: one cycle past the max-age boundary is stale");
  /* Wrap-safe: sample taken just before a 2^32 wrap, "now" just after it. */
  uint32_t sample_cycles = 0xFFFFFFFFU - 99U;
  uint32_t now_cycles = 100U;   /* 200 cycles later, wrapped */
  CHECK(isSampleFresh(sample_cycles, now_cycles, MAX_AGE) == 1U,
        "sample freshness: wrap-safe across the true 2^32 cycle wrap");
}

/* --- Mirrors current_sense.c's CurrentSense_calibrateOffset() ADC-rail structural rejection --
 * independent verification finding F/SW-021. --- */
static uint8_t isAdcSampleValid(int32_t sample) {
  return (sample > 0 && sample < 4095) ? 1U : 0U;
}

static void test_current_offset_rail_check(void) {
  CHECK(isAdcSampleValid(2050) == 1U, "ADC rail check: typical mid-range sample accepted");
  CHECK(isAdcSampleValid(0) == 0U, "ADC rail check: low rail (0) rejected");
  CHECK(isAdcSampleValid(4095) == 0U, "ADC rail check: high rail (4095) rejected");
  CHECK(isAdcSampleValid(1) == 1U, "ADC rail check: just above low rail accepted");
  CHECK(isAdcSampleValid(4094) == 1U, "ADC rail check: just below high rail accepted");
}

/* --- Mirrors foc_controller.c's runCalibrationSequence() calibration_valid rollback-on-save-
 * failure -- independent verification finding E/SW-020 (reverses this session's earlier "no
 * change needed" disposition on the same question -- see docs/software_issues.md SW-020). --- */
static uint8_t computeCalibrationValidAfterSave(uint8_t prior_calibration_valid, uint8_t save_ok) {
  /* Mirrors: ConfigStore_setCalibrationValid(1U); if (!save_ok) { restore prior }; */
  return save_ok ? 1U : prior_calibration_valid;
}

static void test_calibration_valid_rollback(void) {
  CHECK(computeCalibrationValidAfterSave(0U, 1U) == 1U,
        "calibration_valid rollback: never-calibrated unit, save succeeds -> valid");
  CHECK(computeCalibrationValidAfterSave(0U, 0U) == 0U,
        "calibration_valid rollback: never-calibrated unit, save FAILS -> stays invalid (not left true)");
  CHECK(computeCalibrationValidAfterSave(1U, 1U) == 1U,
        "calibration_valid rollback: already-calibrated unit, re-cal save succeeds -> stays valid");
  CHECK(computeCalibrationValidAfterSave(1U, 0U) == 1U,
        "calibration_valid rollback: already-calibrated unit, re-cal save FAILS -> restores prior (still valid)");
}

/* --- Mirrors foc_controller.c's runCalibrationSequence() explicit quality metrics -- independent
 * verification finding G. Values only, no threshold asserted (none is invented in production). */
static float computeResultantMagnitude(float sum_cos, float sum_sin, uint32_t sample_count) {
  return sqrtf(sum_cos * sum_cos + sum_sin * sum_sin) / (float)sample_count;
}

static void test_calibration_quality_metrics(void) {
  /* Perfectly coherent: every sample's (cos,sin) points the same direction -- magnitude 1.0. */
  CHECK(fabsf(computeResultantMagnitude(256.f, 0.f, 256U) - 1.0f) < 1e-6f,
        "calibration quality: perfectly coherent samples -> normalized magnitude 1.0");
  /* Fully degenerate: exact-zero vector -- magnitude 0.0 (already rejected outright elsewhere;
   * this just confirms the metric itself computes sanely at the boundary). */
  CHECK(fabsf(computeResultantMagnitude(0.f, 0.f, 256U) - 0.0f) < 1e-6f,
        "calibration quality: degenerate zero vector -> normalized magnitude 0.0");
}

int main(void) {
  test_watchdog_clamp();
  test_current_limit_bound();
  test_readiness_gate();
  test_calibration_degeneracy();
  test_dt_wraparound();
  test_sample_freshness();
  test_current_offset_rail_check();
  test_calibration_valid_rollback();
  test_calibration_quality_metrics();

  printf("\n%s: %d failure(s)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
  return g_failures == 0 ? 0 : 1;
}
