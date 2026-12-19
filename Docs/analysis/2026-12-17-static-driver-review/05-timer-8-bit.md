# 05 — Timer_8_bit driver (`Drivers/Timers/Timer_8_bit/`)

Static review of `inc/timer_8_bit.h`, `inc/timer_8_bit_reg.h`, `src/timer_8_bit.c`
and `Tests/`. Findings sorted by severity.

> **Update 2026-12-18** — a fix pass has been applied on branch `timer_fixes_after_analysis`
> (one commit per CRITICAL/MAJOR finding). Each finding below carries a `Status` line:
> **FIXED** (with the commit hash and, where applicable, the GitHub issue) or **OPEN**
> (MINOR findings, deferred to a follow-up pass). The review text itself is the original
> 2026-12-17 snapshot and is left unchanged.

> **Follow-up 2026-12-19**: the C/M code fixes are present on `main`; N1–N3
> remain open. **T8-C1 severity is reinterpreted as MAJOR**: losing WGM2 is a
> bounded wrong waveform selection, not by itself a memory corruption or a
> demonstrated firmware livelock. It would become CRITICAL only with a concrete
> deployed safety/real-time consequence. The stable ID is unchanged.
>
> A new follow-up finding, **T8-C3**, is added below for the still-unchecked
> public `timer_8_bit_prescaler_from_value` pointer. It is not covered by the
> T8-C2 handle checks or the T8-M3 compute-helper guards.

> **Transverse NULL/OOB pass 2026-12-19** (branch `flat_oob_memory_sanity_fixes`,
> 12 code/test commits on top of `main` at `2008257`, not merged at the time of
> this note): **T8-C3** is **FIXED IN CODE** in `a086ae7` — see the status line on
> the finding below. No other finding in this file is reclassified; N1–N3 remain
> open and the T8-C1 severity reinterpretation above is unchanged. Evidence is
> host-test only (17 Timer_8_bit tests); no hardware-in-the-loop validation.

## CRITICAL

### T8-C1 — WGM2 is never written by the unitary waveform setter (operator precedence; current severity: MAJOR)
- **Status (2026-12-18)**: FIXED — commit `ddd5564` (issue #38). Parenthesized as
  `((waveform & (1U << 2U)) << 1U)`; test covers all waveform modes incl. 5 and 7 and was
  verified to fail against the pre-fix code.
- **Refs**: `src/timer_8_bit.c:520`:
  `*(handle->TCCRB) = (*(handle->TCCRB) & ~WGM2_MSK) | (waveform & (1U << 2U) << 1U);`
- `<<` binds tighter than `&`, so the expression is `waveform & 0x08` — always 0 for WGM
  values 0–7. WGM2 is therefore never set through `timer_8_bit_set_waveform_generation`, and
  modes `TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX` (5) and
  `TIMER8BIT_WG_PWM_FAST_OCRA_MAX` (7) lose their WGM2 bit → wrong mode on hardware.
- `timer_8_bit_write_config` (`~:678`) uses the correct form `((waveform & (1U<<2U)) << 1U)`
  → init/reconfigure and the unitary setter disagree.
- The test (`Tests/timer_8_bit_tests.cpp:344-348`) only exercises mode 3 (bit 2 clear),
  so it passes despite the bug.
- **Suggested fix**: parenthesize as `((waveform & (1U << 2U)) << 1U)`.

### T8-C2 — No NULL checks on handle pointers (recalibrated from T8-M3, second pass)
- **Status (2026-12-18)**: FIXED — commit `c1af516`. `TIMER_ERROR_NULL_HANDLE` added to
  `timer_error_t`; `check_handle()` called by every public function before touching the
  registers. Test nulls out all handle fields and asserts each API returns
  `TIMER_ERROR_NULL_HANDLE`.
- **Refs**: handle fields dereferenced throughout `src/timer_8_bit.c` (e.g. `:419, 657,
  661, 667, 819, 839`); `TIMER_ERROR_NULL_HANDLE` documented in `timer_8_bit.h` but
  never returned. An app `config.c` leaving any handle field NULL → deref of address 0.
- **Impact**: CRITICAL per the current legend (NULL deref reachable from app config).
- **Suggested fix**: validate all handle pointers in every public function; add and
  return `TIMER_ERROR_NULL_HANDLE`.

### T8-C3 — Public `prescaler_from_value` dereferences an unchecked pointer (follow-up)
- **Status (2026-12-19)**: OPEN — CONFIRMED by direct reading of the public
  header and current source on `main`.
- **Status (2026-12-19, transverse branch `flat_oob_memory_sanity_fixes`)**:
  FIXED IN CODE — commit `a086ae7`. `timer_8_bit_prescaler_from_value` now
  returns the documented `TIMER8BIT_CLK_NO_CLOCK` sentinel when
  `input_prescaler` is NULL, before the lookup loop dereferences it. The public
  signature is preserved (sentinel return, not a new error-returning API) and
  the NULL contract is documented in the header. Tests cover NULL, valid and
  unknown lookup values; 17 Timer_8_bit host tests in the executable. The six
  PWM/Timebase module prescaler stubs were aligned with the same NO_CLOCK NULL
  contract in `13a79c0` (test stubs only, no production behavior change).
  Host-test evidence only; no hardware-in-the-loop validation, and this does not
  prove the whole driver — other findings keep their status.
- **Refs**: `inc/timer_8_bit.h:441-447` (public API, no non-NULL precondition),
  `src/timer_8_bit.c:64-74` (the loop dereferences `input_prescaler` at line 68).
- **Impact**: `timer_8_bit_prescaler_from_value(NULL)` is reachable from
  application code and dereferences NULL. This is **CRITICAL** under the
  report's reachable-NULL-dereference rule; it is separate from handle validation.
- **Confidence / refutation**: CONFIRMED. A test using only non-NULL inputs does
  not refute it. Reclassification requires making the helper private or adding
  an explicit, enforced non-NULL contract rather than merely documenting an
  assumption.
- **Suggested fix**: provide a checked error-returning API (or a validated
  wrapper with an output parameter), and add a NULL regression test.

## MAJOR

### T8-M1 — Interrupt flags cleared by writing 0 to TIFR
- **Status (2026-12-18)**: FIXED — commit `34742d2`. `write_config` now writes
  `TOV_MSK | OCFA_MSK | OCFB_MSK` (write-1-to-clear). Test asserts init writes the flag
  masks to TIFR (real W1C semantics remain hardware-only, the flat stub records the
  written value).
- **Refs**: `src/timer_8_bit.c:657`: `*(handle->TIFR) = 0U;`
- TIFR flags are write-**1**-to-clear; writing 0 clears nothing. Pending TOV/OCFA/OCFB
  flags survive init → spurious interrupt possible if TIMSK is enabled. The test
  (`Tests:286`) asserts `TIFR == 0`, i.e. it validates the stub, not the hardware.
- **Suggested fix**: write the flag masks (e.g. `*TIFR = TOV_MSK | OCF_A_MSK | OCF_B_MSK`).

### T8-M2 — Double-init guard overwritten by reconfigure
- **Status (2026-12-18)**: FIXED — commit `ff66237`. `timer_8_bit_init` now returns
  `TIMER_ERROR_ALREADY_INITIALISED` early. Test asserts the second init is rejected and
  that `reconfigure` still works afterwards.
- **Refs**: `src/timer_8_bit.c:737-740`: `ret = TIMER_ERROR_ALREADY_INITIALISED` is
  immediately overwritten by `ret = timer_8_bit_reconfigure(id, config)` which returns
  OK. The documented guard is inoperative.

### T8-M3 — Compute helpers dereference unchecked pointer args; `target_freq == 0` divides by zero (handle-pointer part moved to T8-C2)
- **Status (2026-12-18)**: FIXED — commit `69180ca`. NULL checks (`TIMER_ERROR_NULL_POINTER`)
  and zero-frequency guards (`TIMER_ERROR_CONFIG`) added in both 8-bit helpers and in the
  `timer_generic.c` implementations; `target_frequency > clock_freq` also rejected
  (commit `da6a2d0`, TG-M1). Tests cover NULL and zero-frequency cases.
- **Refs**: `timer_8_bit_compute_matching_parameters` / `compute_closest_prescaler`
  (`timer_8_bit.c:~100-160`) dereference all pointer args without NULL checks, unlike the
  rest of the driver; `timer_generic.c:64,134` compute `clock_freq / target_frequency`
  with no zero guard (SIGFPE on host, garbage on AVR).
- **Suggested fix**: NULL-check all pointer params (`TIMER_ERROR_NULL_POINTER`), reject
  `target_freq == 0` / `clock_freq == 0` with `TIMER_ERROR_CONFIG`.

### T8-M4 — `write_config` does not clear the CS bits, so "timer does not start yet" is not guaranteed (new, second pass)
- **Status (2026-12-18)**: FIXED — commit `3133c2f`. `write_config` now clears the CS bits
  (`*(handle->TCCRB) &= ~CS_MSK;`). Test simulates a pre-clocked timer (bootloader case)
  and asserts init leaves CS clear while `start()` applies the configured prescaler. The
  same pattern was applied to the async and 16-bit drivers (commits `fb055ed`, `426885b`).
- **Refs**: `src/timer_8_bit.c:678-700` — TCCRB is only modified for WGM2/FOC; CS bits
  are left untouched. On a chip where the timer is already clocked before `init()` (e.g.
  an Arduino bootloader leaves Timer0 running), `init()` leaves the counter running
  with the bootloader's prescaler until `start()` — contradicting the header contract
  "Timer does not start yet, but will be fully configured". Confidence: PROBABLE —
  requires a pre-clocked timer at init.
- **Suggested fix**: explicitly clear CS bits in `timer_8_bit_write_config()`:
  `*(handle->TCCRB) &= ~CS_MSK;`.

## MINOR

- **T8-N1** `timer_8_bit_get_interrupt_flags` (UNIT_TESTING, `~:380`) reuses TIMSK
  masks on TIFR — correct only because the values coincide (0x01/0x02/0x04).
  - **Status (2026-12-18)**: OPEN — deferred (MINOR).
- **T8-N2** Dead code in `timer_8_bit_get_default_config` (`~:185`): `if (TIMER_ERROR_OK != ret)`
  on a value that is always OK.
  - **Status (2026-12-18)**: OPEN — deferred (MINOR).
- **T8-N3** `deinit` (`~:790`) calls `stop` first → returns `TIMER_ERROR_NOT_INITIALISED`
  on a never-initialized timer without cleaning anything.
  - **Status (2026-12-18)**: OPEN — deferred (MINOR).

## Untested areas
- NULL input to `timer_8_bit_prescaler_from_value` (new T8-C3, follow-up
  2026-12-19).
- deinit on a non-initialized timer (T8-N3, still open).
- **Update 2026-12-18** — now covered by tests after the fix pass: waveform modes 5 and 7
  through the unitary setter (C1); double init (M2); TIFR flag-mask write on init (M1 —
  the real write-1-to-clear semantics remain verifiable on hardware only, the flat-memory
  stub records the written value); pre-clocked timer at init (M4); NULL handle fields
  (C2); NULL/zero compute parameters (M3).
- **Update 2026-12-19 (transverse branch `flat_oob_memory_sanity_fixes`)** — now
  covered: NULL input to `timer_8_bit_prescaler_from_value` returns
  `TIMER8BIT_CLK_NO_CLOCK` (T8-C3, fixed in `a086ae7`; NULL, valid and unknown lookup
  values tested). deinit on a non-initialized timer (T8-N3) remains open.
