# Software issues index

Built 2026-09-26. One line per issue; read only the entry you need.

| ID | Severity | Status | Title | File |
|---|---|---|---|---|
| SW-005 | Medium | Fixed and verified on board 2 (HW-007 pass, 2026-10-09) | Encoder timestamp resolution | software_issues.md |
| SW-008 | High (if it  | Deferred; clear-on-re-entry done (D-FW-2026-10-09-18), blocking semantics still the Owner's | Blocking-fault precedence | software_issues.md |
| SW-012 | Medium | Fixed (partial) — see `docs/hardware_val | Calibration-result quality | software_issues.md |
| SW-014 | Low (residua | Fixed (collision, prior commit); residua | Error-state concurrency | software_issues.md |
| SW-020 | Medium / **C | FIXED (reverses SW-007's earlier disposi | calibration_valid left true in RAM after a failed persistence (finding E, supersedes SW-00 | software_issues.md |
| SW-025 | High / **Con | FIXED (scoped to `FocController_tick()`' | Frozen encoder sample re-reads as "fresh" after a full DWT wrap (finding 3) | software_issues.md |
| SW-027 | High / **Con | FIXED (revises SW-020 — see the note add | Calibration rollback restores the flag but not the underlying persisted state (finding 5,  | software_issues.md |
| SW-030 | Medium / **C | FIXED (diagnostic distinction only — see | ADC regular-group recovery failure indistinguishable from an ordinary timeout (finding 8) | software_issues.md |
| SW-035 | High / **Con | FIXED (velocity/integrator corruption) — | Encoder recovery still computed elapsed time across an arbitrarily long dropout | software_issues.md |
| SW-036 | Medium / **C | PARTIALLY FIXED; escalation path tested (HW-016, 2026-10-09) | ADC recovery failure distinguished internally but never retained/exposed | software_issues.md |
| SW-041 | Medium / **C | FIXED (observability only — see Owner de | ADC recovery-failure history was overwritten by the next start failure | software_issues.md |
| SW-001 | High | Fixed. | Per-boot current-offset readiness | software_issues_archive.md |
| SW-002 | High | Fixed. | Continuous encoder fault response | software_issues_archive.md |
| SW-003 | High | Fixed. | Bus-voltage polling in the TIM1 ISR | software_issues_archive.md |
| SW-004 | Medium | Fixed. | Encoder sample coherence | software_issues_archive.md |
| SW-006 | High | Fixed. | Flash operation during calibration | software_issues_archive.md |
| SW-007 | Low | Rejected (as a required code change) — b | Calibration-valid state after save failure | software_issues_archive.md |
| SW-009 | Medium | Fixed. | PWM HAL return values | software_issues_archive.md |
| SW-010 | Medium | Fixed. | CAN initialization handling | software_issues_archive.md |
| SW-011 | Medium | Fixed. | Configuration validation | software_issues_archive.md |
| SW-013 | Medium | Fixed. | CAN receive validation | software_issues_archive.md |
| SW-015 | High / **Con | FIXED | Bus-voltage servicing held PRIMASK across a HAL_GetTick()-based timeout | software_issues_archive.md |
| SW-016 | Critical / * | FIXED | HAL_ADC_Stop() could abort the injected (phase-current) ADC group and disable ADC1 (new de | software_issues_archive.md |
| SW-017 | Critical / * | FIXED | DWT microsecond timestamp wraparound regression (finding B) | software_issues_archive.md |
| SW-018 | High / **Con | FIXED | Encoder sample staleness not enforced (finding C) | software_issues_archive.md |
| SW-019 | High / **Con | FIXED | PWM-disable failure not confirmed before flash write (finding D) | software_issues_archive.md |
| SW-021 | High / **Con | FIXED | Current-offset calibration accepted any result unconditionally (finding F) | software_issues_archive.md |
| SW-022 | Medium / **C | FIXED | CAN RX failures unreported; redundant notification re-arm; no FIFO drain (finding H) | software_issues_archive.md |
| SW-023 | Critical / * | FIXED | Voltage applied to the motor after current-offset calibration fails (finding 1) | software_issues_archive.md |
| SW-024 | Critical / * | FIXED | Flash operation / CAN mode-change check-then-act race (finding 2) | software_issues_archive.md |
| SW-026 | High / **Con | FIXED | Bus-voltage acquisition failure ignored by every caller (finding 4) | software_issues_archive.md |
| SW-028 | Medium / **C | FIXED | Voltage-to-duty conversion halved the requested phase-voltage difference (finding 6) | software_issues_archive.md |
| SW-029 | High / **Con | FIXED | Unhealthy/stale encoder sample reached PositionController's internal state before output s | software_issues_archive.md |
| SW-031 | High / **Con | FIXED | `MODE_DAMPING` bypassed the flash-operation inhibit added by SW-024 | software_issues_archive.md |
| SW-032 | Critical / * | FIXED | Calibration's own flash save did not acquire the SW-024 flash-op reservation | software_issues_archive.md |
| SW-033 | High / **Con | FIXED | Bus-voltage freshness reaccepted a frozen reading after DWT counter wrap | software_issues_archive.md |
| SW-034 | High / **Con | FIXED | Calibration used unchecked/unrefreshed bus voltage at startup and throughout its sweep | software_issues_archive.md |
| SW-037 | Critical / * | FIXED | Calibration could reserve flash after a different calibration session re-enabled PWM | software_issues_archive.md |
| SW-038 | High / **Con | FIXED | Controller resets ran after the flash inhibit was released, racing the 10kHz control ISR | software_issues_archive.md |
| SW-039 | High / **Con | FIXED | Calibration held energized, unmonitored 100-500 ms settling intervals | software_issues_archive.md |
| SW-040 | High / **Con | FIXED | Encoder recovery avoided the false delta but resumed control using stale velocity and inte | software_issues_archive.md |
| SW-042 | High / **Con | FIXED | Normal repeated encoder samples interrupted position/velocity output | software_issues_archive.md |
| SW-043 | High / **Con | FIXED | Encoder loss did not immediately invalidate the velocity-ready flag | software_issues_archive.md |
| SW-044 | High / **Con | FIXED | A failed pre-sweep settling check could still start the forward calibration sweep | software_issues_archive.md |
| SW-045 | High / **Con | FIXED | Superseded calibration could still change the replacement session's outputs (previously re | software_issues_archive.md |
| SW-046 | High / **Con | FIXED | Rejected calibration completion could leave the temporary zero flux offset active (previou | software_issues_archive.md |
| SW-047 | Medium / **C | FIXED | Controller voltage limit did not account for the final duty clamp | software_issues_archive.md |
| SW-048 | High / **Con | FIXED | Replacement calibration inherited temporary parameters from the cancelled attempt (previou | software_issues_archive.md |
| SW-049 | High / **Con | FIXED | Closed-loop operation could begin before cancelled calibration restored parameters | software_issues_archive.md |
| SW-050 | High / **Con | FIXED | Failed calibration could still force a replacement session into IDLE (already acknowledged | software_issues_archive.md |
| SW-051 | Medium / **C | FIXED | The corrected voltage limit still did not protect raw ABC override from clipping | software_issues_archive.md |
| SW-052 | High / **Con | FIXED | A cancelled calibration could begin overriding parameters after another mode had started | software_issues_archive.md |
| SW-053 | High / **Con | FIXED | An obsolete calibration could still write non-neutral duty into its replacement session | software_issues_archive.md |
