# 02 — Adc driver (`Drivers/Adc/`)

Static review of `inc/adc.h`, `inc/adc_reg.h`, `private_inc/adc_stack.h`, `src/adc.c`,
`src/adc_stack.c` and `Tests/`. Findings sorted by severity.

## ADC fix pass — 2026-12-19

Fixes for **ADC-M1–M10** and **ADC-N1–N8** are present on branch
`adc_fixes_after_analysis`. Independent review added **ADC-M10**, and final
review added **ADC-N7/N8**. These three findings are fixed on the same branch
and excluded from the original severity counts. The original findings and references below are
retained as a historical snapshot; this section is the current status authority.

**Validation performed:** 29 ADC driver tests and 11 ADC stack tests pass, all
12 host test suites pass, and the AVR `MinSizeRel` build succeeds. No
hardware-in-the-loop test was run. `FIXED IN CODE` therefore means that the
change and host/AVR build evidence exist, not that target hardware behavior is
proven. ISR/main race freedom, real W1C behavior and peripheral timing still
require target validation. Target disassembly was inspected for ISR atomic
removal, conditional process paths, SREG restoration and init publication order.

Earlier severity interpretations remain valid: **ADC-M7** is CRITICAL for a
reachable invalid handle dereference, not a guaranteed NULL dereference;
**ADC-M9** remains a conditional hypothesis rather than a reproduced interrupt
storm; **ADC-N6** is a confirmed logic error without demonstrated memory
corruption.

| Finding(s) | Status on the ADC branch | Evidence and remaining limits |
|---|---|---|
| **ADC-M7** | **FIXED IN CODE** | All five handle pointers are validated, defaults reset the handle, the ExampleApp wires ADC registers, and init/deinit/ISR paths are guarded. Regression tests cover every handle field and deinit effects. |
| **ADC-M1/M2** | **FIXED IN CODE** | ADPS/ADTS use three-bit masks and trigger replacement preserves ACME. Every prescaler and trigger value is tested across reinit using raw register bits. |
| **ADC-M3** | **FIXED IN CODE** | Both ADLAR formats are decoded with ADCL-before-ADCH reads. The stub follows the configured alignment and literal vectors cover both formats. |
| **ADC-M4/M9** | **FIXED IN CODE; TARGET VALIDATION PENDING** | Polling uses ADIF and explicit W1C clearing; the hardware ISR relies on vector-entry clearing and does not clear a newer flag. Init/reinit/stop/deinit clear pending ADIF. This supersedes the original suggestion to clear unconditionally in the shared helper. Free-running and missing-flag tests pass; no hardware storm was reproduced. |
| **ADC-M5/M6** | **FIXED IN CODE; TARGET VALIDATION PENDING** | The static channel pointer is removed. Atomic sections are limited to documented lifecycle/stack invariants, the interrupt-mode process transaction and the 16-bit result copy; polling process/read paths and the ISR wrapper have none. Init/deinit rebuild shared state outside critical sections under the ISR gate. Every retained block documents its race and invariant, and independent review approved the refactor. Single-threaded host tests do not prove interrupt exclusion. The conditional process paths add 42 bytes to the ADC object text. |
| **ADC-M8** | **FIXED IN CODE** | REFS values match AREF/AVCC/internal 1.1 V encodings, with raw ADMUX and millivolt tests. ADC host targets no longer include the AVR sysroot, avoiding the C/C++ fixed-width ABI mismatch. |
| **ADC-M10** | **ADDED + FIXED IN CODE** | New review finding: the first conversion could use a stale ADMUX channel. `adc_start()` and idle `adc_process()` now select the current channel before ADSC, with direct ADMUX tests including reinit. |
| **ADC-N1/N2** | **FIXED IN CODE** | Lifecycle/process APIs return `adc_error_t`, all call sites are updated, the copy source is const, and comments/Doxygen match actual errors. The public return-type change is intentional. |
| **ADC-N3** | **FIXED IN CODE** | Empty stacks return `ADC_ERROR_CONFIG` from start/process and do not set ADSC; the ISR does not restart a conversion. Tests cover all three entry points. |
| **ADC-N4** | **FIXED IN CODE** | AVCC/AREF with zero supply returns `ADC_ERROR_CONFIG` and clears the output; internal 1.1 V conversions remain independent of supply voltage. |
| **ADC-N5** | **FIXED IN CODE** | The never-used `adc_digital_in_t` enum is removed. No implicit DIDR0 behavior was invented. |
| **ADC-N6** | **FIXED IN CODE** | Removing an earlier entry decrements the scan index, current-entry behavior is preserved, and an empty stack resets the index. Stack-level and full-driver tests pass. |
| **ADC-N7** | **FIXED IN CODE** | Final review finding: removing the current channel while the ADC is enabled now returns `ADC_ERROR_CONFIG` without changing the stack or mux. The application must stop the ADC first; idle removal then realigns ADMUX with the repaired scan index. |
| **ADC-N8** | **FIXED IN CODE** | Final review finding: all three stack lookup helpers reject a NULL output pointer before changing state. A non-empty-stack test proves that `find_channel`, `get_next` and `get_current` return `ADC_STACK_ERROR_NULL_POINTER` without changing count or index. |

## MAJOR — original snapshot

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

## Review follow-up finding — 2026-12-19

### ADC-M10 — First conversion could use a stale ADMUX channel
- **Origin**: independent review of the ADC fix series. Before the fix, init and
  `adc_start()` did not program MUX3:0 before the first ADSC; the mux was only
  changed after an extraction.
- **Impact**: the result registers could contain the residual channel's value
  while the driver stored it in the current pair. Reinit or a first registered
  channel different from the residual mux value could therefore misattribute a
  sample. This is a MAJOR data-integrity issue, not a demonstrated memory
  corruption.
- **Fix and validation**: `adc_start()` and idle `adc_process()` select the
  current stack channel before setting ADSC, without changing the mux during an
  ongoing conversion or after extraction already selected the next one. Direct
  ADMUX tests cover first start, idle process and reinit. **FIXED IN CODE** on
  the ADC branch; target hardware validation remains pending.

## Final review findings — 2026-12-19

### ADC-N7 — Active channel could be removed while the ADC is enabled
- **Refs**: `src/adc.c:360-390`, `inc/adc.h:247-255`,
  `Tests/adc_driver_tests.cpp:460-481`.
- **Origin and impact**: final review of the fix series found that unregistering
  the current pair while a conversion owned it could invalidate the association
  between the ongoing conversion, the stack entry and the next scan index. This
  is a result/scan consistency risk, not a demonstrated memory corruption.
- **Fix and validation**: `adc_unregister_channel()` rejects removal of the
  current channel while ADEN is set, returning `ADC_ERROR_CONFIG` and leaving the
  stack and mux unchanged. The documented contract is to stop the ADC first.
  After an idle removal, ADMUX is realigned with the repaired current entry.
  The driver regression test covers rejection, state preservation, stop-first
  removal and subsequent restart. **FIXED IN CODE**; target timing validation
  remains pending.

### ADC-N8 — Stack lookup output pointers were not checked
- **Refs**: `src/adc_stack.c:176`, `:216`, `:243`,
  `Tests/adc_stack_tests.cpp:204-219`.
- **Origin and impact**: final review found that `adc_stack_find_channel()`,
  `adc_stack_get_next()` and `adc_stack_get_current()` checked `stack` but not
  `pair`. A NULL output pointer could therefore be dereferenced; `get_next()`
  could also advance the index before failing. No current driver call site passes
  NULL, so this is private-helper hardening, not a presently reachable
  application NULL dereference.
- **Fix and validation**: all three helpers return
  `ADC_STACK_ERROR_NULL_POINTER` before accessing or modifying the stack when
  either pointer is NULL. The non-empty-stack regression test verifies all three
  returns and that count/index remain unchanged. **FIXED IN CODE**.

## MINOR — original snapshot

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

## Untested areas — original snapshot

**Coverage follow-up — 2026-12-19:** tests now cover start/stop/deinit,
prescaler and trigger reinit, AUTOTRIGGERED/free-running conversion, raw and
millivolt reads (including zero supply), channel removal, active-channel
protection and index repair, and empty stacks plus NULL stack/output lookup
arguments. The list below is retained for traceability. Real
ISR/main races, W1C/TEMP hardware semantics and peripheral timing remain outside
what the single-threaded host stubs can prove.

- `adc_start`/`adc_stop`, `adc_base_deinit` (register clearing), re-init with a
  different prescaler/trigger (both mask bugs above pass unnoticed), AUTOTRIGGERED
  mode, `adc_read_millivolt` beyond the NULL guard, `adc_stack_unregister_channel`
  edge cases (repair logic at `adc_stack.c:157-159`), `adc_stack_find_channel(NULL)`.
