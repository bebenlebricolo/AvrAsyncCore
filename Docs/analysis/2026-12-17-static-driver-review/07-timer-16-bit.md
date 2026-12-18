# 07 — Timer_16_bit driver (`Drivers/Timers/Timer_16_bit/`)

Static review of `inc/timer_16_bit.h`, `inc/timer_16_bit_reg.h`, `src/timer_16_bit.c`
and `Tests/`. Findings sorted by severity.

## CRITICAL

### T16-C1 — No NULL checks on the 12 handle pointers (recalibrated from T16-M5, second pass)
- **Refs**: handle fields dereferenced throughout `src/timer_16_bit.c` (e.g. `:186,
  261, 449`); `TIMER_ERROR_NULL_HANDLE` documented in `timer_16_bit.h` but never
  returned. A NULL field in the app `config.c` → deref of address 0. CRITICAL per the
  current legend.
- **Suggested fix**: validate all handle pointers in every public function.

## MAJOR

### T16-M1 — `get_input_capture_value` reads TCNT instead of ICR
- **Refs**: `src/timer_16_bit.c:646-661` — copy-paste of `get_counter_value`
  (`TCNT_L`/`TCNT_H`); the real ICR reader exists separately at `~:810`
  (`get_icr_register_value`). The function documented as "read input capture" returns
  the free-running counter.

### T16-M2 — `set_counter_value` writes the low byte first
- **Refs**: `src/timer_16_bit.c:699-700` — writes `TCNT_L` then `TCNT_H`
- Datasheet: write the **high** byte first (latched in TEMP), then the low byte (writes
  both atomically). Here the high byte write stays in TEMP and is never transferred →
  TCNT_H not updated correctly on target. All other 16-bit writes (`set_ocra/ocrb/icr`,
  `write_config`) use the correct H→L order; reads are L→H everywhere (correct).
  The flat-memory stub cannot detect the order — the test (`Tests:351`) asserts the
  bytes individually.

### T16-M3 — TIFR cleared by writing 0
- **Refs**: `src/timer_16_bit.c:839` — write-1-to-clear ignored.

### T16-M4 — ICIE never written by `write_config`
- **Refs**: `src/timer_16_bit.c:820-900` handles OCIEA/OCIEB/TOIE but not
  `config->interrupt_config.it_input_capture` (TIMSK bit 5); only the unitary setter
  (`:276`) sets ICIE. Init with input-capture interrupt enabled silently ignores it.

### T16-M5 — Double init guard overwritten; no NULL checks on the 12 handle pointers
- **Refs**: `src/timer_16_bit.c:935`; `TIMER_ERROR_NULL_HANDLE` documented, never
  returned; `compute_*` helpers dereference pointer args unchecked.

## MINOR

- **T16-N1** 16-bit accesses go through two separate `_H`/`_L` pointers: correct only
  if `config.c` wires the real `TCNT1H/TCNT1L` addresses (TEMP latching then works).
  Fragile but conformant when wired properly — worth a comment/assertion in config docs.

## Untested areas
- `get_input_capture_value` (M1); real access order of `set_counter_value` (M2 —
  invisible to the stub); `it_input_capture=true` through init (M4); double init;
  ICR modes/range validation.
