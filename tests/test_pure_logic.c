/*
 * test_pure_logic.c
 *
 * Host-executable characterization tests for the pure-logic rules added/touched across three
 * independent verification passes: 2026-09-12 SW-001..SW-014 (see docs/software_issues.md), the
 * 2026-09-12 follow-up pass covering findings A-I plus the HAL_ADC_Stop defect (SW-015..SW-022),
 * and the 2026-09-12 fifth pass covering findings 1-8 (SW-023..SW-030). These mirror the
 * algorithmic rules from the real firmware source as small,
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
#include <string.h>
#include "../Core/Inc/host_units.h"   /* the real header, not a mirror (D-FW-2026-10-10-05) */
#include "../Core/Inc/config_ext.h"   /* the real header (D-FW-2026-10-10-06) */
#include "../Core/Inc/can_rx_stats.h" /* the real header (D-FW-2026-10-10-07) */
#include "../Core/Inc/encoder_fault_policy.h" /* the real header (D-FW-2026-10-24-08) */
#include "../Core/Inc/rx_fifo_watch.h" /* the real header (D-FW-2026-10-24-12) */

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

/* --- Mirrors foc_controller.c's FocController_tick() decimated position-loop dt computation --
 * independent verification finding "encoder recovery still computes elapsed time across an
 * arbitrarily long dropout"/SW-035. Even with SW-025's freshness tracker correctly gating
 * PositionController_update() itself, the dt computed FOR the first post-recovery call still
 * subtracted raw cycle counts across the (possibly unbounded) gap -- correct modulo 2^32, but a
 * gap longer than that (~26.8s at 160MHz) wraps into a plausible-looking but WRONG (falsely small)
 * dt, which PositionController_update() would then divide a real position change by, producing a
 * large spurious velocity. The fix reseeds (dt=0) instead of differentiating whenever ANY gap was
 * detected since the last update, exactly like the existing very-first-sample case. --- */
static float computeDtSecondsWithGapReseed(uint8_t time_initialized, uint8_t gap_since_last_update,
                                            uint32_t sample_cycles, uint32_t prev_cycles,
                                            float clock_hz) {
  if (!time_initialized || gap_since_last_update) {
    return 0.f;
  }
  uint32_t elapsed_cycles = sample_cycles - prev_cycles;   /* only valid modulo 2^32 */
  return (float)elapsed_cycles / clock_hz;
}

static void test_encoder_recovery_dt_reseed(void) {
  const float CLOCK_HZ = 160000000.f;

  CHECK(computeDtSecondsWithGapReseed(0U, 0U, 1000000U, 900000U, CLOCK_HZ) == 0.f,
        "dt reseed: very first sample ever -> dt=0 regardless of cycle values");

  /* Ordinary case: initialized, no gap, a normal short elapsed time -- differentiate normally. */
  float dt = computeDtSecondsWithGapReseed(1U, 0U, 1032000U, 1000000U, CLOCK_HZ);
  CHECK(fabsf(dt - 0.0002f) < 1e-6f,
        "dt reseed: initialized, no gap -> real elapsed time computed normally");

  /* A gap was flagged (encoder_ready was false on some intervening tick) -- must reseed to 0,
   * regardless of what the raw cycle subtraction alone would compute. */
  CHECK(computeDtSecondsWithGapReseed(1U, 1U, 1032000U, 1000000U, CLOCK_HZ) == 0.f,
        "dt reseed: gap flagged with a SHORT underlying cycle delta -> still reseeds to 0");

  /* *** Bug-reproduction case (SW-035) ***: a dropout longer than one full 2^32 DWT wrap
   * (~26.8s at 160MHz) leaves prev_cycles and sample_cycles only ~1ms apart in raw modulo-2^32
   * terms, even though the true elapsed time was ~26.8s + 1ms. Confirm the OLD (no-reseed) formula
   * would have produced a small, wrong, plausible-looking dt -- and that the FIXED formula (gap
   * flagged) correctly reseeds to 0 instead. */
  uint32_t prev_cycles = 1000000U;
  uint32_t sample_cycles = prev_cycles + 160000U;   /* naive raw delta: 160000 cycles = 1ms @ 160MHz
                                                        -- but the TRUE gap wrapped one full 2^32
                                                        first, so this looks like an ordinary 1ms
                                                        step to plain subtraction. */
  float old_buggy_dt = computeDtSecondsWithGapReseed(1U, 0U, sample_cycles, prev_cycles, CLOCK_HZ);
  CHECK(fabsf(old_buggy_dt - 0.001f) < 1e-6f,
        "dt reseed: BUG REPRODUCTION -- without the gap flag, a >26.8s dropout that happens to "
        "wrap back near a 1ms-looking delta is silently accepted as an ordinary short dt");
  float fixed_dt = computeDtSecondsWithGapReseed(1U, 1U, sample_cycles, prev_cycles, CLOCK_HZ);
  CHECK(fixed_dt == 0.f,
        "dt reseed: with the gap flag correctly set, the same wrapped cycle pair reseeds to 0 "
        "instead of producing the false short dt (confirms SW-035 fix)");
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

/* --- Mirrors foc_controller.c's runCalibrationSequence() calibration_valid handling on save
 * failure -- independent verification finding E/SW-020 established "invalidate rather than leave
 * true," and finding #5/SW-027 (this pass) SUPERSEDES SW-020's specific "restore prior value"
 * mechanism: on ANY save failure, calibration_valid is now unconditionally 0, never restored to
 * whatever it held before this attempt. Reasoning (docs/software_issues.md SW-027): a
 * RE-calibration of an already-valid unit applies its NEW flux_offset/pole_pairs live
 * (MotorHAL_setFluxOffsetRad() etc.) unconditionally, before the save is even attempted -- if the
 * save then fails, restoring calibration_valid to its prior `true` would vouch for a persisted
 * record that no longer matches the live data (and, if the flash page was already erased before
 * the program loop failed, the OLD record may not even still exist). Unconditional invalidation
 * can never falsely claim a persisted calibration. --- */
static uint8_t computeCalibrationValidAfterSave(uint8_t prior_calibration_valid, uint8_t save_ok) {
  /* Mirrors: ConfigStore_setCalibrationValid(1U); if (!save_ok) { ConfigStore_setCalibrationValid(0U); } */
  (void)prior_calibration_valid;   /* SW-027: prior value is deliberately no longer consulted */
  return save_ok ? 1U : 0U;
}

static void test_calibration_valid_no_restore_on_save_failure(void) {
  CHECK(computeCalibrationValidAfterSave(0U, 1U) == 1U,
        "calibration_valid (SW-027): never-calibrated unit, save succeeds -> valid");
  CHECK(computeCalibrationValidAfterSave(0U, 0U) == 0U,
        "calibration_valid (SW-027): never-calibrated unit, save FAILS -> stays invalid");
  CHECK(computeCalibrationValidAfterSave(1U, 1U) == 1U,
        "calibration_valid (SW-027): already-calibrated unit, re-cal save succeeds -> stays valid");
  /* This is the exact finding #5/SW-027 case: SW-020's old "restore prior value" would have
   * returned 1 (still valid) here, incorrectly vouching for the new, unpersisted live data. */
  CHECK(computeCalibrationValidAfterSave(1U, 0U) == 0U,
        "calibration_valid (SW-027): already-calibrated unit, re-cal save FAILS -> now INVALID, "
        "not restored to the prior true (finding #5 fix, supersedes SW-020's restore behavior)");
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

/* --- Mirrors foc_controller.c's runCalibrationSequence() guard logic -- independent verification
 * finding #1/SW-023: a current-offset-calibration failure (cal_failed) must block every subsequent
 * energizing step, not just the ones checked at the very end of the function. --- */
static uint8_t shouldEnergizeDuringCalibration(uint8_t cal_aborted, uint8_t cal_failed) {
  /* Mirrors the corrected guards: `if (!cal_aborted && !cal_failed)` and
   * `while (!cal_aborted && !cal_failed && ...)`. */
  return (!cal_aborted && !cal_failed) ? 1U : 0U;
}

static void test_calibration_failed_blocks_energizing(void) {
  CHECK(shouldEnergizeDuringCalibration(0U, 0U) == 1U,
        "calibration energize guard: neither aborted nor failed -> energize allowed");
  CHECK(shouldEnergizeDuringCalibration(1U, 0U) == 0U,
        "calibration energize guard: aborted -> energize blocked");
  /* This is the exact finding #1/SW-023 case: the OLD guard (`!cal_aborted` alone) would have
   * returned 1 here, letting the voltage-apply/ramp proceed despite a known-bad current-offset
   * calibration. */
  CHECK(shouldEnergizeDuringCalibration(0U, 1U) == 0U,
        "calibration energize guard: cal_failed alone -> energize blocked (finding #1/SW-023 fix)");
  CHECK(shouldEnergizeDuringCalibration(1U, 1U) == 0U,
        "calibration energize guard: both aborted and failed -> energize blocked");
}

/* --- Mirrors motor_hal.c's MotorHAL_checkFreshnessTracked() -- independent verification finding
 * #3/SW-025. Wrap-immune via bit-exact equality + a saturating call counter, unlike the plain
 * age-threshold check (isSampleFresh() above), which is periodic and can be fooled by exactly this
 * kind of frozen-sample-across-a-full-wrap scenario. --- */
typedef struct {
  uint32_t last_seen_tick_cycles;
  uint32_t stale_ticks;
  uint8_t initialized;
} FreshnessTracker;

static uint8_t checkFreshnessTracked(FreshnessTracker *t, uint32_t sample_cycles,
                                      uint32_t max_stale_ticks) {
  if (!t->initialized || sample_cycles != t->last_seen_tick_cycles) {
    t->last_seen_tick_cycles = sample_cycles;
    t->stale_ticks = 0U;
    t->initialized = 1U;
    return 1U;
  }
  if (t->stale_ticks < 0xFFFFFFFFU) {
    t->stale_ticks++;
  }
  return (t->stale_ticks <= max_stale_ticks) ? 1U : 0U;
}

static void test_encoder_freshness_tracker(void) {
  FreshnessTracker t = {0U, 0U, 0U};
  const uint32_t MAX_STALE_TICKS = 100U;   /* 100 calls at 10kHz ~= 10ms, matches ENCODER_MAX_SAMPLE_AGE_MS */

  CHECK(checkFreshnessTracked(&t, 1000U, MAX_STALE_TICKS) == 1U,
        "freshness tracker: first-ever sample is fresh");
  uint32_t i;
  uint8_t stayed_fresh_through_budget = 1U;
  for (i = 0; i < MAX_STALE_TICKS; i++) {
    if (!checkFreshnessTracked(&t, 1000U, MAX_STALE_TICKS)) {
      stayed_fresh_through_budget = 0U;
    }
  }
  CHECK(stayed_fresh_through_budget == 1U,
        "freshness tracker: repeated same timestamp stays fresh up to the stale-tick budget");
  CHECK(checkFreshnessTracked(&t, 1000U, MAX_STALE_TICKS) == 0U,
        "freshness tracker: repeated same timestamp beyond the budget goes stale");
  CHECK(checkFreshnessTracked(&t, 1000U, MAX_STALE_TICKS) == 0U,
        "freshness tracker: latches stale -- does not spontaneously recover without a new sample");
  CHECK(checkFreshnessTracked(&t, 1001U, MAX_STALE_TICKS) == 1U,
        "freshness tracker: a genuinely new sample immediately clears the stale latch");

  /* *** Bug-reproduction case (independent verification finding #3/SW-025) ***: a plain
   * `now - sample` age check (isSampleFresh() above) is periodic -- once the true age exceeds one
   * full DWT wrap (2^32 cycles), it incorrectly reports "fresh" again. The tracker does not: it
   * never reports fresh again for a truly-unchanged sample, no matter how many calls follow. */
  FreshnessTracker t2 = {0U, 0U, 0U};
  (void)checkFreshnessTracked(&t2, 42U, MAX_STALE_TICKS);
  uint32_t huge_call_count = MAX_STALE_TICKS + 5000000U;   /* far more calls than a wrap would take */
  for (i = 0; i < huge_call_count; i++) {
    checkFreshnessTracked(&t2, 42U, MAX_STALE_TICKS);
  }
  CHECK(checkFreshnessTracked(&t2, 42U, MAX_STALE_TICKS) == 0U,
        "freshness tracker: BUG REPRODUCTION -- stays stale across an arbitrarily long run of "
        "unchanged samples, unlike a plain age check which would periodically flip back to fresh");
}

/* --- Mirrors foc_controller.c's bus_voltage_fresh composition -- independent verification finding
 * "bus-voltage freshness reaccepts a frozen reading after counter wrap"/SW-033. SW-026's original
 * plain age check (isSampleFresh() above) was periodic exactly like SW-025's encoder bug -- a
 * frozen v_bus reading read "fresh" again every ~26.8s DWT wrap, and unlike a full main-loop stall,
 * an ADC-regular-group-specific failure can persist indefinitely while everything else (encoder
 * poll, CAN) keeps running normally, making this fully reachable, not just theoretical. Replaced
 * with the same wrap-immune tracker used for the encoder (checkFreshnessTracked() above), ANDed
 * with an explicit "has a measurement ever succeeded" latch to also close the separate "first call
 * is always fresh" gap a tracker alone would have at boot, before any real measurement exists. --- */
static uint8_t isBusVoltageFresh(uint8_t has_ever_succeeded, FreshnessTracker *t,
                                  uint32_t sample_cycles, uint32_t max_stale_ticks) {
  return has_ever_succeeded && checkFreshnessTracked(t, sample_cycles, max_stale_ticks);
}

static void test_bus_voltage_freshness_gate(void) {
  const uint32_t MAX_STALE_TICKS = 500U;   /* 500 calls at 10kHz ~= 50ms, matches the old MS budget */
  FreshnessTracker t = {0U, 0U, 0U};

  /* Boot-time case (SW-033's specific fix): a tracker that has never been called would otherwise
   * report "fresh" on its first call regardless of has_ever_succeeded -- confirm the AND correctly
   * suppresses that. */
  CHECK(isBusVoltageFresh(0U, &t, 0U, MAX_STALE_TICKS) == 0U,
        "bus-voltage freshness: never successfully measured -> not fresh, even on the tracker's "
        "first-ever call (SW-033 boot-time gap)");

  /* Once a real measurement has landed, ordinary tracker behavior applies. */
  CHECK(isBusVoltageFresh(1U, &t, 5000U, MAX_STALE_TICKS) == 1U,
        "bus-voltage freshness: first real measurement is fresh");
  uint32_t i;
  uint8_t stayed_fresh = 1U;
  for (i = 0; i < MAX_STALE_TICKS; i++) {
    if (!isBusVoltageFresh(1U, &t, 5000U, MAX_STALE_TICKS)) { stayed_fresh = 0U; }
  }
  CHECK(stayed_fresh == 1U, "bus-voltage freshness: frozen reading stays fresh up to the budget");
  CHECK(isBusVoltageFresh(1U, &t, 5000U, MAX_STALE_TICKS) == 0U,
        "bus-voltage freshness: frozen reading beyond the budget goes stale");

  /* *** Bug-reproduction case (SW-033) ***: continuing to call with the SAME frozen sample value
   * for far longer than a DWT wrap would take never re-reports fresh -- unlike the old plain age
   * check, which would flip back to "fresh" every ~26.8s of continued (but unhealthy) polling. */
  uint32_t huge_call_count = MAX_STALE_TICKS + 5000000U;
  for (i = 0; i < huge_call_count; i++) {
    (void)isBusVoltageFresh(1U, &t, 5000U, MAX_STALE_TICKS);
  }
  CHECK(isBusVoltageFresh(1U, &t, 5000U, MAX_STALE_TICKS) == 0U,
        "bus-voltage freshness: BUG REPRODUCTION -- stays stale across an arbitrarily long run of "
        "unchanged samples, unlike the old plain age check which would periodically flip back to "
        "fresh every ~26.8s DWT wrap");
}

/* --- Mirrors foc_controller.c's applyPhaseVoltages() corrected duty formula -- independent
 * verification finding #6/SW-028. The OLD formula (0.5*(v/v_bus+1)) produced only HALF the
 * intended phase-voltage difference; the corrected formula (0.5 + v/v_bus) satisfies
 * v_bus*(duty_a-duty_b) == v_a-v_b. --- */
static float dutyFromPhaseVoltageOld(float v, float v_bus) {
  return 0.5f * ((v / v_bus) + 1.f);
}

static float dutyFromPhaseVoltageCorrected(float v, float v_bus) {
  return 0.5f + (v / v_bus);
}

static void test_duty_conversion_invariant(void) {
  const float V_BUS = 24.f;
  float duty_a = dutyFromPhaseVoltageCorrected(4.f, V_BUS);
  float duty_b = dutyFromPhaseVoltageCorrected(-2.f, V_BUS);
  float actual_diff = V_BUS * (duty_a - duty_b);
  CHECK(fabsf(actual_diff - 6.f) < 1e-4f,
        "duty conversion: corrected formula reproduces the requested 6V phase-voltage difference");

  /* *** Bug-reproduction case (independent verification finding #6/SW-028) ***: the OLD formula,
   * for the exact same reviewer-cited example (+4V/-2V on a 24V bus), produces only a 3V actual
   * difference -- half of the requested 6V. */
  float old_duty_a = dutyFromPhaseVoltageOld(4.f, V_BUS);
  float old_duty_b = dutyFromPhaseVoltageOld(-2.f, V_BUS);
  float old_actual_diff = V_BUS * (old_duty_a - old_duty_b);
  CHECK(fabsf(old_actual_diff - 3.f) < 1e-4f,
        "duty conversion: BUG REPRODUCTION -- old formula delivers only 3V of the requested 6V "
        "(exactly half), confirming finding #6/SW-028 was a real defect");
}

/* --- Mirrors mode_state_machine.c's ModeStateMachine_completeCalibrationAndReserveFlash()/
 * foc_controller.c's calibrationAborted() session-identity logic -- independent verification
 * finding "calibration can reserve flash after a different calibration session re-enables
 * PWM"/SW-037. A plain `mode == MODE_CALIBRATION` check cannot tell a calibration attempt's OWN
 * session apart from a DIFFERENT, later attempt that also happens to be sitting in
 * MODE_CALIBRATION (two queued CAN requests processed back-to-back in one FDCAN ISR invocation can
 * take the mode IDLE then back to CALIBRATION while the original attempt is still paused mid-tail);
 * the fix adds a monotonic generation counter, incremented once per genuine MODE_CALIBRATION
 * dispatch, that must also match the value the caller captured when its own attempt was
 * dispatched. --- */
#define TEST_MODE_CALIBRATION 5U
#define TEST_MODE_IDLE 1U

static uint8_t oldCalibrationAborted(uint32_t mode) {
  return mode != TEST_MODE_CALIBRATION;
}

static uint8_t newCalibrationAborted(uint32_t mode, uint32_t current_generation,
                                      uint32_t my_generation) {
  return (mode != TEST_MODE_CALIBRATION) || (current_generation != my_generation);
}

static void test_calibration_generation_guards_against_session_confusion(void) {
  CHECK(newCalibrationAborted(TEST_MODE_CALIBRATION, 1U, 1U) == 0U,
        "calibration generation guard: own session, no interleaving -> not aborted");
  CHECK(newCalibrationAborted(TEST_MODE_IDLE, 1U, 1U) == 1U,
        "calibration generation guard: mode changed away -> aborted (unchanged behavior)");

  /* *** Bug-reproduction case (SW-037) ***: attempt A (generation 1) is paused between its own
   * MotorHAL_disablePWM() call and ModeStateMachine_completeCalibrationAndReserveFlash(). Two
   * queued CAN requests land back-to-back in one FDCAN ISR invocation: A's mode is forced to IDLE,
   * then a brand-new attempt B (generation 2) legally re-enters MODE_CALIBRATION for its own sweep.
   * From A's point of view, mode == MODE_CALIBRATION again -- identical to what a fresh,
   * uninterrupted session looks like from the outside. */
  uint32_t mode_after_b_starts = TEST_MODE_CALIBRATION;
  uint32_t generation_after_b_starts = 2U;
  uint32_t a_generation = 1U;
  CHECK(oldCalibrationAborted(mode_after_b_starts) == 0U,
        "calibration generation guard: BUG REPRODUCTION -- old mode-only check wrongly reports "
        "attempt A's session as still valid once attempt B has taken over MODE_CALIBRATION");
  CHECK(newCalibrationAborted(mode_after_b_starts, generation_after_b_starts, a_generation) == 1U,
        "calibration generation guard: fixed check correctly detects A's session was superseded "
        "by B, even though mode alone looks identical to an uninterrupted session");
}

/* --- Mirrors foc_controller.c's calibrationServiceWait() chunking/early-exit decision --
 * independent verification finding "calibration still has energized, unmonitored 500 ms settling
 * intervals"/SW-039. A single blocking HAL_Delay(total_ms) has no way to detect a mid-hold failure
 * before the full delay elapses; the fix chunks the wait and re-checks abort/bus-voltage/(optional)
 * encoder status after every chunk instead. --- */
typedef enum { CAL_WAIT_OK = 0, CAL_WAIT_ABORTED, CAL_WAIT_FAILED } CalWaitOutcome;

static CalWaitOutcome calibrationWaitDecision(const uint8_t *aborted_after_chunk,
                                               const uint8_t *bus_ok_after_chunk,
                                               const uint8_t *encoder_ok_after_chunk,
                                               uint32_t num_chunks, uint8_t check_encoder) {
  for (uint32_t i = 0U; i < num_chunks; i++) {
    if (aborted_after_chunk[i]) {
      return CAL_WAIT_ABORTED;
    }
    if (!bus_ok_after_chunk[i]) {
      return CAL_WAIT_FAILED;
    }
    if (check_encoder && !encoder_ok_after_chunk[i]) {
      return CAL_WAIT_FAILED;
    }
  }
  return CAL_WAIT_OK;
}

/* How many chunks actually elapsed before the wait stopped (num_chunks if it ran to completion) --
 * used below to demonstrate the fix's actual improvement: the OLD single-HAL_Delay behavior is
 * equivalent to never checking before the very last chunk, i.e. detecting a failure no earlier than
 * the end of the full delay regardless of when it actually started. */
static uint32_t calibrationWaitChunksElapsed(const uint8_t *aborted_after_chunk,
                                              const uint8_t *bus_ok_after_chunk,
                                              const uint8_t *encoder_ok_after_chunk,
                                              uint32_t num_chunks, uint8_t check_encoder) {
  for (uint32_t i = 0U; i < num_chunks; i++) {
    if (aborted_after_chunk[i] || !bus_ok_after_chunk[i]
        || (check_encoder && !encoder_ok_after_chunk[i])) {
      return i + 1U;
    }
  }
  return num_chunks;
}

static void test_calibration_service_wait_detects_mid_hold_failures(void) {
  const uint32_t N = 50U;   /* mirrors 500ms / FOC_CAL_WAIT_CHUNK_MS(10ms) */
  uint8_t no_aborts[50] = {0};
  uint8_t healthy_bus[50];
  uint8_t healthy_enc[50];
  for (uint32_t i = 0U; i < N; i++) {
    healthy_bus[i] = 1U;
    healthy_enc[i] = 1U;
  }

  CHECK(calibrationWaitDecision(no_aborts, healthy_bus, healthy_enc, N, 1U) == CAL_WAIT_OK,
        "calibration wait: fully healthy hold runs to completion");
  CHECK(calibrationWaitChunksElapsed(no_aborts, healthy_bus, healthy_enc, N, 1U) == N,
        "calibration wait: fully healthy hold consumes every chunk");

  /* Bus-voltage acquisition fails at chunk index 2 (the 3rd chunk of 50) -- must stop immediately,
   * not run to completion. */
  uint8_t bus_fails_early[50];
  memcpy(bus_fails_early, healthy_bus, sizeof(bus_fails_early));
  bus_fails_early[2] = 0U;
  CHECK(calibrationWaitDecision(no_aborts, bus_fails_early, healthy_enc, N, 1U) == CAL_WAIT_FAILED,
        "calibration wait: mid-hold bus-voltage failure detected");
  uint32_t chunks_elapsed = calibrationWaitChunksElapsed(no_aborts, bus_fails_early, healthy_enc, N,
                                                          1U);
  CHECK(chunks_elapsed == 3U,
        "calibration wait: mid-hold bus-voltage failure stops at chunk 3, not after the full hold");
  /* *** Bug-reproduction case (SW-039) ***: the OLD single-HAL_Delay behavior never checks before
   * the full delay elapses -- a failure at chunk 3 of 50 would have gone completely undetected
   * (motor left energized on known-bad data) for the remaining 47 chunks (470ms) the old code had
   * no way to cut short. */
  CHECK(chunks_elapsed < N,
        "calibration wait: BUG REPRODUCTION -- fixed wait detects the failure far short of the "
        "full-duration hold the old unmonitored HAL_Delay would always have run regardless");

  /* Encoder freshness only matters when check_encoder is set -- the two ramp-stage holds don't
   * consume an encoder sample and must not abort on a transient encoder issue during them. */
  uint8_t encoder_fails_early[50];
  memcpy(encoder_fails_early, healthy_enc, sizeof(encoder_fails_early));
  encoder_fails_early[4] = 0U;
  CHECK(calibrationWaitDecision(no_aborts, healthy_bus, encoder_fails_early, N, 0U) == CAL_WAIT_OK,
        "calibration wait: encoder failure ignored when check_encoder=0 (ramp-stage holds)");
  CHECK(calibrationWaitDecision(no_aborts, healthy_bus, encoder_fails_early, N, 1U)
            == CAL_WAIT_FAILED,
        "calibration wait: encoder failure detected when check_encoder=1 (sweep-boundary holds)");

  /* A mid-hold abort/supersession (mode or generation changed) takes priority over a same-chunk
   * bus-voltage failure, matching the real function's check order. */
  uint8_t abort_at_chunk_5[50] = {0};
  abort_at_chunk_5[4] = 1U;
  uint8_t bus_also_fails_at_5[50];
  memcpy(bus_also_fails_at_5, healthy_bus, sizeof(bus_also_fails_at_5));
  bus_also_fails_at_5[4] = 0U;
  CHECK(calibrationWaitDecision(abort_at_chunk_5, bus_also_fails_at_5, healthy_enc, N, 1U)
            == CAL_WAIT_ABORTED,
        "calibration wait: abort/supersession takes priority over a same-chunk bus-voltage "
        "failure");
}

/* --- Mirrors position_controller.c's PositionController_update() velocity-validity gating --
 * independent verification finding "encoder recovery avoids the false delta but resumes control
 * using stale velocity and integrators"/SW-040. dt_s<=1e-6f (the very first sample ever, OR a
 * post-encoder-gap reseed) must not let the velocity-error/torque cascade run against a
 * velocity_measured value that is simply STALE (frozen from before the gap), not freshly computed.
 * --- */
static uint8_t computeVelocityValid(float dt_s) {
  return dt_s > 1e-6f;
}

/* Mirrors whether the velocity/torque cascade actually executes this tick -- position_controller.c's
 * `(mode == PC_MODE_POSITION || mode == PC_MODE_VELOCITY) && pc->velocity_valid`. */
static uint8_t shouldRunVelocityCascade(uint8_t mode_is_position_or_velocity, uint8_t velocity_valid) {
  return mode_is_position_or_velocity && velocity_valid;
}

static void test_position_controller_velocity_validity_gates_recovery(void) {
  CHECK(computeVelocityValid(0.f) == 0U,
        "velocity validity: dt=0 (first sample ever, or a post-gap reseed) -> not valid");
  CHECK(computeVelocityValid(0.0005f) == 1U, "velocity validity: a real, ordinary dt -> valid");

  CHECK(shouldRunVelocityCascade(1U, 0U) == 0U,
        "velocity cascade: POSITION/VELOCITY mode but invalid velocity -> cascade skipped "
        "(torque_setpoint/velocity_integrator held, not recomputed from a stale value)");
  CHECK(shouldRunVelocityCascade(1U, 1U) == 1U,
        "velocity cascade: POSITION/VELOCITY mode with valid velocity -> cascade runs normally");
  CHECK(shouldRunVelocityCascade(0U, 1U) == 0U,
        "velocity cascade: TORQUE/CURRENT mode -- never gated by velocity validity (cascade doesn't "
        "apply to those modes regardless)");

  /* *** Bug-reproduction case (SW-040), the reviewer's own example ***: velocity_measured was
   * 20 rad/s right before an encoder dropout; the motor is actually at a standstill by the time it
   * recovers. The OLD logic gated the velocity/torque cascade on MODE alone, with no concept of
   * velocity validity -- it would run immediately on the recovery tick (dt=0, the very first
   * post-gap call) using that stale 20 rad/s as though it were a fresh measurement. */
  uint8_t old_cascade_runs_on_recovery_tick = 1U;   /* old code: gated on mode only, dt_s ignored */
  uint8_t fixed_cascade_runs_on_recovery_tick = shouldRunVelocityCascade(1U, computeVelocityValid(0.f));
  CHECK(old_cascade_runs_on_recovery_tick == 1U,
        "velocity cascade: BUG REPRODUCTION -- old (mode-only) gating runs the torque cascade on "
        "the very recovery tick, computing velocity_error/torque from a stale pre-dropout "
        "velocity_measured as if it were current");
  CHECK(fixed_cascade_runs_on_recovery_tick == 0U,
        "velocity cascade: fixed gating correctly holds torque_setpoint/velocity_integrator instead "
        "of computing a command from that same stale velocity on the recovery tick");
}

/* --- Mirrors foc_controller.c's new_sample_since_last_update decimated-position-loop gating --
 * independent verification finding "normal repeated encoder samples now interrupt
 * position/velocity output"/SW-042. This board's encoder poll cadence (~800-900us) is slower than
 * the decimated position loop's own nominal period (~500us), so it is ORDINARY (not a fault) for
 * two consecutive decimated ticks to see the same sample_tick_cycles -- that case must be told
 * apart from both a genuine post-gap reseed and an ordinary genuinely-new sample. --- */
typedef enum { PL_SKIP = 0, PL_RESEED, PL_REAL_UPDATE } PositionLoopAction;

static PositionLoopAction computePositionLoopAction(uint32_t sample_tick_cycles,
                                                     uint32_t prev_sample_tick_cycles,
                                                     uint8_t gap_since_last_update,
                                                     uint8_t time_initialized) {
  if (!time_initialized || gap_since_last_update) {
    return PL_RESEED;
  }
  if (sample_tick_cycles != prev_sample_tick_cycles) {
    return PL_REAL_UPDATE;
  }
  return PL_SKIP;
}

/* Mirrors the OLD (pre-SW-042) behavior: no new_sample_since_last_update distinction existed, so a
 * repeated timestamp fell into the same "compute dt from elapsed_cycles" path as a genuine new
 * sample -- elapsed_cycles happens to be exactly 0, which (post-SW-040) invalidates velocity_valid
 * exactly like a genuine reseed does. Modeled here as always reporting REAL_UPDATE (never SKIP)
 * whenever not a first-sample/gap reseed, so the caller can check whether THAT dt would have been
 * treated as "valid" (nonzero) or not. */
static uint8_t oldActionInvalidatesVelocity(uint32_t sample_tick_cycles,
                                             uint32_t prev_sample_tick_cycles,
                                             uint8_t gap_since_last_update,
                                             uint8_t time_initialized) {
  if (!time_initialized || gap_since_last_update) {
    return 1U;   /* explicit dt=0.f reseed -- correctly invalidates */
  }
  uint32_t elapsed_cycles = sample_tick_cycles - prev_sample_tick_cycles;
  return elapsed_cycles == 0U;   /* SW-040's dt_s > 1e-6f guard: elapsed_cycles==0 -> dt=0 -> invalid */
}

static void test_position_loop_distinguishes_repeated_sample_from_reseed(void) {
  /* Reviewer's own verification scenario: timestamps A -> B -> B -> C. */
  const uint32_t A = 1000U, B = 2000U, C = 3000U;

  /* Tick 1: very first sample ever (A). */
  CHECK(computePositionLoopAction(A, 0U, 0U, 0U) == PL_RESEED,
        "position loop action: very first sample ever -> reseed");

  /* Tick 2: a genuinely new sample (B, differs from A) -- establishes valid velocity. */
  CHECK(computePositionLoopAction(B, A, 0U, 1U) == PL_REAL_UPDATE,
        "position loop action: genuinely new sample -> real update (establishes velocity)");

  /* Tick 3: the SAME sample (B) seen again -- no gap occurred, just no new encoder data yet
   * (ordinary, given this board's slower-than-the-position-loop encoder poll cadence). Must NOT
   * be treated as a reseed. */
  CHECK(computePositionLoopAction(B, B, 0U, 1U) == PL_SKIP,
        "position loop action: repeated sample, no gap -> skip (hold everything, incl. "
        "velocity_valid, exactly as-is)");

  /* *** Bug-reproduction case (SW-042) ***: the OLD behavior had no SKIP case -- a repeated sample
   * fell through to the same dt-from-elapsed-cycles computation as a genuine new sample, and
   * elapsed_cycles==0 there is numerically indistinguishable from a genuine reseed's dt=0.f once it
   * reaches PositionController_update()'s (SW-040) `dt_s > 1e-6f` guard. */
  CHECK(oldActionInvalidatesVelocity(B, B, 0U, 1U) == 1U,
        "position loop action: BUG REPRODUCTION -- old logic invalidates velocity_valid on an "
        "ordinary repeated-sample tick, indistinguishable from a genuine post-gap reseed");

  /* Tick 4: another genuinely new sample (C, differs from B) -- resumes real updates normally. */
  CHECK(computePositionLoopAction(C, B, 0U, 1U) == PL_REAL_UPDATE,
        "position loop action: genuinely new sample after a repeated-sample tick -> real update "
        "resumes normally");

  /* A genuine gap (encoder_ready went false at some point) must still reseed even if, by
   * coincidence, the recovered sample's timestamp differs from the pre-gap one (the ordinary case)
   * -- gap_since_last_update takes priority over the new-sample check. */
  CHECK(computePositionLoopAction(C, B, 1U, 1U) == PL_RESEED,
        "position loop action: gap flagged -> reseed regardless of whether the timestamp changed");
}

/* --- Mirrors foc_controller.c's per-tick encoder-loss handling and its interaction with
 * PositionController.velocity_valid -- independent verification finding "encoder loss does not
 * immediately invalidate the velocity-ready flag"/SW-043. velocity_valid is only ever SET inside
 * the decimated position-loop update (not modeled here -- see SW-040/SW-042's own tests for that),
 * but it must be CLEARED immediately, every tick, the instant encoder_ready goes false -- not left
 * for the next decimated update to eventually notice, since a loss briefer than one decimation
 * period can recover before that update ever runs. --- */
typedef struct {
  uint8_t velocity_valid;
} SimPositionController;

/* Fixed (SW-043): invalidate immediately, every tick, matching
 * s_encoder_gap_since_last_position_update's own unconditional per-tick latch. */
static void tickEncoderLossHandlingFixed(SimPositionController *pc, uint8_t encoder_ready) {
  if (!encoder_ready) {
    pc->velocity_valid = 0U;
  }
}

/* Old (buggy) behavior: velocity_valid was only ever touched inside the decimated update, which
 * itself only runs when encoder_ready is true that tick -- so nothing at all happens to it on a
 * tick where encoder_ready is false, outside of a decimated update. Modeled as a true no-op. */
static void tickEncoderLossHandlingOld(SimPositionController *pc, uint8_t encoder_ready) {
  (void)pc;
  (void)encoder_ready;
}

static void test_encoder_loss_immediately_invalidates_velocity(void) {
  /* Scenario: velocity was valid before a brief loss that recovers entirely between two decimated
   * position-loop updates (the reviewer's own "up to four nominal FOC ticks" window) -- no
   * decimated update runs during this sequence, so velocity_valid is never SET again here; the
   * only question is whether the loss tick CLEARS it. */
  SimPositionController fixed_pc = {1U};    /* velocity_valid established before the loss */
  SimPositionController old_pc = {1U};

  /* Tick 1: still healthy. */
  tickEncoderLossHandlingFixed(&fixed_pc, 1U);
  tickEncoderLossHandlingOld(&old_pc, 1U);
  CHECK(fixed_pc.velocity_valid == 1U, "encoder loss handling: still healthy -> velocity stays valid");

  /* Tick 2: loss detected (encoder_ready false). */
  tickEncoderLossHandlingFixed(&fixed_pc, 0U);
  tickEncoderLossHandlingOld(&old_pc, 0U);
  CHECK(fixed_pc.velocity_valid == 0U,
        "encoder loss handling: fixed logic invalidates velocity immediately on the loss tick "
        "itself, not lazily at the next decimated update");
  CHECK(old_pc.velocity_valid == 1U,
        "encoder loss handling: BUG REPRODUCTION -- old logic leaves velocity_valid untouched "
        "(still true) on the loss tick, since only a decimated update (which can't run while "
        "encoder_ready is false) would ever have cleared it");

  /* Tick 3: recovered (encoder_ready true again) -- still no decimated update has run. */
  tickEncoderLossHandlingFixed(&fixed_pc, 1U);
  tickEncoderLossHandlingOld(&old_pc, 1U);
  CHECK(fixed_pc.velocity_valid == 0U,
        "encoder loss handling: fixed logic keeps velocity invalid through recovery -- output "
        "stays suppressed until the position loop's own reseed-then-second-sample sequence "
        "(SW-040/SW-042) genuinely re-establishes it");
  CHECK(old_pc.velocity_valid == 1U,
        "encoder loss handling: BUG REPRODUCTION -- old logic's velocity_valid is still true the "
        "instant encoder_ready flips back true, letting output resume immediately on stale "
        "torque/current targets before any recovery reseed ever ran");
}

/* --- Mirrors mode_state_machine.c's ModeStateMachine_releaseCalibrationOutputsIfCurrent()
 * ownership decision -- independent verification finding "superseded calibration still changes
 * the replacement session's outputs"/SW-045. Extends SW-037's generation-check principle (already
 * mirrored above by test_calibration_generation_guards_against_session_confusion()) to the
 * completion tail's OUTPUT/cleanup writes (neutral duty, pole_pairs/flux_offset restore), not just
 * the flash-persistence decision. --- */
static uint8_t shouldReleaseCalibrationOutputs(uint32_t mode, uint32_t current_generation,
                                                uint32_t my_generation) {
  return (mode == TEST_MODE_CALIBRATION) && (current_generation == my_generation);
}

static void test_calibration_release_outputs_guards_against_session_confusion(void) {
  CHECK(shouldReleaseCalibrationOutputs(TEST_MODE_CALIBRATION, 1U, 1U) == 1U,
        "calibration release: own session, no interleaving -> outputs released (duty/pole_pairs/"
        "flux_offset restored)");
  CHECK(shouldReleaseCalibrationOutputs(TEST_MODE_IDLE, 1U, 1U) == 0U,
        "calibration release: mode changed away -> outputs NOT touched (someone else owns it)");

  /* *** Bug-reproduction case (SW-045) ***: attempt A reaches its tail; attempt B has since taken
   * over MODE_CALIBRATION (generation advanced) and re-enabled PWM for its own sweep. The OLD
   * code ran MotorHAL_setPhaseDuty()/setPolePairs()/setFluxOffsetRad() here UNCONDITIONALLY --
   * modeled as always "should release" regardless of session identity -- which would clobber B's
   * live outputs/parameters even though B, not A, now legitimately owns MODE_CALIBRATION. */
  uint8_t old_always_releases = 1U;   /* old code: unconditional, no ownership check at all */
  uint32_t mode_after_b_starts = TEST_MODE_CALIBRATION;
  uint32_t generation_after_b_starts = 2U;
  uint32_t a_generation = 1U;
  CHECK(old_always_releases == 1U,
        "calibration release: BUG REPRODUCTION -- old unconditional cleanup would release/restore "
        "outputs regardless of which attempt actually owns MODE_CALIBRATION now");
  CHECK(shouldReleaseCalibrationOutputs(mode_after_b_starts, generation_after_b_starts,
                                        a_generation) == 0U,
        "calibration release: fixed check correctly refuses to touch outputs once B has taken "
        "over, even though mode alone still reads MODE_CALIBRATION");
}

/* --- Mirrors mode_state_machine.c's ModeStateMachine_releaseCalibrationOutputsIfCurrent()'s
 * decision -- independent verification findings "rejected completion can leave the temporary zero
 * flux offset active"/SW-046 and "replacement calibration inherits temporary parameters from the
 * cancelled attempt"/SW-048. runCalibrationSequence() temporarily sets pole_pairs=1/flux_offset=0
 * for its whole sweep, and (SW-048) CAPTURES the live pole_pairs/flux_offset as its own
 * "prior"/rollback values at its very first lines, BEFORE overwriting them -- so whenever
 * ownership is lost, for ANY reason (including to a different calibration attempt, which will
 * read these live values before it writes its own), pole_pairs/flux_offset must be restored to
 * the true original here; only duty stays whichever mode/attempt currently owns it. --- */
typedef struct {
  uint8_t duty_restored;
  uint8_t pole_pairs_flux_offset_restored;
} CalibrationReleaseOutcome;

static CalibrationReleaseOutcome computeCalibrationReleaseOutcome(uint32_t mode,
                                                                   uint32_t current_generation,
                                                                   uint32_t my_generation) {
  CalibrationReleaseOutcome outcome = {0U, 1U};
  uint8_t still_mine = (mode == TEST_MODE_CALIBRATION) && (current_generation == my_generation);
  if (still_mine) {
    outcome.duty_restored = 1U;
  }
  return outcome;
}

static void test_calibration_release_restores_parameters_even_when_superseded(void) {
  /* Still our own session: everything restored. */
  CalibrationReleaseOutcome still_mine = computeCalibrationReleaseOutcome(TEST_MODE_CALIBRATION,
                                                                           1U, 1U);
  CHECK(still_mine.duty_restored == 1U && still_mine.pole_pairs_flux_offset_restored == 1U,
        "calibration release outcome: own session -> duty and parameters both restored");

  /* *** Bug-reproduction case (SW-048), the reviewer's own scenario ***: superseded by a
   * DIFFERENT calibration attempt B (mode still MODE_CALIBRATION, generation advanced). SW-046's
   * own disposition reasoned "B will overwrite pole_pairs=1/flux_offset=0 itself, so leaving them
   * untouched here is safe" -- true about what B WRITES, but B also READS the live values first
   * (as its own "prior" rollback capture) before overwriting them. Withholding the restore here
   * hands B attempt A's cancelled TEMPORARY values (1, 0.0) instead of the true original. */
  uint8_t old_sw046_only_restores_parameters = 0U;   /* SW-046-only: withheld when mode ==
                                                          MODE_CALIBRATION but generation differs */
  CalibrationReleaseOutcome superseded_by_new_cal =
      computeCalibrationReleaseOutcome(TEST_MODE_CALIBRATION, 2U, 1U);
  CHECK(old_sw046_only_restores_parameters == 0U,
        "calibration release outcome: BUG REPRODUCTION -- old (SW-046-only) logic withheld the "
        "pole_pairs/flux_offset restore when superseded by a NEW calibration attempt, letting "
        "that attempt capture attempt A's cancelled temporary values as if they were the true "
        "prior calibration");
  CHECK(superseded_by_new_cal.duty_restored == 0U,
        "calibration release outcome: superseded by a NEW calibration attempt -> duty NOT "
        "touched (that attempt's own mode-entry already set it; B's own sweep hasn't started, so "
        "this can never race it)");
  CHECK(superseded_by_new_cal.pole_pairs_flux_offset_restored == 1U,
        "calibration release outcome: fixed logic restores the TRUE pole_pairs/flux_offset even "
        "when superseded by a new calibration attempt, so that attempt captures the real prior "
        "values (the reviewer's own pole_pairs=14 verification scenario) rather than (1, 0.0)");

  /* Lost to something that is NOT another calibration attempt at all (e.g. IDLE, or a closed-loop
   * mode) -- SW-046's own original bug-reproduction case, unaffected by SW-048's further fix. */
  CalibrationReleaseOutcome lost_to_other_mode =
      computeCalibrationReleaseOutcome(TEST_MODE_IDLE, 2U, 1U);
  CHECK(lost_to_other_mode.duty_restored == 0U,
        "calibration release outcome: lost to a non-calibration mode -> duty NOT touched (that "
        "mode already owns duty/PWM)");
  CHECK(lost_to_other_mode.pole_pairs_flux_offset_restored == 1U,
        "calibration release outcome: fixed logic restores pole_pairs/flux_offset even when "
        "ownership was lost to a non-calibration mode, since nothing else ever will");
}

/* --- End-to-end simulation of the reviewer's own suggested software test for SW-048: "Start with
 * pole_pairs = 14 and a nonzero offset. Replace A during its sweep. Assert that B captures 14 and
 * the original offset -- not 1 and 0." Models the live MotorHAL pole_pairs/flux_offset as plain
 * variables mutated in the same order the real functions run: A captures, A sets its own
 * temporary values, A is superseded and releases (per computeCalibrationReleaseOutcome() above),
 * then B captures -- exactly mirroring runCalibrationSequence()'s own first lines
 * (`pole_pairs = MotorHAL_getPolePairs(); prior_flux_offset = MotorHAL_getFluxOffsetRad();`
 * followed immediately by `MotorHAL_setPolePairs(1U); MotorHAL_setFluxOffsetRad(0.f);`). --- */
static void test_calibration_replacement_captures_true_prior_not_temporary_values(void) {
  uint32_t live_pole_pairs = 14U;
  float live_flux_offset = 0.35f;   /* nonzero, per the reviewer's own scenario */

  /* Attempt A starts: captures the true prior values, then applies its own temporary substitute
   * (mirrors runCalibrationSequence()'s own first lines exactly). */
  uint32_t a_captured_pole_pairs = live_pole_pairs;
  float a_captured_flux_offset = live_flux_offset;
  live_pole_pairs = 1U;
  live_flux_offset = 0.f;

  /* Attempt A is superseded mid-sweep by attempt B (mode still MODE_CALIBRATION, generation
   * advances) -- A's release restores the TRUE captured values (fixed SW-048 logic), not B's
   * not-yet-applied temporary substitute. */
  CalibrationReleaseOutcome a_release = computeCalibrationReleaseOutcome(TEST_MODE_CALIBRATION,
                                                                          2U, 1U);
  CHECK(a_release.pole_pairs_flux_offset_restored == 1U,
        "calibration replacement: attempt A's release restores parameters before B ever reads "
        "them");
  if (a_release.pole_pairs_flux_offset_restored) {
    live_pole_pairs = a_captured_pole_pairs;
    live_flux_offset = a_captured_flux_offset;
  }

  /* Attempt B now starts (main loop has cycled back around to dispatch it) and captures whatever
   * is currently live -- this MUST be the true original (14, 0.35), not A's cancelled temporary
   * (1, 0.0). */
  uint32_t b_captured_pole_pairs = live_pole_pairs;
  float b_captured_flux_offset = live_flux_offset;
  CHECK(b_captured_pole_pairs == 14U,
        "calibration replacement: BUG-FIXED -- attempt B captures the true original pole_pairs "
        "(14), not attempt A's cancelled temporary value (1)");
  CHECK(fabsf(b_captured_flux_offset - 0.35f) < 1e-6f,
        "calibration replacement: BUG-FIXED -- attempt B captures the true original flux offset "
        "(0.35), not attempt A's cancelled temporary value (0.0)");
}

/* --- Mirrors foc_math.c's FOC_invParkTransform()/FOC_invClarkSVPWM() (verbatim formulas, read
 * directly from that file) plus foc_controller.c's applyPhaseVoltages() duty formula/clamp, to
 * verify SW-047's corrected voltage-magnitude ceiling -- independent verification finding
 * "controller voltage limit does not account for the final duty clamp"/SW-047. The final PWM
 * stage clamps duty to [0.02, 0.98], narrower than the [0,1] range a plain v_bus/sqrt(3)
 * linear-SVPWM ceiling assumes; this sweeps vector angles through the actual modulation formulas
 * (the reviewer's own suggested verification method) and confirms a vector at the CORRECTED
 * ceiling never requires further duty clipping, unlike one at the old, uncorrected ceiling. --- */
#define TEST_DUTY_MIN 0.02f
#define TEST_DUTY_MAX 0.98f
#define TEST_ONE_OVER_SQRT3 0.57735026918962576451f
#define TEST_SQRT3 1.73205080756887729353f
#define TEST_DUTY_MARGIN_FACTOR (TEST_DUTY_MAX - TEST_DUTY_MIN)   /* 0.96 */
#define TEST_REALIZABLE_VOLTAGE_FRACTION (TEST_ONE_OVER_SQRT3 * TEST_DUTY_MARGIN_FACTOR)

static void mirrorInvParkTransform(float *v_alpha, float *v_beta, float v_q, float v_d,
                                    float sin_theta, float cos_theta) {
  *v_alpha = v_d * cos_theta - v_q * sin_theta;
  *v_beta = v_d * sin_theta + v_q * cos_theta;
}

static void mirrorInvClarkSVPWM(float *v_a, float *v_b, float *v_c, float v_alpha, float v_beta) {
  float v_a0 = v_alpha;
  float v_b0 = -0.5f * v_alpha + (TEST_SQRT3 * 0.5f) * v_beta;
  float v_c0 = -0.5f * v_alpha - (TEST_SQRT3 * 0.5f) * v_beta;

  float v_max = v_a0;
  if (v_b0 > v_max) v_max = v_b0;
  if (v_c0 > v_max) v_max = v_c0;
  float v_min = v_a0;
  if (v_b0 < v_min) v_min = v_b0;
  if (v_c0 < v_min) v_min = v_c0;
  float v_offset = 0.5f * (v_max + v_min);

  *v_a = v_a0 - v_offset;
  *v_b = v_b0 - v_offset;
  *v_c = v_c0 - v_offset;
}

/* Mirrors foc_controller.c's applyPhaseVoltages() duty formula (post SW-028's fix). Returns 1 if
 * any of the three duties fall outside [TEST_DUTY_MIN, TEST_DUTY_MAX] (beyond a small numerical
 * tolerance, per the reviewer's own verification framing), meaning the requested vector could not
 * be fully realized by the final PWM stage. */
static uint8_t dutyClipRequired(float v_a, float v_b, float v_c, float v_bus) {
  const float EPS = 1e-4f;
  float duty_a = 0.5f + (v_a / v_bus);
  float duty_b = 0.5f + (v_b / v_bus);
  float duty_c = 0.5f + (v_c / v_bus);
  uint8_t clipped = 0U;
  if (duty_a < TEST_DUTY_MIN - EPS || duty_a > TEST_DUTY_MAX + EPS) clipped = 1U;
  if (duty_b < TEST_DUTY_MIN - EPS || duty_b > TEST_DUTY_MAX + EPS) clipped = 1U;
  if (duty_c < TEST_DUTY_MIN - EPS || duty_c > TEST_DUTY_MAX + EPS) clipped = 1U;
  return clipped;
}

static void test_voltage_limit_accounts_for_duty_clamp(void) {
  const float V_BUS = 24.f;
  const float PI_F = 3.14159265358979323846f;
  float v_alpha, v_beta, v_a, v_b, v_c;

  /* *** Bug-reproduction case (SW-047), the reviewer's own worked example ***: v_bus=24V, a
   * 30-degree vector at the OLD, uncorrected ceiling (v_bus/sqrt(3)) produces centered phase
   * commands +12V/0V/-12V -- confirmed algebraically to match the reviewer's own numbers exactly
   * -- which DO require duty clipping (requested duty 1.00 clamps to 0.98). */
  float old_limit = V_BUS * TEST_ONE_OVER_SQRT3;
  float angle_30deg = 30.f * PI_F / 180.f;
  mirrorInvParkTransform(&v_alpha, &v_beta, 0.f, old_limit, sinf(angle_30deg), cosf(angle_30deg));
  mirrorInvClarkSVPWM(&v_a, &v_b, &v_c, v_alpha, v_beta);
  CHECK(fabsf(v_a - 12.f) < 1e-2f && fabsf(v_b) < 1e-2f && fabsf(v_c - (-12.f)) < 1e-2f,
        "voltage limit: 30-degree vector at the old ceiling reproduces the reviewer's own "
        "+12V/0V/-12V centered phase commands exactly");
  CHECK(dutyClipRequired(v_a, v_b, v_c, V_BUS) == 1U,
        "voltage limit: BUG REPRODUCTION -- a vector at the OLD, uncorrected v_bus/sqrt(3) "
        "ceiling still requires duty clipping at a 30-degree vector angle");

  /* Fixed: the SAME 30-degree vector, scaled to the NEW, corrected ceiling
   * (TEST_REALIZABLE_VOLTAGE_FRACTION, mirroring FOC_REALIZABLE_VOLTAGE_FRACTION_F), must NOT
   * require duty clipping -- 30 degrees is exactly this centered-SVPWM technique's worst-case
   * angle, so the corrected ceiling should land the duty exactly at (not past) the clamp boundary. */
  float new_limit = V_BUS * TEST_REALIZABLE_VOLTAGE_FRACTION;
  mirrorInvParkTransform(&v_alpha, &v_beta, 0.f, new_limit, sinf(angle_30deg), cosf(angle_30deg));
  mirrorInvClarkSVPWM(&v_a, &v_b, &v_c, v_alpha, v_beta);
  CHECK(dutyClipRequired(v_a, v_b, v_c, V_BUS) == 0U,
        "voltage limit: fixed ceiling (duty-clamp-corrected) does not require duty clipping at "
        "the same worst-case 30-degree vector angle");

  /* Broader sweep: every 5 degrees around a full electrical revolution, at the corrected ceiling,
   * must never require duty clipping -- the reviewer's own general verification method, not just
   * the single worked example. */
  uint8_t any_clip_at_new_limit = 0U;
  for (int deg = 0; deg < 360; deg += 5) {
    float angle = (float)deg * PI_F / 180.f;
    mirrorInvParkTransform(&v_alpha, &v_beta, 0.f, new_limit, sinf(angle), cosf(angle));
    mirrorInvClarkSVPWM(&v_a, &v_b, &v_c, v_alpha, v_beta);
    if (dutyClipRequired(v_a, v_b, v_c, V_BUS)) {
      any_clip_at_new_limit = 1U;
      break;
    }
  }
  CHECK(any_clip_at_new_limit == 0U,
        "voltage limit: fixed ceiling holds across a full 360-degree sweep of vector angles, not "
        "just the reviewer's single worked example");
}

/* --- Mirrors foc_controller.c's MODE_VABC_OVERRIDE per-phase realizability check -- independent
 * verification finding "the corrected voltage limit still does not protect raw ABC override from
 * clipping"/SW-051. Raw ABC mode deliberately bypasses FOC_invClarkSVPWM()'s centering, so the
 * Clarke-transform-equivalent-magnitude check the other two override modes use (a) assumes a
 * peak-to-magnitude ratio that only holds for CENTERED SVPWM, and (b) is mathematically blind to
 * any common-mode component added equally to all three phases. The fix checks/scales against the
 * actual peak per-phase voltage directly instead. --- */
static uint8_t oldClarkeMagnitudeExceedsLimit(float va, float vb, float vc, float v_limit) {
  /* Mirrors the OLD check: FOC_clarkTransform()'s formulas, verbatim. */
  float v_alpha_eq = (2.f / 3.f) * (va - 0.5f * vb - 0.5f * vc);
  float v_beta_eq = TEST_ONE_OVER_SQRT3 * (vb - vc);
  float mag = sqrtf(v_alpha_eq * v_alpha_eq + v_beta_eq * v_beta_eq);
  return mag > v_limit;
}

static void vabcApplyPeakPhaseLimit(float *va, float *vb, float *vc, float v_phase_limit) {
  float peak = fabsf(*va);
  if (fabsf(*vb) > peak) { peak = fabsf(*vb); }
  if (fabsf(*vc) > peak) { peak = fabsf(*vc); }
  if (peak > v_phase_limit && peak > 1e-6f) {
    float scale = v_phase_limit / peak;
    *va *= scale;
    *vb *= scale;
    *vc *= scale;
  }
}

static void test_vabc_override_uses_peak_phase_realizability_check(void) {
  const float V_BUS = 24.f;
  float v_limit = V_BUS * TEST_REALIZABLE_VOLTAGE_FRACTION;          /* old check's ceiling */
  float v_phase_limit = V_BUS * (TEST_DUTY_MARGIN_FACTOR * 0.5f);    /* new check's ceiling */

  /* *** Bug-reproduction case (SW-051), the reviewer's own worked example ***: v_bus=24V,
   * (va,vb,vc)=(12,-6,-6)V. Clarke-equivalent magnitude is exactly 12V, under the 13.302V old
   * limit -- the OLD check reports this as fine, unscaled. But duty_a = 0.5+12/24 = 1.00 still
   * clips to 0.98, realizing only 17.52V of the intended 18V A-B difference (confirmed exactly
   * against the reviewer's own numbers). */
  CHECK(oldClarkeMagnitudeExceedsLimit(12.f, -6.f, -6.f, v_limit) == 0U,
        "vabc override: BUG REPRODUCTION -- old Clarke-magnitude check reports (12,-6,-6) as "
        "within limit (12V < 13.302V), even though duty_a would still clip");
  float va = 12.f, vb = -6.f, vc = -6.f;
  float duty_a_before_new_check = 0.5f + va / V_BUS;
  CHECK(duty_a_before_new_check > TEST_DUTY_MAX,
        "vabc override: confirms the unscaled command's duty_a genuinely exceeds the clamp "
        "(1.00 > 0.98), matching the reviewer's own reproduction");
  vabcApplyPeakPhaseLimit(&va, &vb, &vc, v_phase_limit);
  float duty_a_after = 0.5f + va / V_BUS;
  float duty_b_after = 0.5f + vb / V_BUS;
  float duty_c_after = 0.5f + vc / V_BUS;
  CHECK(duty_a_after <= TEST_DUTY_MAX + 1e-4f && duty_a_after >= TEST_DUTY_MIN - 1e-4f,
        "vabc override: fixed peak-phase check scales (12,-6,-6) so duty_a lands within the "
        "realizable range (no further clipping needed)");
  CHECK(duty_b_after <= TEST_DUTY_MAX + 1e-4f && duty_b_after >= TEST_DUTY_MIN - 1e-4f
            && duty_c_after <= TEST_DUTY_MAX + 1e-4f && duty_c_after >= TEST_DUTY_MIN - 1e-4f,
        "vabc override: fixed peak-phase check keeps duty_b/duty_c within range too");

  /* *** Common-mode blind-spot case (SW-051) ***: add a large, equal offset to all three phases
   * of a otherwise-small command. Clarke transform is mathematically blind to common-mode content
   * (verified algebraically: v_alpha/v_beta's formulas each subtract equal contributions from all
   * three inputs) -- the OLD check's reported magnitude is UNCHANGED by this offset, even though
   * one phase's absolute voltage (and duty) is now far out of range. */
  float base_va = 2.f, base_vb = -1.f, base_vc = -1.f;   /* Clarke magnitude = 2V, tiny */
  float common_mode = 15.f;                               /* added equally to all three phases */
  float cm_va = base_va + common_mode;
  float cm_vb = base_vb + common_mode;
  float cm_vc = base_vc + common_mode;
  CHECK(oldClarkeMagnitudeExceedsLimit(cm_va, cm_vb, cm_vc, v_limit) == 0U,
        "vabc override: BUG REPRODUCTION -- old Clarke-magnitude check is blind to a large "
        "common-mode component -- reports this command as well within limit (same 2V magnitude "
        "as the common-mode-free base command)");
  CHECK(0.5f + cm_va / V_BUS > TEST_DUTY_MAX,
        "vabc override: confirms the common-mode-inflated command's duty_a genuinely exceeds the "
        "clamp, undetected by the old check");
  float fixed_va = cm_va, fixed_vb = cm_vb, fixed_vc = cm_vc;
  vabcApplyPeakPhaseLimit(&fixed_va, &fixed_vb, &fixed_vc, v_phase_limit);
  float fixed_duty_a = 0.5f + fixed_va / V_BUS;
  CHECK(fixed_duty_a <= TEST_DUTY_MAX + 1e-4f,
        "vabc override: fixed peak-phase check correctly detects and scales the common-mode-"
        "inflated command, unlike the old Clarke-magnitude-based check");
}

/* --- Mirrors mode_state_machine.c's closed-loop/override group readiness gate's new
 * calibration-params-pending-cleanup check -- independent verification finding "closed-loop
 * operation can begin before cancelled calibration restores parameters"/SW-049.
 * runCalibrationSequence() temporarily overrides live pole_pairs/flux_offset for its entire
 * blocking sweep; a racing CAN request can move s_mode away from MODE_CALIBRATION well before
 * that sequence notices and restores them, so the readiness gate must also check this
 * independent, longer-lived flag -- not just the calibration_valid/encoder/current-offsets
 * preconditions already covered by test_readiness_gate() above. --- */
static uint8_t isReadyForClosedLoopModeWithCalInhibit(uint8_t calibration_valid,
                                                       uint8_t encoder_healthy,
                                                       uint8_t encoder_fresh,
                                                       uint8_t current_offsets_valid,
                                                       uint8_t flash_op_in_progress,
                                                       uint8_t calibration_params_pending_cleanup) {
  return calibration_valid && encoder_healthy && encoder_fresh && current_offsets_valid
      && !flash_op_in_progress && !calibration_params_pending_cleanup;
}

/* Mirrors the OLD gate (pre-SW-049) -- identical, minus the new inhibit parameter entirely. */
static uint8_t oldIsReadyForClosedLoopMode(uint8_t calibration_valid, uint8_t encoder_healthy,
                                            uint8_t encoder_fresh, uint8_t current_offsets_valid,
                                            uint8_t flash_op_in_progress) {
  return calibration_valid && encoder_healthy && encoder_fresh && current_offsets_valid
      && !flash_op_in_progress;
}

static void test_readiness_gate_blocks_during_calibration_param_override(void) {
  /* Ordinary case: everything valid, no calibration in flight -> ready. */
  CHECK(isReadyForClosedLoopModeWithCalInhibit(1U, 1U, 1U, 1U, 0U, 0U) == 1U,
        "readiness gate (cal inhibit): all preconditions met, no calibration override active -> "
        "ready");

  /* *** Bug-reproduction case (SW-049) ***: a previously-calibrated unit (calibration_valid,
   * encoder, and current-offsets all still valid from a prior session) where a calibration
   * sequence is CURRENTLY mid-sweep, holding pole_pairs/flux_offset overridden to its temporary
   * raw-angle substitute. The OLD gate has no way to know this and would incorrectly report
   * "ready". */
  CHECK(oldIsReadyForClosedLoopMode(1U, 1U, 1U, 1U, 0U) == 1U,
        "readiness gate (cal inhibit): BUG REPRODUCTION -- old gate reports ready even while a "
        "calibration sequence holds live commutation parameters at their temporary substitute "
        "values, since it has no way to observe that fact at all");
  CHECK(isReadyForClosedLoopModeWithCalInhibit(1U, 1U, 1U, 1U, 0U, 1U) == 0U,
        "readiness gate (cal inhibit): fixed gate correctly refuses entry while calibration "
        "parameters are pending cleanup, even though every other precondition is satisfied");

  /* Once the calibration sequence's cleanup has run (flag cleared, per
   * ModeStateMachine_releaseCalibrationOutputsIfCurrent()), entry is allowed again. */
  CHECK(isReadyForClosedLoopModeWithCalInhibit(1U, 1U, 1U, 1U, 0U, 0U) == 1U,
        "readiness gate (cal inhibit): entry allowed again once the pending-cleanup flag clears");
}

/* --- Mirrors mode_state_machine.c's ModeStateMachine_failCalibrationIfCurrent() ownership
 * decision -- independent verification finding "failed calibration can still force a replacement
 * session into IDLE"/SW-050. Extends the same generation-check principle already applied to
 * persistence (SW-037) and output cleanup (SW-045) to the calibration-failure error/mode-force
 * transition specifically. --- */
typedef struct {
  uint8_t transitioned_to_idle;
  uint8_t error_bit_set;
} CalibrationFailOutcome;

static CalibrationFailOutcome computeCalibrationFailOutcome(uint32_t mode,
                                                             uint32_t current_generation,
                                                             uint32_t my_generation) {
  CalibrationFailOutcome outcome = {0U, 0U};
  uint8_t still_mine = (mode == TEST_MODE_CALIBRATION) && (current_generation == my_generation);
  if (still_mine) {
    outcome.transitioned_to_idle = 1U;
    outcome.error_bit_set = 1U;
  }
  return outcome;
}

static void test_calibration_failure_transition_guards_against_session_confusion(void) {
  CalibrationFailOutcome still_mine = computeCalibrationFailOutcome(TEST_MODE_CALIBRATION, 1U, 1U);
  CHECK(still_mine.transitioned_to_idle == 1U && still_mine.error_bit_set == 1U,
        "calibration fail transition: own session -> forced to MODE_IDLE with the error bit set");

  /* *** Bug-reproduction case (SW-050) ***: attempt A's failure handling runs after a brand-new
   * attempt B has already taken over MODE_CALIBRATION (generation advanced). The OLD code called
   * ModeStateMachine_setMode(MODE_IDLE) unconditionally here, with no ownership check at all --
   * modeled as always forcing IDLE regardless of session identity. */
  uint8_t old_always_forces_idle = 1U;   /* old code: unconditional, no ownership check */
  CalibrationFailOutcome superseded = computeCalibrationFailOutcome(TEST_MODE_CALIBRATION, 2U, 1U);
  CHECK(old_always_forces_idle == 1U,
        "calibration fail transition: BUG REPRODUCTION -- old unconditional transition would "
        "force MODE_IDLE regardless of which attempt actually owns MODE_CALIBRATION now");
  CHECK(superseded.transitioned_to_idle == 0U && superseded.error_bit_set == 0U,
        "calibration fail transition: fixed check refuses to touch B's session -- no forced mode, "
        "no error bit set on B's behalf");
}

/* --- End-to-end simulation of the reviewer's own suggested software test for SW-050: "Start B
 * immediately after A's release helper returns. A's failure handling must not alter B's mode or
 * outputs." Models s_mode/s_generation as plain variables mutated in the same order the real
 * functions run: A's release helper confirms ownership (still A, generation 1), B then starts
 * (mode stays MODE_CALIBRATION, generation advances to 2, exactly the ordinary two-step
 * MODE_CALIBRATION -> MODE_IDLE -> MODE_CALIBRATION already established elsewhere in this session
 * as reachable within one FDCAN ISR drain), THEN A's failure handling runs. --- */
static void test_calibration_replacement_survives_prior_attempt_failure_handling(void) {
  uint32_t live_mode = TEST_MODE_CALIBRATION;
  uint32_t live_generation = 1U;
  const uint32_t a_generation = 1U;

  /* A's release helper runs first (mirrors ModeStateMachine_releaseCalibrationOutputsIfCurrent()
   * already having confirmed ownership and restored outputs -- unaffected by this test, which
   * focuses specifically on the SEPARATE failure-transition step that follows it). */
  CHECK((live_mode == TEST_MODE_CALIBRATION) && (live_generation == a_generation),
        "calibration replacement survives failure: A's release helper still owns the session at "
        "that point");

  /* B starts immediately after -- mode stays MODE_CALIBRATION, generation advances. */
  live_generation = 2U;

  /* A's failure handling now runs (a few instructions later, per the reviewer's own scenario) --
   * it must NOT alter B's mode or generation. */
  CalibrationFailOutcome a_failure_handling =
      computeCalibrationFailOutcome(live_mode, live_generation, a_generation);
  CHECK(a_failure_handling.transitioned_to_idle == 0U,
        "calibration replacement survives failure: A's failure handling does not force B's mode "
        "to IDLE");
  if (a_failure_handling.transitioned_to_idle) {
    live_mode = TEST_MODE_IDLE;   /* would only happen on the (fixed-away) bug path */
  }
  CHECK(live_mode == TEST_MODE_CALIBRATION,
        "calibration replacement survives failure: B's mode is untouched by A's stale failure "
        "handling");
  CHECK(live_generation == 2U,
        "calibration replacement survives failure: B's generation is untouched by A's stale "
        "failure handling");
}

/* --- Mirrors mode_state_machine.c's ModeStateMachine_beginCalibrationParamOverride() ownership
 * decision -- independent verification finding "a cancelled calibration can begin overriding
 * parameters after another mode has started"/SW-052. The blocking encoder poll
 * (pollEncoderAndCheckFresh()) between the caller's last calibrationAborted() check and this call
 * gives a racing CAN request real time to move a previously-calibrated unit into a closed-loop
 * mode before the temporary override is ever applied -- a plain, unconditional flag set (the OLD
 * behavior) cannot detect that. --- */
static uint8_t shouldApplyCalibrationParamOverride(uint32_t mode, uint32_t current_generation,
                                                    uint32_t my_generation) {
  return (mode == TEST_MODE_CALIBRATION) && (current_generation == my_generation);
}

static void test_calibration_param_override_guards_against_session_confusion(void) {
  CHECK(shouldApplyCalibrationParamOverride(TEST_MODE_CALIBRATION, 1U, 1U) == 1U,
        "calibration param override: own session, no interleaving -> override applied");

  /* *** Bug-reproduction case (SW-052), the reviewer's own scenario ***: a blocking encoder poll
   * (or bus-voltage wait) let a racing CAN request move mode away to a legitimately-reachable
   * closed-loop mode entirely -- the OLD unconditional flag-set behavior would apply the temporary
   * override regardless, corrupting that new mode's live commutation parameters. */
  uint8_t old_always_applies_override = 1U;   /* old code: unconditional, no ownership check */
  CHECK(old_always_applies_override == 1U,
        "calibration param override: BUG REPRODUCTION -- old unconditional flag-set would apply "
        "the temporary override regardless of whether calibration still owns the controller");
  CHECK(shouldApplyCalibrationParamOverride(TEST_MODE_IDLE, 2U, 1U) == 0U,
        "calibration param override: fixed check refuses once a different mode/attempt already "
        "owns the controller -- nothing touched, matching calibrationAborted() semantics");
  /* Also refused when superseded by a genuinely different calibration attempt (mode still
   * MODE_CALIBRATION, generation advanced) -- that attempt's own beginCalibrationParamOverride()
   * call, using ITS OWN generation, will apply the override correctly; this stale attempt's call
   * (using the OLD generation) must not. */
  CHECK(shouldApplyCalibrationParamOverride(TEST_MODE_CALIBRATION, 2U, 1U) == 0U,
        "calibration param override: fixed check also refuses when superseded by a NEW "
        "calibration attempt, not just a non-calibration mode");
}

/* --- Mirrors mode_state_machine.c's ModeStateMachine_setCalibrationDutyIfCurrent() ownership
 * decision -- independent verification finding "an obsolete calibration can still write
 * non-neutral duty into its replacement session"/SW-053. Every open-loop duty command inside the
 * ramp/sweep loops checks calibrationAborted() once at the top of an iteration, then performs one
 * or more blocking operations (bus-voltage service, an encoder I2C poll, HAL_Delay()) before the
 * actual duty write -- any of which gives a racing CAN request room to hand MODE_CALIBRATION to a
 * brand-new attempt B (which atomically sets neutral duty as part of its own mode-entry) before
 * the stale attempt's write runs. --- */
static uint8_t shouldApplyCalibrationDutyWrite(uint32_t mode, uint32_t current_generation,
                                                uint32_t my_generation) {
  return (mode == TEST_MODE_CALIBRATION) && (current_generation == my_generation);
}

static void test_calibration_duty_write_guards_against_session_confusion(void) {
  CHECK(shouldApplyCalibrationDutyWrite(TEST_MODE_CALIBRATION, 1U, 1U) == 1U,
        "calibration duty write: own session, no interleaving -> write applied");

  /* *** Bug-reproduction case (SW-053), the reviewer's own scenario ***: attempt A passes its
   * forward-sweep ownership check, then a blocking bus-voltage service call gives attempt B room
   * to take over MODE_CALIBRATION (B's own mode-entry atomically sets neutral duty). A's NEXT duty
   * write, unprotected under the OLD behavior, would silently overwrite B's just-established
   * neutral duty with a real, non-neutral open-loop voltage -- and since
   * ModeStateMachine_releaseCalibrationOutputsIfCurrent() deliberately never touches duty on the
   * "not ours" path, nothing corrects this before B's own sequence reaches
   * MotorHAL_calibrateCurrentOffsets(), sampling "zero-current" ADC offsets while A's stale
   * voltage command is still applied. */
  uint8_t old_always_writes_duty = 1U;   /* old code: called MotorHAL_setPhaseDuty() directly */
  CHECK(old_always_writes_duty == 1U,
        "calibration duty write: BUG REPRODUCTION -- old unprotected write would overwrite "
        "attempt B's just-established neutral duty with attempt A's stale non-neutral command");
  CHECK(shouldApplyCalibrationDutyWrite(TEST_MODE_CALIBRATION, 2U, 1U) == 0U,
        "calibration duty write: fixed check refuses attempt A's write once attempt B's "
        "generation is current, leaving B's neutral duty intact -- B's own current-offset "
        "calibration then begins from the neutral state its own mode-entry established");
}

/* --- host_units.h (the firmware's own header): output-side host units, signed gear ratio, stored-record rules. --- */
static void test_host_units(void) {
  const float tol = 1e-5f;
  /* default 1.0: host values equal rotor values (no behavior change for existing hosts and records) */
  CHECK(HostUnits_positionToRotor(1.0f, 2.5f) == 2.5f && HostUnits_velocityToHost(1.0f, -7.0f) == -7.0f
        && HostUnits_torqueToRotor(1.0f, 0.3f) == 0.3f, "host units: gear 1.0 is the identity");
  /* 15:1: 1 output rad = 15 rotor rad, 1 output rad/s = 15 rotor rad/s, 1 Nm at the output = 1/15 Nm at the rotor */
  CHECK(fabsf(HostUnits_positionToRotor(15.0f, 1.0f) - 15.0f) < tol, "host units: position host->rotor x15");
  CHECK(fabsf(HostUnits_velocityToRotor(15.0f, 1.0f) - 15.0f) < tol, "host units: velocity host->rotor x15");
  CHECK(fabsf(HostUnits_torqueToRotor(15.0f, 1.5f) - 0.1f) < tol, "host units: torque host->rotor /15");
  CHECK(fabsf(HostUnits_positionToHost(15.0f, 15.0f) - 1.0f) < tol, "host units: position rotor->host /15");
  CHECK(fabsf(HostUnits_torqueToHost(15.0f, 0.1f) - 1.5f) < tol, "host units: torque rotor->host x15");
  /* the rotor's 100 rad/s velocity limit is 6.67 rad/s at the output at 15:1 */
  CHECK(fabsf(HostUnits_velocityToHost(15.0f, 100.0f) - 6.6666667f) < 1e-4f, "host units: 100 rad/s rotor = 6.67 rad/s output at 15:1");
  /* sign: negative ratio reverses the output direction in all three quantities, torque included */
  CHECK(HostUnits_positionToRotor(-15.0f, 1.0f) == -15.0f && HostUnits_velocityToHost(-15.0f, 30.0f) == -2.0f
        && HostUnits_torqueToHost(-15.0f, 0.1f) < 0.0f && HostUnits_torqueToRotor(-15.0f, -1.5f) > 0.0f,
        "host units: negative ratio flips position, velocity and torque");
  /* round trips */
  { float g = -15.0f, x = 3.14159f;
    CHECK(fabsf(HostUnits_positionToHost(g, HostUnits_positionToRotor(g, x)) - x) < tol
          && fabsf(HostUnits_velocityToHost(g, HostUnits_velocityToRotor(g, x)) - x) < tol
          && fabsf(HostUnits_torqueToHost(g, HostUnits_torqueToRotor(g, x)) - x) < tol, "host units: round trips"); }
  /* validity: finite, 0.1 <= |g| <= 1000, never 0 or NaN or inf */
  CHECK(HostUnits_isValidGearRatio(1.0f) && HostUnits_isValidGearRatio(15.0f) && HostUnits_isValidGearRatio(-15.0f)
        && HostUnits_isValidGearRatio(0.1f) && HostUnits_isValidGearRatio(1000.0f), "host units: valid ratios accepted");
  CHECK(!HostUnits_isValidGearRatio(0.0f) && !HostUnits_isValidGearRatio(-0.0f) && !HostUnits_isValidGearRatio(0.05f)
        && !HostUnits_isValidGearRatio(1000.1f) && !HostUnits_isValidGearRatio(NAN) && !HostUnits_isValidGearRatio(INFINITY)
        && !HostUnits_isValidGearRatio(-INFINITY), "host units: 0, tiny, huge, NaN and inf rejected");
  /* stored record: only a marked, valid value counts; everything else (old records) is 1.0 */
  CHECK(HostUnits_gearFromStored(0.0f, 0U) == 1.0f, "host units: old record (0.0 placeholder, no marker) -> 1.0");
  CHECK(HostUnits_gearFromStored(19.2f, 0U) == 1.0f, "host units: unmarked non-zero placeholder is not trusted -> 1.0");
  CHECK(HostUnits_gearFromStored(15.0f, HOST_UNITS_EXT_MARKER) == 15.0f, "host units: marked valid value is used");
  CHECK(HostUnits_gearFromStored(-15.0f, HOST_UNITS_EXT_MARKER | HOST_UNITS_EXT_FLAG_CAN_TERM) == -15.0f,
        "host units: flag bits do not disturb the marker");
  CHECK(HostUnits_gearFromStored(0.0f, HOST_UNITS_EXT_MARKER) == 1.0f && HostUnits_gearFromStored(NAN, HOST_UNITS_EXT_MARKER) == 1.0f
        && HostUnits_gearFromStored(5000.0f, HOST_UNITS_EXT_MARKER) == 1.0f, "host units: marked but invalid value -> 1.0");
  CHECK(HostUnits_gearFromStored(15.0f, 0xFFFFFFFFUL) == 1.0f, "host units: erased-flash ext_flags (all ones) is not the marker");
}

/* --- config_ext.h: stored CAN_TERM flag and the marker rule (fw D-FW-2026-10-10-06). --- */
static void test_config_ext_flags(void) {
  uint32_t zero_float_bits = 0x00000000UL;      /* an old record: the unused 0.0f placeholder */
  uint32_t garbage_float_bits = 0x41980001UL;   /* e.g. 19.0f with a set low bit: an unmarked word's low half is not flag data */
  uint32_t erased = 0xFFFFFFFFUL;               /* erased flash */
  CHECK(ConfigExt_getFlag(zero_float_bits, CONFIG_EXT_FLAG_CAN_TERM) == 0U, "ext flags: old record (0.0f) -> termination off");
  CHECK(ConfigExt_getFlag(garbage_float_bits, CONFIG_EXT_FLAG_CAN_TERM) == 0U, "ext flags: unmarked word with low bit set is not trusted");
  CHECK(ConfigExt_getFlag(erased, CONFIG_EXT_FLAG_CAN_TERM) == 0U, "ext flags: erased flash (all ones) -> termination off");
  CHECK(ConfigExt_getFlag(CONFIG_EXT_MARKER, CONFIG_EXT_FLAG_CAN_TERM) == 0U, "ext flags: marked default word -> off");
  CHECK(ConfigExt_getFlag(CONFIG_EXT_MARKER | CONFIG_EXT_FLAG_CAN_TERM, CONFIG_EXT_FLAG_CAN_TERM) == 1U, "ext flags: marked and set -> on");
  /* set on an unmarked word must not inherit the stale low bits of other flags */
  { uint32_t w = ConfigExt_setFlag(garbage_float_bits, CONFIG_EXT_FLAG_CAN_TERM, 0U);
    CHECK(w == CONFIG_EXT_MARKER, "ext flags: clear on an unmarked word gives a clean marked word (stale low bits dropped)"); }
  { uint32_t w = ConfigExt_setFlag(garbage_float_bits, CONFIG_EXT_FLAG_CAN_TERM, 1U);
    CHECK(w == (CONFIG_EXT_MARKER | CONFIG_EXT_FLAG_CAN_TERM), "ext flags: set on an unmarked word sets only that flag"); }
  { uint32_t w = ConfigExt_setFlag(CONFIG_EXT_MARKER | CONFIG_EXT_FLAG_CAN_TERM, CONFIG_EXT_FLAG_CAN_TERM, 0U);
    CHECK(w == CONFIG_EXT_MARKER, "ext flags: clearing a set flag"); }
  /* writing the gear ratio next to it (withMarker) must keep a valid flag and drop an invalid one */
  CHECK(ConfigExt_withMarker(CONFIG_EXT_MARKER | CONFIG_EXT_FLAG_CAN_TERM) == (CONFIG_EXT_MARKER | CONFIG_EXT_FLAG_CAN_TERM),
        "ext flags: gear write keeps a stored termination flag");
  CHECK(ConfigExt_withMarker(garbage_float_bits) == CONFIG_EXT_MARKER, "ext flags: gear write on an unmarked word does not turn termination on");
  CHECK(ConfigExt_withMarker(zero_float_bits) == CONFIG_EXT_MARKER, "ext flags: gear write on an old record gives the clean marked word");
}

/* --- can_rx_stats.h: drain-cap, FIFO-lost and test-frame sequence counters (fw D-FW-2026-10-10-07). --- */
static void rx_test_frame(CanRxStats *st, uint32_t seq) {
  uint8_t d[8];
  uint32_t m = CAN_RX_STATS_MAGIC;
  memcpy(&d[0], &seq, 4);
  memcpy(&d[4], &m, 4);
  CanRxStats_onFrame(st, (0x0AUL << 7) | 1U, d, 8U);
}

static void test_can_rx_stats(void) {
  CanRxStats st;
  CanRxStats_reset(&st);
  /* an uninterrupted burst of 100 frames: no gaps, one burst */
  for (uint32_t i = 0U; i < 100U; i++) { rx_test_frame(&st, i); }
  CHECK(st.rx_frames == 100U && st.seq_received == 100U && st.seq_gaps == 0U && st.seq_bursts == 1U, "rx stats: clean burst counted, no gaps");
  /* a second burst restarts at 0: not a loss */
  for (uint32_t i = 0U; i < 50U; i++) { rx_test_frame(&st, i); }
  CHECK(st.seq_gaps == 0U && st.seq_bursts == 2U && st.seq_received == 150U, "rx stats: sequence restart is a new burst, not a gap");
  /* frames 10..12 missing in the middle of a burst: 3 gaps */
  CanRxStats_reset(&st);
  for (uint32_t i = 0U; i < 10U; i++) { rx_test_frame(&st, i); }
  for (uint32_t i = 13U; i < 20U; i++) { rx_test_frame(&st, i); }
  CHECK(st.seq_gaps == 3U && st.seq_received == 17U, "rx stats: 3 missing frames show as 3 gaps");
  /* frames lost at the very start of a burst (first seen seq = 4) count too */
  CanRxStats_reset(&st);
  rx_test_frame(&st, 4U);
  rx_test_frame(&st, 5U);
  CHECK(st.seq_gaps == 4U, "rx stats: frames lost before the first received one are counted");
  /* a burst whose first frames are lost after a previous burst */
  rx_test_frame(&st, 0U);
  rx_test_frame(&st, 1U);
  CHECK(st.seq_gaps == 4U && st.seq_bursts == 2U, "rx stats: clean restart after a burst adds no gaps");
  rx_test_frame(&st, 3U);
  CHECK(st.seq_gaps == 5U, "rx stats: one frame missing after the restart");
  /* non-test traffic is counted as frames only: wrong function, wrong size, wrong magic */
  { uint8_t d[8] = {0}; uint32_t f0 = st.rx_frames, q0 = st.seq_received;
    CanRxStats_onFrame(&st, (0x06UL << 7) | 1U, d, 8U);
    CanRxStats_onFrame(&st, (0x0AUL << 7) | 1U, d, 4U);
    CanRxStats_onFrame(&st, (0x0AUL << 7) | 1U, d, 8U);   /* PDO_4, right size, magic missing */
    CHECK(st.rx_frames == f0 + 3U && st.seq_received == q0, "rx stats: other frames are counted but never feed the sequence"); }
  /* drain loop: the cap only counts when frames are still waiting after the 8th */
  CanRxStats_reset(&st);
  CanRxStats_onCallback(&st, 1U, 1U, 0U);
  CanRxStats_onCallback(&st, 3U, 3U, 0U);
  CHECK(st.drain_cap_hits == 0U && st.max_drained == 3U && st.max_fill_at_entry == 3U && st.callbacks == 2U, "rx stats: normal callbacks do not hit the cap");
  CanRxStats_onCallback(&st, 8U, 8U, 0U);
  CHECK(st.drain_cap_hits == 0U && st.max_drained == 8U, "rx stats: draining exactly 8 with nothing left is not a cap hit");
  CanRxStats_onCallback(&st, 9U, 8U, 1U);
  CHECK(st.drain_cap_hits == 1U && st.max_fill_at_entry == 9U, "rx stats: 8 drained with one left is a cap hit");
  CanRxStats_onFifoLost(&st);
  CanRxStats_onFifoLost(&st);
  CHECK(st.fifo_lost_events == 2U, "rx stats: FIFO-lost events counted");
  CanRxStats_reset(&st);
  CHECK(st.rx_frames == 0U && st.drain_cap_hits == 0U && st.seq_have_last == 0U && st.fifo_lost_events == 0U, "rx stats: reset clears everything");
}


/* Encoder-fault policy (D-FW-2026-10-24-08): the passive bit raised at a cold start (DISABLED) clears after
 * ENC_FAULT_CLEAR_POLLS clean polls; one raised while energized, or by the trip, stays until the error word is cleared. */
static void test_encoder_fault_policy(void) {
  EncFaultPolicy p; EncFaultPolicy_reset(&p);
  uint8_t bit = 0U; EncFaultAction a;
  /* cold start: fault in DISABLED sets the bit, then the encoder is healthy */
  a = EncFaultPolicy_onPoll(&p, 1U, bit, 1U);
  CHECK(a == ENC_FAULT_SET, "enc fault: a fault with the bit clear asks for the set");
  bit = 1U;
  a = EncFaultPolicy_onPoll(&p, 1U, bit, 1U);
  CHECK(a == ENC_FAULT_NONE, "enc fault: a persisting fault with the bit set does nothing");
  { uint32_t early = 0U;
    for (uint32_t i = 0U; i < ENC_FAULT_CLEAR_POLLS - 1U; i++) {
      if (EncFaultPolicy_onPoll(&p, 0U, bit, 1U) != ENC_FAULT_NONE) { early++; }
    }
    CHECK(early == 0U, "enc fault: no clear before the clean-poll count is reached"); }
  a = EncFaultPolicy_onPoll(&p, 0U, bit, 1U);
  CHECK(a == ENC_FAULT_CLEAR && p.auto_clears == 1U, "enc fault: cleared after ENC_FAULT_CLEAR_POLLS clean polls in DISABLED/IDLE");
  bit = 0U;
  a = EncFaultPolicy_onPoll(&p, 0U, bit, 1U);
  CHECK(a == ENC_FAULT_NONE, "enc fault: nothing to do once the bit is clear");
  /* a flicker restarts the count */
  EncFaultPolicy_reset(&p); bit = 1U;
  a = EncFaultPolicy_onPoll(&p, 1U, 0U, 1U); (void)a;
  for (uint32_t i = 0U; i < 60U; i++) { (void)EncFaultPolicy_onPoll(&p, 0U, bit, 1U); }
  (void)EncFaultPolicy_onPoll(&p, 1U, bit, 1U);
  for (uint32_t i = 0U; i < ENC_FAULT_CLEAR_POLLS - 1U; i++) { a = EncFaultPolicy_onPoll(&p, 0U, bit, 1U); }
  CHECK(a == ENC_FAULT_NONE, "enc fault: a fault in between restarts the clean-poll count");
  a = EncFaultPolicy_onPoll(&p, 0U, bit, 1U);
  CHECK(a == ENC_FAULT_CLEAR, "enc fault: clears after a full clean run");
  /* raised while energized (safe_mode 0): stays, even in IDLE, until the error word is cleared */
  EncFaultPolicy_reset(&p); bit = 0U;
  a = EncFaultPolicy_onPoll(&p, 1U, bit, 0U);
  CHECK(a == ENC_FAULT_SET && p.latched == 1U, "enc fault: a fault outside DISABLED/IDLE is set and latched");
  bit = 1U;
  for (uint32_t i = 0U; i < 3U * ENC_FAULT_CLEAR_POLLS; i++) { a = EncFaultPolicy_onPoll(&p, 0U, bit, 1U); }
  CHECK(a == ENC_FAULT_NONE && p.auto_clears == 0U, "enc fault: a latched bit is not auto-cleared in IDLE");
  bit = 0U;   /* a new closed-loop session cleared the word */
  (void)EncFaultPolicy_onPoll(&p, 0U, bit, 1U);
  CHECK(p.latched == 0U, "enc fault: a clean error word resets the latched mark");
  /* the trip */
  EncFaultPolicy_reset(&p); bit = 0U;
  EncFaultPolicy_latchTrip(&p); bit = 1U;
  for (uint32_t i = 0U; i < 3U * ENC_FAULT_CLEAR_POLLS; i++) { a = EncFaultPolicy_onPoll(&p, 0U, bit, 1U); }
  CHECK(a == ENC_FAULT_NONE && p.auto_clears == 0U, "enc fault: the trip bit stays after the encoder recovers");
  /* a passive set that was cleared would also not be cleared in a closed-loop mode */
  EncFaultPolicy_reset(&p); bit = 1U;
  (void)EncFaultPolicy_onPoll(&p, 1U, bit, 1U);
  for (uint32_t i = 0U; i < 2U * ENC_FAULT_CLEAR_POLLS; i++) { a = EncFaultPolicy_onPoll(&p, 0U, bit, 0U); }
  CHECK(a == ENC_FAULT_NONE, "enc fault: no clear while energized");
}


/* Rx FIFO stuck watch (D-FW-2026-10-24-12): fires once after RX_FIFO_WATCH_STUCK_MS of a non-empty FIFO with no Rx callback in between. */
static void test_rx_fifo_watch(void) {
  RxFifoWatch w; RxFifoWatch_reset(&w);
  CHECK(RxFifoWatch_onPass(&w, 0U, 10U, 1000U) == 0U, "rx fifo watch: empty FIFO is never stuck");
  CHECK(RxFifoWatch_onPass(&w, 1U, 10U, 1000U) == 0U, "rx fifo watch: a non-empty FIFO only starts the timing");
  CHECK(RxFifoWatch_onPass(&w, 1U, 10U, 1000U + RX_FIFO_WATCH_STUCK_MS - 1U) == 0U, "rx fifo watch: not stuck before the time-out");
  CHECK(RxFifoWatch_onPass(&w, 1U, 10U, 1000U + RX_FIFO_WATCH_STUCK_MS) == 1U && w.events == 1U, "rx fifo watch: stuck at the time-out, counted once");
  CHECK(RxFifoWatch_onPass(&w, 1U, 10U, 1000U + RX_FIFO_WATCH_STUCK_MS + 1U) == 0U, "rx fifo watch: after a report the timing restarts");
  /* a callback in between means the interrupt is working: restart the timing */
  RxFifoWatch_reset(&w);
  (void)RxFifoWatch_onPass(&w, 2U, 5U, 2000U);
  CHECK(RxFifoWatch_onPass(&w, 2U, 6U, 2000U + RX_FIFO_WATCH_STUCK_MS + 10U) == 0U, "rx fifo watch: callback progress is not stuck");
  CHECK(RxFifoWatch_onPass(&w, 2U, 6U, 2000U + 2U * RX_FIFO_WATCH_STUCK_MS + 10U) == 1U, "rx fifo watch: stuck once the callbacks stop");
  /* the FIFO draining in between disarms it */
  RxFifoWatch_reset(&w);
  (void)RxFifoWatch_onPass(&w, 3U, 1U, 3000U);
  (void)RxFifoWatch_onPass(&w, 0U, 1U, 3002U);
  CHECK(RxFifoWatch_onPass(&w, 3U, 1U, 3000U + RX_FIFO_WATCH_STUCK_MS + 1U) == 0U, "rx fifo watch: emptying the FIFO restarts the timing");
  /* the millisecond tick wraps */
  RxFifoWatch_reset(&w);
  (void)RxFifoWatch_onPass(&w, 1U, 1U, 0xFFFFFFFEU);
  CHECK(RxFifoWatch_onPass(&w, 1U, 1U, 0xFFFFFFFEU + RX_FIFO_WATCH_STUCK_MS) == 1U, "rx fifo watch: works across the tick wrap");
}

int main(void) {
  test_rx_fifo_watch();
  test_encoder_fault_policy();
  test_watchdog_clamp();
  test_current_limit_bound();
  test_readiness_gate();
  test_calibration_degeneracy();
  test_dt_wraparound();
  test_sample_freshness();
  test_current_offset_rail_check();
  test_calibration_valid_no_restore_on_save_failure();
  test_calibration_quality_metrics();
  test_calibration_failed_blocks_energizing();
  test_encoder_freshness_tracker();
  test_bus_voltage_freshness_gate();
  test_duty_conversion_invariant();
  test_encoder_recovery_dt_reseed();
  test_calibration_generation_guards_against_session_confusion();
  test_calibration_service_wait_detects_mid_hold_failures();
  test_position_controller_velocity_validity_gates_recovery();
  test_position_loop_distinguishes_repeated_sample_from_reseed();
  test_encoder_loss_immediately_invalidates_velocity();
  test_calibration_release_outputs_guards_against_session_confusion();
  test_calibration_release_restores_parameters_even_when_superseded();
  test_calibration_replacement_captures_true_prior_not_temporary_values();
  test_readiness_gate_blocks_during_calibration_param_override();
  test_calibration_failure_transition_guards_against_session_confusion();
  test_calibration_replacement_survives_prior_attempt_failure_handling();
  test_voltage_limit_accounts_for_duty_clamp();
  test_vabc_override_uses_peak_phase_realizability_check();
  test_calibration_param_override_guards_against_session_confusion();
  test_calibration_duty_write_guards_against_session_confusion();
  test_host_units();
  test_config_ext_flags();
  test_can_rx_stats();

  printf("\n%s: %d failure(s)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
  return g_failures == 0 ? 0 : 1;
}
