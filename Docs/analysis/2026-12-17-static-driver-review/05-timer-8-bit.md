# 05 — Timer_8_bit driver (`Drivers/Timers/Timer_8_bit/`)

Static review of `inc/timer_8_bit.h`, `inc/timer_8_bit_reg.h`, `src/timer_8_bit.c`
and `Tests/`. Findings sorted by severity.

## CRITICAL

### T8-C1 — WGM2 is never written by the unitary waveform setter (operator precedence)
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

## MAJOR

### T8-M1 — Interrupt flags cleared by writing 0 to TIFR
- **Refs**: `src/timer_8_bit.c:657`: `*(handle->TIFR) = 0U;`
- TIFR flags are write-**1**-to-clear; writing 0 clears nothing. Pending TOV/OCFA/OCFB
  flags survive init → spurious interrupt possible if TIMSK is enabled. The test
  (`Tests:286`) asserts `TIFR == 0`, i.e. it validates the stub, not the hardware.
- **Suggested fix**: write the flag masks (e.g. `*TIFR = TOV_MSK | OCF_A_MSK | OCF_B_MSK`).

### T8-M2 — Double-init guard overwritten by reconfigure
- **Refs**: `src/timer_8_bit.c:737-740`: `ret = TIMER_ERROR_ALREADY_INITIALISED` is
  immediately overwritten by `ret = timer_8_bit_reconfigure(id, config)` which returns
  OK. The documented guard is inoperative.

### T8-M3 — No NULL checks on handle pointers; compute helpers dereference unchecked pointers
- **Refs**: handle fields dereferenced throughout the `.c`; `TIMER_ERROR_NULL_HANDLE`
  documented (`timer_8_bit.h`) but never returned; `timer_8_bit_compute_matching_parameters`
  / `compute_closest_prescaler` (`~:100-160`) dereference all pointer args without
  checks, unlike the rest of the driver.

## MINOR

- **T8-N1** `timer_8_bit_get_interrupt_flags` (UNIT_TESTING, `~:380`) reuses TIMSK
  masks on TIFR — correct only because the values coincide (0x01/0x02/0x04).
- **T8-N2** Dead code in `timer_8_bit_get_default_config` (`~:185`): `if (TIMER_ERROR_OK != ret)`
  on a value that is always OK.
- **T8-N3** `deinit` (`~:790`) calls `stop` first → returns `TIMER_ERROR_NOT_INITIALISED`
  on a never-initialized timer without cleaning anything.

## Untested areas
- Waveform modes 5 and 7 through the unitary setter (C1); double init (M2); real
  write-1-to-clear behavior of TIFR (M1 — flat-memory stub cannot see it); deinit on a
  non-initialized timer.
