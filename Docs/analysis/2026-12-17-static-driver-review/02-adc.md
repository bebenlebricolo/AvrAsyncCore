# 02 — Adc driver (`Drivers/Adc/`)

Static review of `inc/adc.h`, `inc/adc_reg.h`, `private_inc/adc_stack.h`, `src/adc.c`,
`src/adc_stack.c` and `Tests/`. Findings sorted by severity.

## MAJOR

### ADC-M1 — `ADPS_MSK` is `0x03`, should be `0x07`
- **Refs**: `inc/adc_reg.h:70`, used at `src/adc.c:173`; test reads back with the same
  wrong mask (`Tests/adc_driver_tests.cpp:150`)
- ADPS occupies bits 0–2 of ADCSRA. With mask `0x03`, bit 2 is never cleared on
  re-init: after a prescaler ≥ 16, writing `ADC_PRESCALER_4` (0b010) yields 0b110 =
  prescaler 64. Prescalers 16/32/64/128 are unreliable on reconfiguration. The test uses
  the same wrong mask, masking the bug on both sides.
- **Suggested fix**: `ADPS_MSK 0x07` in `adc_reg.h`, and fix the test readback.

### ADC-M2 — ADTS never cleared before write; `ADTS_MSK` also wrong
- **Refs**: `src/adc.c:174` (`*adcsrb |= config->trigger_sources`), `inc/adc_reg.h:78`
  (`ADTS_MSK 0x03`, should be `0x07`)
- Re-init with a different trigger source accumulates bits in ADCSRB (e.g. free-running
  after Timer1 capture leaves ADTS=0b111 → still triggered by capture).
- **Suggested fix**: `*adcsrb = (*adcsrb & ~0x07) | trigger_sources`.

### ADC-M3 — Left-aligned result (ADLAR) not handled
- **Refs**: `src/adc.c:55-60` (`retrieve_result_from_registers` does `low | high << 8`)
- Only correct when right-aligned. With `ADC_LEFT_ALIGNED_RESULT`, ADCH holds bits 9–8
  in bits 1–0 → returned value is wrong. The test configures left-aligned but the
  stub writes as if right-aligned (`adc_driver_tests.cpp:62,186-187`).
- **Suggested fix**: shift/mask according to `config->alignment`; fix the stub to
  emulate ADLAR.

### ADC-M4 — `conversion_is_finished()` only checks `ADSC == 0`
- **Refs**: `src/adc.c:291-293`
- In auto-trigger/free-running mode (ADATE=1) ADSC stays 1 while conversions chain, so
  `adc_process()`/ISR almost never harvest results in that mode. ADIF is the correct flag
  (as the UNIT_TESTING ISR variant already uses, `adc.c:384`).

### ADC-M5 — ISR↔main race on the shared `static pair` and non-atomic 16-bit result
- **Refs**: `src/adc.c:298` (static pointer shared between `adc_isr_handler` and
  `adc_process`), `:307` (ISR writes `pair->result`), `:282` (`adc_read_raw` reads it)
- No `cli()/sei()` protection; 16-bit read/write is not atomic on AVR → torn reads.

### ADC-M6 — Non-atomic `stack->index` / `stack->count` between ISR and main
- **Refs**: `src/adc_stack.c:105` (`count++`), `:153` (`count--`), `:226-227`
  (`index++; index %= count;`)
- An ISR between the read and the write can corrupt the state (transient `index >=
  count`, modulo by a half-updated `count`).

### ADC-M7 — Handle dereferenced without NULL check; `ADC_ERROR_NULL_HANDLE` never raised
- **Refs**: `src/adc.c:171-185` (init writes registers through the handle),
  `inc/adc.h:67` (error code declared, never used), `src/adc.c:146-154`
  (`adc_config_hal_reset` sets handle pointers to NULL)
- The documented flow "get_default then init" without wiring the handle → guaranteed
  NULL dereference. Also a race window in `adc_base_deinit` (`adc.c:193-215`): handle
  set to NULL while an ADC interrupt can still fire; and the real (non-UNIT_TESTING)
  ISR `adc.c:395-399` has no guard at all (does not check ADIF/ADIE/initialised).

## MINOR

- **ADC-N1** `adc_start`/`adc_stop`/`adc_process` return `adc_state_t` while their doc
  announces `PERIPHERAL_ERROR_OK`/`ADC_ERROR_CONFIG`; `adc_base_deinit` returns `void`
  (`inc/adc.h:184-217`).
- **ADC-N2** `ADC_ERROR_UNKNOWN_TIMER` carries a copy-pasted "Timer" comment
  (`adc.h:65-68`); `adc_config_hal_copy` is not const-correct (`adc.h:133`).
- **ADC-N3** `adc_process` starts a conversion even with an empty channel stack
  (`adc.c:331`).
- **ADC-N4** `supply_voltage_mv` defaults to 0 → `adc_read_millivolt` silently returns 0
  (`adc.c:117`).
- **ADC-N5** `adc_digital_in_t` enum / DIDR0 declared but never wired in the handle
  (`adc_reg.h:143-153`, `adc.h:95-108`).

## Untested areas
- `adc_start`/`adc_stop`, `adc_base_deinit` (register clearing), re-init with a
  different prescaler/trigger (both mask bugs above pass unnoticed), AUTOTRIGGERED
  mode, `adc_read_millivolt` beyond the NULL guard, `adc_stack_unregister_channel`
  edge cases (repair logic at `adc_stack.c:157-159`), `adc_stack_find_channel(NULL)`.
