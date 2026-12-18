# 08 — Timer_generic (`Drivers/Timers/Timer_generic/`)

Static review of `inc/timer_generic.h`, `src/timer_generic.c` (pure software: prescaler
/ OCR / accumulator computation) and `Tests/` (2 tests only). Findings sorted by
severity.

## MAJOR

### TG-M1 — Division by zero when `target_frequency == 0`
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
- **TG-N2** Edge case `computed_ocra == i` (remainder 0, quotient 1) makes
  `accumulator = 0`, which the `if (0 == accumulator)` fallback (`:~113`) misreads as
  failure and replaces with `computed_ocra - 1` → wrong accumulator.
- **TG-N3** `computed_ocra == top_value` (e.g. 255 in 8-bit Fast PWM, a valid OCR) enters
  the accumulator branch unnecessarily.
- **TG-N4** Public functions take `timer_generic_parameters_t *` without NULL check,
  unlike the project rule.

## Untested areas
- Zero/over-clock target frequency, quotient==1 edge case, truncation, NULL parameter —
  the suite has only 2 tests (`compute_parameters`, `compute_prescaler`).
