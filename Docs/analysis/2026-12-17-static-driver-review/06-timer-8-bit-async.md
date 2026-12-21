# 06 — Timer_8_bit_async driver (`Drivers/Timers/Timer_8_bit_async/`)

Static review of `inc/timer_8_bit_async.h`, `inc/timer_8_bit_async_reg.h`,
`src/timer_8_bit_async.c` (Timer2, async clock capable) and `Tests/`. Findings sorted
by severity.

> **Update 2026-12-18** — a fix pass has been applied on branch `timer_fixes_after_analysis`
> (one commit per CRITICAL/MAJOR finding). Each finding below carries a `Status` line:
> **FIXED** (with the commit hash and, where applicable, the GitHub issue) or **OPEN**
> (MINOR findings, deferred to a follow-up pass). The review text itself is the original
> 2026-12-17 snapshot and is left unchanged.

> **Follow-up 2026-12-19**: the C/M code fixes are present on `main`, with two
> qualifications. **T8A-C1 severity is reinterpreted as MAJOR** for the same
> bounded-wrong-waveform reason as T8-C1; its stable ID is unchanged.
> **T8A-M3 is PARTIAL / HARDWARE VALIDATION REQUIRED**, not unconditionally
> FIXED: AS2/EXCLK and PSRASY writes exist, but the current sequence sets AS2
> before subsequent timer-register writes and does not demonstrate the required
> synchronization waits. The flat stub cannot validate that timing.
>
> A new follow-up finding, **T8A-C3**, is added below for the unchecked public
> `timer_8_bit_async_prescaler_from_value` pointer.

> **Transverse NULL/OOB pass 2026-12-19** (branch `flat_oob_memory_sanity_fixes`,
> 12 code/test commits on top of `main` at `2008257`, not merged at the time of
> this note): **T8A-C3** is **FIXED IN CODE** in `e1287a9` — see the status line on
> the finding below. No other finding in this file is reclassified; the T8A-C1
> severity reinterpretation and the T8A-M3 PARTIAL / HARDWARE VALIDATION REQUIRED
> qualification above are unchanged. Evidence is host-test only (19 Timer_8_bit_async
> tests); no hardware-in-the-loop validation.

> **Test-order addendum — 2026-12-21**: the separate seed-4 dependency is fixed
> in `a7c9c5f` on branch `i2c_driver_fixes_after_analysis`. `guard_null_handle`
> now uses `Timer8BitAsyncFixture`, whose `SetUp()` erases register stubs and
> clears init states before every test. The previous failure came from
> `guard_reg_busy` leaving ASSR busy bits set for a later non-fixture test; no
> production timer code changed. All 19 tests pass with shuffled seeds 1–20.
> T8A-M3 and the other hardware-validation qualifications above are unchanged.

## CRITICAL

### T8A-C1 — Same WGM2 operator-precedence bug as Timer_8_bit (current severity: MAJOR)
- **Status (2026-12-18)**: FIXED — commit `7d2381e` (issue #39). Parenthesized as
  `((waveform & (1U << 2U)) << 1U)`; test covers all waveform modes incl. 5 and 7.
- **Refs**: `src/timer_8_bit_async.c:569`:
  `(waveform & (1U << 2U) << 1U)` = `waveform & 0x08` → WGM2 never written by the unitary
  setter; modes 5/7 broken. `write_config` (`:768`) uses the correct form.
  Test (`Tests/timer_8_bit_async_tests.cpp:415-419`) only uses a mode with bit 2 clear.

### T8A-C2 — No NULL checks on handle pointers, ASSR included (recalibrated from T8A-M4, second pass)
- **Status (2026-12-18)**: FIXED — commit `48e264f` (together with T8A-M4).
  `check_handle()` (ASSR_REG included) is called by every public function before
  `check_reg_busy` dereferences ASSR. Test nulls out all handle fields. The optional
  GTCCR handle field added for T8A-M3 is named `GTCCR_REG` to avoid clashing with the
  `GTCCR` macro from `<avr/io.h>` on target builds (commit `d8c2697`, CI fix).
- **Refs**: handle fields dereferenced throughout `src/timer_8_bit_async.c` (e.g.
  `:146, 204, 279`); `check_reg_busy` dereferences `ASSR_REG` before any validation;
  `TIMER_ERROR_NULL_HANDLE` documented but never returned. CRITICAL per the current
  legend (NULL deref reachable from app config).
- **Suggested fix**: validate all handle pointers in every public function.

### T8A-C3 — Public `prescaler_from_value` dereferences an unchecked pointer (follow-up)
- **Status (2026-12-19)**: OPEN — CONFIRMED by direct reading of the public
  header and current source on `main`.
- **Status (2026-12-19, transverse branch `flat_oob_memory_sanity_fixes`)**:
  FIXED IN CODE — commit `e1287a9`. `timer_8_bit_async_prescaler_from_value` now
  returns the documented `TIMER8BIT_ASYNC_CLK_NO_CLOCK` sentinel when
  `input_prescaler` is NULL, before the lookup loop dereferences it. The public
  signature is preserved (sentinel return, not a new error-returning API), the
  NULL contract is documented in the header, and the sentinel name in the
  existing brief was corrected. Tests cover the lookup regressions; 19
  Timer_8_bit_async host tests in the executable. The six PWM/Timebase module
  prescaler stubs were aligned with the same NO_CLOCK NULL contract in `13a79c0`
  (test stubs only, no production behavior change). Host-test evidence only; no
  hardware-in-the-loop validation, and this does not prove the whole driver —
  other findings keep their status.
- **Refs**: `inc/timer_8_bit_async.h:464-470` (public API, no non-NULL
  precondition), `src/timer_8_bit_async.c:60-70` (the loop dereferences
  `input_prescaler` at line 64).
- **Impact**: `timer_8_bit_async_prescaler_from_value(NULL)` is reachable from
  application code and dereferences NULL. This is **CRITICAL** under the
  report's reachable-NULL-dereference rule; it is separate from handle validation.
- **Confidence / refutation**: CONFIRMED. A test using only non-NULL inputs does
  not refute it. Reclassification requires making the helper private or adding
  an explicit, enforced non-NULL contract.
- **Suggested fix**: provide a checked error-returning API (or a validated
  wrapper with an output parameter), and add a NULL regression test.

## MAJOR

### T8A-M1 — TIFR cleared by writing 0
- **Status (2026-12-18)**: FIXED — commit `ba82d04`. `write_config` now writes
  `TOV_MSK | OCFA_MSK | OCFB_MSK` (write-1-to-clear). Test asserts init writes the flag
  masks to TIFR.
- **Refs**: `src/timer_8_bit_async.c:751`: `*(handle->TIFR) = 0U;` — write-1-to-clear ignored.

### T8A-M2 — Double-init guard overwritten by reconfigure
- **Status (2026-12-18)**: FIXED — commit `461ceea`. `timer_8_bit_async_init` returns
  `TIMER_ERROR_ALREADY_INITIALISED` early. Test asserts the second init is rejected and
  that `reconfigure` still works afterwards.
- **Refs**: `src/timer_8_bit_async.c:852`.

### T8A-M3 — `clock_source` field is dead: AS2/EXCLK never written (fix partial; hardware validation required)
- **Status (2026-12-18)**: FIXED IN CODE — commit `40436ef` (field rename in
  `d8c2697`; hardware sequence unvalidated in the 2026-12-19 follow-up).
  `write_config` now selects AS2/EXCLK from `clock_source`, clearing AS2 first so EXCLK
  can be written (datasheet sequence), and `reconfigure` writes PSRASY through a new
  optional `GTCCR_REG` handle field to reset the async prescaler. Test covers external /
  internal selection and the PSRASY write.
- **Follow-up (2026-12-19)**: PARTIAL / HARDWARE VALIDATION REQUIRED. The
  register writes exist, but AS2 is set before subsequent timer-register writes
  and the required synchronization waits are not demonstrated. The host test
  does not validate that hardware sequence.
- **Refs**: `inc/timer_8_bit_async.h:~78` vs no write to ASSR anywhere in the `.c`
- External clock on TOSC1 is unreachable despite the API. `check_reg_busy`
  (`~:185`) is a plus over the sync driver, but the AS2-active + external-clock write
  sequence (clear AS2 → wait → write → set AS2) is not handled; GTCCR/PSRASY is never
  used (no prescaler reset before reconfiguration).

### T8A-M4 — No NULL checks on handle pointers (ASSR included)
- **Status (2026-12-18)**: FIXED — commit `48e264f` (together with T8A-C2): handle check
  runs before `check_reg_busy`, and the `compute_*` helpers got NULL checks plus
  zero-frequency guards.
- `check_reg_busy` dereferences `ASSR_REG` before any validation;
  `compute_*` helpers dereference their pointer args unchecked.

## MINOR

- **T8A-N1** ASSR/GTCCR bit definitions themselves are datasheet-conformant
  (TCR2BUB=0 … EXCLK=6, PSRASY=1); Timer2 prescaler table (1/8/32/64/128/256/1024)
  matches CS22:CS00.
  - **Status (2026-12-18)**: CONFIRMED — informational note, no action needed.

## Untested areas
- NULL input to `timer_8_bit_async_prescaler_from_value` (new T8A-C3,
  follow-up 2026-12-19).
- Real TIFR write-1-to-clear semantics (M1 — hardware only; the flat-memory stub records
  the written value, which the fix-pass test asserts).
- **Update 2026-12-18** — now covered by tests after the fix pass: waveform modes 5/7 via
  the setter (C1); AS2/EXCLK external clock selection + PSRASY reset (M3); double init
  (M2); NULL handle fields incl. ASSR (C2/M4); NULL/zero compute parameters (M4);
  pre-clocked timer at init (CS bits cleared, commit `fb055ed`).
- **Update 2026-12-19 (transverse branch `flat_oob_memory_sanity_fixes`)** — now
  covered: NULL input to `timer_8_bit_async_prescaler_from_value` returns
  `TIMER8BIT_ASYNC_CLK_NO_CLOCK` (T8A-C3, fixed in `e1287a9`; lookup regressions
  tested). Real TIFR write-1-to-clear semantics (M1) remain hardware-only.
