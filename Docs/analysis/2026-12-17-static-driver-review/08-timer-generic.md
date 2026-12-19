# 08 — Timer_generic (`Drivers/Timers/Timer_generic/`)

Static review of `inc/timer_generic.h`, `src/timer_generic.c` (pure software: prescaler
/ OCR / accumulator computation) and `Tests/` (2 tests only). Findings sorted by
severity.

> **Update 2026-12-18** — a fix pass has been applied on branch `timer_fixes_after_analysis`.
> Each finding below carries a `Status` line: **FIXED** (with the commit hash) or **OPEN**
> (MINOR findings, deferred to a follow-up pass). The review text itself is the original
> 2026-12-17 snapshot and is left unchanged.

> **Follow-up 2026-12-19**: the M1/N4 guards are present on `main`; N1–N3 remain
> open and untested as described. No severity reinterpretation was needed in
> this pass. The original references below are snapshot references.

## MAJOR

### TG-M1 — Division by zero when `target_frequency == 0`
- **Status (2026-12-18)**: FIXED — commits `69180ca` (NULL parameter check +
  zero-frequency guards in both functions, `TIMER_ERROR_NULL_POINTER` /
  `TIMER_ERROR_CONFIG`) and `da6a2d0` (`target_frequency > clock_freq` also rejected,
  which previously yielded `freq_ratio == 0` and fell into the OCR 0 TODO path). Tests
  cover NULL, zero and over-clock inputs.
- **Refs**: `src/timer_generic.c:64` and `:134`:
  `freq_ratio = clock_freq / target_frequency` with no zero check
- On AVR, integer division by zero is undefined (no trap) → garbage propagates into
  prescaler/OCR selection. Also `target_frequency > clock_freq` silently yields
  `freq_ratio == 0` → OCR 0 path with a `TODO` comment instead of an error.
- **Suggested fix**: validate inputs (`NULL`, `target_frequency == 0`,
  `target_frequency > clock_freq`) and return `TIMER_ERROR_CONFIG`.

## MINOR

- **TG-N1** Silent `(uint16_t)` truncation of `freq_ratio / prescaler` (`:79`) before the
  accumulator branch — values > 65535 wrap.
  - **Status (2026-12-18)**: OPEN — deferred (MINOR).
- **TG-N2** Edge case `computed_ocra == i` (remainder 0, quotient 1) makes
  `accumulator = 0`, which the `if (0 == accumulator)` fallback (`:~113`) misreads as
  failure and replaces with `computed_ocra - 1` → wrong accumulator.
  - **Status (2026-12-18)**: OPEN — deferred (MINOR).
- **TG-N3** `computed_ocra == top_value` (e.g. 255 in 8-bit Fast PWM, a valid OCR) enters
  the accumulator branch unnecessarily.
  - **Status (2026-12-18)**: OPEN — deferred (MINOR).
- **TG-N4** Public functions take `timer_generic_parameters_t *` without NULL check,
  unlike the project rule.
  - **Status (2026-12-18)**: FIXED — commit `69180ca` (NULL check added to both public
    functions, returns `TIMER_ERROR_NULL_POINTER`).

## Untested areas
- Quotient==1 edge case (TG-N2), truncation (TG-N1).
- **Update 2026-12-18** — now covered by tests after the fix pass: zero/over-clock target
  frequency and NULL parameter (TG-M1/TG-N4); the suite grew from 2 to 3 tests.
