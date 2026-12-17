# 06 — Timer_8_bit_async driver (`Drivers/Timers/Timer_8_bit_async/`)

Static review of `inc/timer_8_bit_async.h`, `inc/timer_8_bit_async_reg.h`,
`src/timer_8_bit_async.c` (Timer2, async clock capable) and `Tests/`. Findings sorted
by severity.

## CRITICAL

### T8A-C1 — Same WGM2 operator-precedence bug as Timer_8_bit
- **Refs**: `src/timer_8_bit_async.c:569`:
  `(waveform & (1U << 2U) << 1U)` = `waveform & 0x08` → WGM2 never written by the unitary
  setter; modes 5/7 broken. `write_config` (`:768`) uses the correct form.
  Test (`Tests/timer_8_bit_async_tests.cpp:415-419`) only uses a mode with bit 2 clear.

### T8A-C2 — No NULL checks on handle pointers, ASSR included (recalibrated from T8A-M4, second pass)
- **Refs**: handle fields dereferenced throughout `src/timer_8_bit_async.c` (e.g.
  `:146, 204, 279`); `check_reg_busy` dereferences `ASSR_REG` before any validation;
  `TIMER_ERROR_NULL_HANDLE` documented but never returned. CRITICAL per the current
  legend (NULL deref reachable from app config).
- **Suggested fix**: validate all handle pointers in every public function.

## MAJOR

### T8A-M1 — TIFR cleared by writing 0
- **Refs**: `src/timer_8_bit_async.c:751`: `*(handle->TIFR) = 0U;` — write-1-to-clear ignored.

### T8A-M2 — Double-init guard overwritten by reconfigure
- **Refs**: `src/timer_8_bit_async.c:852`.

### T8A-M3 — `clock_source` field is dead: AS2/EXCLK never written
- **Refs**: `inc/timer_8_bit_async.h:~78` vs no write to ASSR anywhere in the `.c`
- External clock on TOSC1 is unreachable despite the API. `check_reg_busy`
  (`~:185`) is a plus over the sync driver, but the AS2-active + external-clock write
  sequence (clear AS2 → wait → write → set AS2) is not handled; GTCCR/PSRASY is never
  used (no prescaler reset before reconfiguration).

### T8A-M4 — No NULL checks on handle pointers (ASSR included)
- `check_reg_busy` dereferences `ASSR_REG` before any validation;
  `compute_*` helpers dereference their pointer args unchecked.

## MINOR

- **T8A-N1** ASSR/GTCCR bit definitions themselves are datasheet-conformant
  (TCR2BUB=0 … EXCLK=6, PSRASY=1); Timer2 prescaler table (1/8/32/64/128/256/1024)
  matches CS22:CS00.

## Untested areas
- Waveform modes 5/7 via the setter; AS2 + external clock write sequence; double init;
  real TIFR semantics.
