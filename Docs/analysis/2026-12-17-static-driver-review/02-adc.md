# 02 — Adc driver (`Drivers/Adc/`)

Static review of `inc/adc.h`, `inc/adc_reg.h`, `private_inc/adc_stack.h`, `src/adc.c`,
`src/adc_stack.c` and `Tests/`. Findings sorted by severity.

> **Follow-up 2026-12-19**: no functional ADC change has been made since the
> original review; the findings below remain open in the current code. The
> following severity/confidence corrections apply:
> - **ADC-M4**: the UNIT_TESTING ISR variant also requires `ADSC == 0`; it does
>   not solve the free-running-mode starvation described here.
> - **ADC-M7**: keep **CRITICAL** for a reachable invalid handle dereference,
>   but “guaranteed NULL dereference” is too precise. The shipped example can
>   leave indeterminate handle pointers rather than pointers that are known to
>   be NULL; the invalid dereference is the confirmed issue.
> - **ADC-M9**: reclassify **PROBABLE → HYPOTHESIS**. Normal entry into the ADC
>   vector clears ADIF in hardware. An interrupt storm requires a demonstrated
>   outside-vector call or stale-flag/interrupt wiring. Treat this as a
>   conditional **MAJOR** latent defect, escalating to **CRITICAL** only when a
>   livelock is reachable in the deployed system.
> - **ADC-N6**: the index-repair logic error is confirmed and can disturb the
>   scan for longer than stated. No memory corruption has been demonstrated, so
>   do not label it CRITICAL without a concrete out-of-bounds trace.
>
> Original references below are snapshot references.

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
- **Implementation hint (2026-12-19)**: for ADC-M5/M6, see `00-cross-cutting.md`
  → *Implementation and policy hints*. Use short
  `ATOMIC_BLOCK(ATOMIC_RESTORESTATE)` sections for the shared result and stack
  updates, snapshotting related fields together when their consistency matters;
  an atomic 16-bit access alone does not protect the whole invariant.

### ADC-M7 — Handle dereferenced without NULL check; `ADC_ERROR_NULL_HANDLE` never raised (recalibrated MAJOR → CRITICAL: reachable from the shipped ExampleApp, which never wires `config.handle`)
- **Refs**: `src/adc.c:171-185` (init writes registers through the handle),
  `inc/adc.h:67` (error code declared, never used), `src/adc.c:146-154`
  (`adc_config_hal_reset` sets handle pointers to NULL)
- The documented flow "get_default then init" without wiring the handle → guaranteed
  NULL dereference. Also a race window in `adc_base_deinit` (`adc.c:193-215`): handle
  set to NULL while an ADC interrupt can still fire; and the real (non-UNIT_TESTING)
  ISR `adc.c:395-399` has no guard at all (does not check ADIF/ADIE/initialised).

### ADC-M8 — Voltage-reference enum values swapped vs datasheet (new, second pass)
- **Refs**: `inc/adc_reg.h:88-92` — `ADC_VOLTAGE_REF_INTERNAL_1V1 = 0x00`,
  `ADC_VOLTAGE_REF_AREF_PIN = 0x03`, applied at `src/adc.c:171` via
  `(config->ref << REFS0)` with `REF_MSK 0xC0`. Datasheet ADMUX REFS1:0 table:
  `00` = external AREF pin, `01` = AVCC, `11` = internal 1.1 V. The enum therefore
  selects the AREF pin when 1.1 V is requested and vice versa; the default config
  computes `adc_read_millivolt` with 1100 mV while the hardware uses AREF.
- **Impact**: wrong reference voltage on target — all millivolt readings are wrong.
  Host tests cannot catch it (`adc_driver_tests.cpp:130` round-trips the enum value).
- **Suggested fix**: swap the two values (`INTERNAL_1V1 = 0x03`, `AREF_PIN = 0x00`).

### ADC-M9 — ADIF clear commented out on target builds (conditional HYPOTHESIS, follow-up 2026-12-19)
- **Refs**: `src/adc.c:305-315` — the `#else` (target) branch has the ADIF clear
  commented out; only the `UNIT_TESTING` branch clears it. ADIF is write-1-to-clear and
  is auto-cleared only by the genuine ADC conversion-complete vector. If
  `adc_isr_handler` is ever called from another context with ADIE=1, or a stale ADIF
  remains when interrupt mode is enabled, the result is an interrupt storm (firmware
  livelock). ~~Confidence: PROBABLE~~ **Follow-up confidence (2026-12-19):
  HYPOTHESIS** — the storm depends on a demonstrated outside-vector call or
  stale-flag/interrupt wiring; normal ADC-vector entry clears ADIF.
- **Suggested fix**: unconditionally write 1 to ADIF in the shared helper.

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
- **ADC-N6** (new, second pass) `adc_stack_unregister_channel` fixes up `stack->index`
  only when the removed element *is* the current index; when it is before the current
  index, `index` is not decremented → the scan pointer skips/shifts one channel until
  the next wrap (`adc_stack.c:157-160`).

## Untested areas
- `adc_start`/`adc_stop`, `adc_base_deinit` (register clearing), re-init with a
  different prescaler/trigger (both mask bugs above pass unnoticed), AUTOTRIGGERED
  mode, `adc_read_millivolt` beyond the NULL guard, `adc_stack_unregister_channel`
  edge cases (repair logic at `adc_stack.c:157-159`), `adc_stack_find_channel(NULL)`.
