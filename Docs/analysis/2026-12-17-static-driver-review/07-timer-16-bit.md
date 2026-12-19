# 07 — Timer_16_bit driver (`Drivers/Timers/Timer_16_bit/`)

Static review of `inc/timer_16_bit.h`, `inc/timer_16_bit_reg.h`, `src/timer_16_bit.c`
and `Tests/`. Findings sorted by severity.

> **Update 2026-12-18** — a fix pass has been applied on branch `timer_fixes_after_analysis`
> (one commit per CRITICAL/MAJOR finding). Each finding below carries a `Status` line:
> **FIXED** (with the commit hash) or **OPEN** (MINOR findings, deferred to a follow-up
> pass). The review text itself is the original 2026-12-17 snapshot and is left unchanged.

> **Follow-up 2026-12-19**: the C/M code fixes are present on `main`; N1 remains
> open. The original “12 handle pointers” wording was wrong: the handle has
> **13 fields**, and the current `check_handle()` validates all 13. The ICR
> modes are already exercised by tests; only invalid-range validation remains
> uncovered. A new follow-up finding, **T16-C2**, is added below for the
> unchecked public `timer_16_bit_prescaler_from_value` pointer.

> **Transverse NULL/OOB pass 2026-12-19** (branch `flat_oob_memory_sanity_fixes`,
> 12 code/test commits on top of `main` at `2008257`, not merged at the time of
> this note): **T16-C2** is **FIXED IN CODE** in `3bceb0b` — see the status line on
> the finding below. No other finding in this file is reclassified; N1 remains open
> and the invalid-range validation gap noted above is unchanged. Evidence is
> host-test only (20 Timer_16_bit tests); no hardware-in-the-loop validation.

## CRITICAL

### T16-C1 — No NULL checks on the 13 handle pointers (recalibrated from T16-M5, second pass)
- **Status (2026-12-18)**: FIXED — commit `45d9151` (together with the handle-pointer part
  of T16-M5). `check_handle()` validates all 13 handle fields in every public function.
  Test nulls out all handle fields and asserts each API returns `TIMER_ERROR_NULL_HANDLE`.
- **Refs**: handle fields dereferenced throughout `src/timer_16_bit.c` (e.g. `:186,
  261, 449`); `TIMER_ERROR_NULL_HANDLE` documented in `timer_16_bit.h` but never
  returned. A NULL field in the app `config.c` → deref of address 0. CRITICAL per the
  current legend.
- **Suggested fix**: validate all handle pointers in every public function.

### T16-C2 — Public `prescaler_from_value` dereferences an unchecked pointer (follow-up)
- **Status (2026-12-19)**: OPEN — CONFIRMED by direct reading of the public
  header and current source on `main`.
- **Status (2026-12-19, transverse branch `flat_oob_memory_sanity_fixes`)**:
  FIXED IN CODE — commit `3bceb0b`. `timer_16_bit_prescaler_from_value` now
  returns the documented `TIMER16BIT_CLK_NO_CLOCK` sentinel when
  `input_prescaler` is NULL, before the lookup loop dereferences it. The public
  signature is preserved (sentinel return, not a new error-returning API), the
  NULL contract is documented in the header, and the sentinel name in the
  existing brief was corrected. Tests cover the lookup regressions; 20
  Timer_16_bit host tests in the executable. The six PWM/Timebase module
  prescaler stubs were aligned with the same NO_CLOCK NULL contract in `13a79c0`
  (test stubs only, no production behavior change). Host-test evidence only; no
  hardware-in-the-loop validation, and this does not prove the whole driver —
  other findings keep their status.
- **Refs**: `inc/timer_16_bit.h:516-522` (public API, no non-NULL precondition),
  `src/timer_16_bit.c:57-67` (the loop dereferences `input_prescaler` at line 61).
- **Impact**: `timer_16_bit_prescaler_from_value(NULL)` is reachable from
  application code and dereferences NULL. This is **CRITICAL** under the
  report's reachable-NULL-dereference rule; it is separate from handle validation.
- **Confidence / refutation**: CONFIRMED. A test using only non-NULL inputs does
  not refute it. Reclassification requires making the helper private or adding
  an explicit, enforced non-NULL contract.
- **Suggested fix**: provide a checked error-returning API (or a validated
  wrapper with an output parameter), and add a NULL regression test.

## MAJOR

### T16-M1 — `get_input_capture_value` reads TCNT instead of ICR
- **Status (2026-12-18)**: FIXED — commit `701129b`. The function now reads
  `ICR_L`/`ICR_H` (low byte first, per the datasheet read sequence). Test asserts the ICR
  content is returned, not TCNT.
- **Refs**: `src/timer_16_bit.c:646-661` — copy-paste of `get_counter_value`
  (`TCNT_L`/`TCNT_H`); the real ICR reader exists separately at `~:810`
  (`get_icr_register_value`). The function documented as "read input capture" returns
  the free-running counter.

### T16-M2 — `set_counter_value` writes the low byte first
- **Status (2026-12-18)**: FIXED — commit `8a4a788`. Now writes `TCNT_H` first (latched in
  TEMP) then `TCNT_L`, so both bytes transfer atomically. Regression test on the
  resulting register values (write order itself remains invisible to the flat stub).
- **Refs**: `src/timer_16_bit.c:699-700` — writes `TCNT_L` then `TCNT_H`
- Datasheet: write the **high** byte first (latched in TEMP), then the low byte (writes
  both atomically). Here the high byte write stays in TEMP and is never transferred →
  TCNT_H not updated correctly on target. All other 16-bit writes (`set_ocra/ocrb/icr`,
  `write_config`) use the correct H→L order; reads are L→H everywhere (correct).
  The flat-memory stub cannot detect the order — the test (`Tests:351`) asserts the
  bytes individually.

### T16-M3 — TIFR cleared by writing 0
- **Status (2026-12-18)**: FIXED — commit `9d3c88a`. `write_config` now writes
  `TOV_MSK | OCFA_MSK | OCFB_MSK | ICF_MSK` (write-1-to-clear, ICF included on 16-bit
  timers). Test asserts init writes the flag masks to TIFR.
- **Refs**: `src/timer_16_bit.c:839` — write-1-to-clear ignored.

### T16-M4 — ICIE never written by `write_config`
- **Status (2026-12-18)**: FIXED — commit `a15dfde`. `write_config` now applies
  `it_input_capture` to TIMSK bit 5 (ICIE) like the other interrupt flags. Test asserts
  init and reconfigure drive ICIE in both directions.
- **Refs**: `src/timer_16_bit.c:820-900` handles OCIEA/OCIEB/TOIE but not
  `config->interrupt_config.it_input_capture` (TIMSK bit 5); only the unitary setter
  (`:276`) sets ICIE. Init with input-capture interrupt enabled silently ignores it.

### T16-M5 — Double init guard overwritten; no NULL checks on the 13 handle pointers
- **Status (2026-12-18)**: FIXED — commits `45d9151` (NULL handle checks + compute-helper
  guards) and `55a083f` (double-init guard returns `TIMER_ERROR_ALREADY_INITIALISED`
  early, with a test). CS bits are also cleared in `write_config` (commit `426885b`,
  same pattern as T8-M4).
- **Refs**: `src/timer_16_bit.c:935`; `TIMER_ERROR_NULL_HANDLE` documented, never
  returned; `compute_*` helpers dereference pointer args unchecked.

## MINOR

- **T16-N1** 16-bit accesses go through two separate `_H`/`_L` pointers: correct only
  if `config.c` wires the real `TCNT1H/TCNT1L` addresses (TEMP latching then works).
  Fragile but conformant when wired properly — worth a comment/assertion in config docs.
  - **Status (2026-12-18)**: OPEN — deferred (MINOR, documentation suggestion).

## Untested areas
- NULL input to `timer_16_bit_prescaler_from_value` (new T16-C2, follow-up
  2026-12-19).
- Real access order of `set_counter_value` (M2 — still invisible to the flat-memory stub;
  the H→L order is source-verified and covered by a value regression test); invalid
  ICR enum/range validation. The ICR modes themselves are already exercised by
  `test_input_capture_peripheral` (confirmed in the 2026-12-19 follow-up).
- **Update 2026-12-18** — now covered by tests after the fix pass: `get_input_capture_value`
  reads ICR (M1); `it_input_capture=true` through init/reconfigure (M4); double init (M5);
  NULL handle fields (C1); NULL/zero compute parameters (M5); TIFR flag-mask write on
  init (M3 — real W1C semantics remain hardware-only); pre-clocked timer at init (CS
  bits cleared).
- **Update 2026-12-19 (transverse branch `flat_oob_memory_sanity_fixes`)** — now
  covered: NULL input to `timer_16_bit_prescaler_from_value` returns
  `TIMER16BIT_CLK_NO_CLOCK` (T16-C2, fixed in `3bceb0b`; lookup regressions tested).
  Real `set_counter_value` access order (M2, flat-stub-invisible) and invalid ICR
  enum/range validation remain open.
