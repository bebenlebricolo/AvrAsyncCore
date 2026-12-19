# Cross-cutting findings — 2026-12-17 static review

Systemic patterns observed across several components. See the Readme for context and
the severity legend. These are candidates for project-wide rules or shared fixes.

## Follow-up status — 2026-12-19

The sections below preserve the original 2026-12-17 snapshot. The table records
`main` at `b547475`, except where a row explicitly marks the
`adc_fixes_after_analysis` branch. The earlier read-only follow-up changed no
code; the ADC branch separately contains fixes and the test/build evidence
described in `02-adc.md`. Global findings remain partial or open for the other
components.

| ID | Current status | Follow-up interpretation |
|---|---|---|
| X-M1 | **PARTIAL; ADC FIXED ON ADC BRANCH** | The three timer drivers validate their handle fields and UART already had checks, so the original scope was too broad. ADC-M7 is fixed on `adc_fixes_after_analysis` with complete handle validation, deterministic defaults, ExampleApp wiring and lifecycle/ISR guards. IO register pointers remain unchecked. CRITICAL applies only to a reachable invalid dereference, not as a blanket label. |
| X-M2 | **PARTIAL; ADC FIXED ON ADC BRANCH** | Timer TIFR writes use W1C masks. The cited I2C API sites were changed, but raw TWCR read-modify-writes and inverted host `clear_twint` semantics remain. On the ADC branch, polling clears ADIF explicitly, the hardware ISR relies on vector-entry clearing, and init/reinit/stop/deinit clear pending ADIF. Real target W1C validation remains pending; no ADC interrupt storm was reproduced. |
| X-M3 | **PARTIAL; ADC FIXED IN CODE ON ADC BRANCH** | ADC-M5/M6 are addressed on `adc_fixes_after_analysis`: the static pair is removed and narrow SREG-saving sections protect documented lifecycle/stack invariants, the interrupt-mode process transaction and the 16-bit result copy. Polling hot paths and the ISR wrapper have no atomic section; every retained block documents its race and invariant. Single-threaded host tests do not prove race freedom. UART, Timebase and I2C-M7 remain open; `volatile` alone does not protect a 16-bit pointer or counter. |
| X-M4 | **FIXED IN CODE** | All three timer init functions now return `ALREADY_INITIALISED` before reconfigure on `main`. The original line references are historical. |
| X-N1 | **PARTIAL; ADC CONTRACTS FIXED ON ADC BRANCH** | ADC-N1/N2 are fixed on `adc_fixes_after_analysis`: lifecycle/process return types, const-correctness and Doxygen contracts are aligned and call sites updated. ADC-N7 also documents the stop-before-active-unregister contract. LCD contract issues, the I2C minimum-length contradiction and the IO `IO_ERROR_CONFIG` documentation gap remain. |
| X-N2 | **STILL VALID** | Flat stubs still cannot prove TEMP order, real W1C behavior, or async timing. ADC host tests now use the correct host integer ABI and model ADLAR/ADIF behavior explicitly, but this does not prove target hardware semantics. Timer_16_bit TCNT was fixed; UART UBRR read order and I2C TWINT semantics remain concrete examples. |
| X-N3 | **PARTIAL** | IO invalid-LUT, timer NULL/double-init, several I2C error-path and extensive ADC lifecycle/reinit/alignment/stack tests were added. ADC empty stacks, NULL stack/output lookup arguments, and active-channel unregister protection are now covered too. ISR/main races, multi-instance I2C, bus error `0x00`, several NACK paths, and PWM/Timebase invalid configurations remain uncovered. The IO `<avr/io.h>` host-stub issue is fixed. |

## Implementation and policy hints — 2026-12-19

These are pointers for future fixes and policy discussions, not changes already
applied to the driver/module code.

### Atomic ISR/main data

`ATOMIC_BLOCK` is provided by **avr-libc** in `<util/atomic.h>`, not by AVR GCC
itself. No use of it was found in the reviewed driver/module sources at
`b547475`. For target code, the preferred starting point is:

```c
#include <util/atomic.h>

ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    /* Short snapshot or read-modify-write of shared data only. */
}
```

The ADC fix branch applies this pattern in `Drivers/Adc/src/adc.c` with a
deliberate `UNIT_TESTING` no-op abstraction. Only documented critical invariants
retain a block: polling hot paths use their single-writer contract, and the ISR
relies on vector-entry interrupt exclusion. Every retained block states the race
and invariant in a comment. Host tests do not claim to prove ISR/main race
freedom.

`ATOMIC_RESTORESTATE` saves and restores SREG, so it does not unexpectedly
enable interrupts when the caller had disabled them. Use `ATOMIC_FORCEON` only
when deliberately re-enabling interrupts is part of the contract. Keep blocks
short and tied to their documented invariant: do not include bus transactions,
callbacks or unrelated work. A complete `process()` transaction is justified
only when all its steps form one explicit ISR/main invariant.

This provides atomicity with respect to interrupts on a single-core AVR; it
does not automatically preserve a multi-field invariant. Snapshot related
fields in the same block, or prefer a single-writer/derived-count design.
`volatile` may still be needed for compiler visibility, but it is not a substitute
for the atomic section. See the avr-libc `<util/atomic.h>` documentation for
`ATOMIC_BLOCK`, `ATOMIC_RESTORESTATE`, and `ATOMIC_FORCEON`.

Host tests must not gain a dependency on the AVR sysroot. If a target atomic
abstraction is introduced, provide a deliberate `UNIT_TESTING` implementation
and document that single-threaded host tests still do not prove ISR/main race
freedom. Relevant findings: **X-M3**, **ADC-M5/M6**, **UART-M1**, **I2C-M7**,
and **TB-M1**.

### NULL-check policy

The current review keeps the existing project contract: a public pointer without
a documented non-NULL precondition must be checked, and a reachable NULL
dereference remains **CRITICAL**. A possible future direction discussed by the
maintainer is macro-based checks with Debug diagnostics/assertion redirection
and Release-specific behavior. That is a policy option, not a change assumed by
this report.

For the ADC fix pass, existing NULL checks were retained at every current call
site, including internal paths. ADC-N8 additionally guards the stack lookup
output pointers. No opt-out or Release removal was introduced while the future
safety harness is designed.

If such a policy is adopted later, document the API preconditions, the Debug
redirection, and the exact Release behavior, then revisit severity explicitly.
Compiling out a check changes how a violation is detected; it does not make an
invalid pointer valid or make its dereference safe. Until that decision is made,
the current “better safe than sorry” implementation and the existing findings
remain the baseline.

## X-M1 — Handle pointers are never NULL-checked (except I2C) — recalibrated to CRITICAL

All drivers except I2C dereference the register handle pointers (wired once in the
application `config.c`) without verifying they are non-NULL. Several drivers even declare
a `*_ERROR_NULL_HANDLE` code that is never returned. Recalibrated from MAJOR to
**CRITICAL** per the current legend: a NULL deref reachable from application config is
always CRITICAL.

- Affected: `Adc` (`adc.c:171-185`, `ADC_ERROR_NULL_HANDLE` at `adc.h:67` never used;
  reachable from the shipped `ExampleApp`, which never wires `config.handle`),
  `Timer_8_bit`, `Timer_8_bit_async`, `Timer_16_bit` (`TIMER_ERROR_NULL_HANDLE` documented
  but never returned).
- Impact: guaranteed NULL dereference if the application forgets to wire a handle field.
- Suggested fix: a shared `is_handle_initialised()` helper per driver (I2C already has
  one at `i2c.c:226-236`) used by every public entry point.

## X-M2 — Write-1-to-clear flags (TIFR, TWINT) mishandled

AVR interrupt flags clear by **writing a 1**. Several places write `0` (no effect) or rely
on incidental `|=` writes that clear the flag unintentionally:

- `timer_8_bit.c:657`, `timer_8_bit_async.c:751`, `timer_16_bit.c:839`: `*TIFR = 0U`
  instead of writing the flag masks.
- `i2c.c:301,503,562,1463`: direct `|=` on TWCR — writes TWINT=1 whenever the flag is
  pending, clearing it and restarting the TWI hardware mid-state.
- `i2c.c:887-891` and the READY-state fall-through in `process_helper_single`: ISR/process
  paths return without ever writing 1 to TWINT → on real hardware the TWI ISR re-fires
  immediately (TWINT is not auto-cleared on ISR entry) → infinite ISR loop.
- `adc.c:310-314`: the ADIF clear is commented out on target builds (only the
  `UNIT_TESTING` branch clears it) → stale ADIF + ADIE=1 risks an interrupt storm.
- Note: in `UNIT_TESTING`, `clear_twint` (`i2c.c:104-111`) is inverted
  (`&= ~TWINT_MSK`), so host tests validate the opposite semantics of the real hardware.

## X-M3 — Non-atomic 16-bit data shared between ISR and main loop

`volatile` alone does not make a 16-bit read-modify-write atomic on an 8-bit AVR.

- `Adc`: `static pair` shared ISR/main (`adc.c:298`), `pair->result` 16-bit
  (`adc.c:307` vs `adc.c:282`), `stack->index/count` (`adc_stack.c:105,153,226-227`).
- `Uart`: ring buffer `count` incremented in ISR, modified in main
  (`uart.c:171,830,859,875,889`).
- `Timebase`: `tick` written in `timebase_interrupt_callback`, read by
  `timebase_get_tick`, neither `volatile` nor atomic
  (`timebase_internal.h:44-54`, `timebase.c:362-380,497`).
- Suggested fix: compute derived values (`count = head - tail`) where possible;
  otherwise use short SREG-saving critical sections such as
  `ATOMIC_BLOCK(ATOMIC_RESTORESTATE)` from avr-libc `<util/atomic.h>`, rather
  than a bare `cli()/sei()` pair. See *Implementation and policy hints* above.

## X-M4 — Double-init guard is overridden in all three timers

`*_init` sets `ret = *_ERROR_ALREADY_INITIALISED` on double init, then immediately calls
`reconfigure()` which overwrites `ret` with OK. The documented guard is inoperative.

- `timer_8_bit.c:737-740`, `timer_8_bit_async.c:852`, `timer_16_bit.c:935`.
- Io handles this correctly (`io.c:47-51`).

## X-N1 — Documented contracts not honored in places

- LCD `hd44780_lcd_print` does not check NULL/length despite the documented
  `NULL_POINTER`/`SIZE_ERROR` returns; `hd44780_lcd_deinit` is declared but never
  defined (link error if called).
- Adc `adc_start/stop/process` return `adc_state_t` while the doc announces error codes;
  `adc_base_deinit` returns `void`.
- I2C `MINIMUM_REQUEST_SIZE = 1` contradicts the documented ">= 2".

## X-N2 — Host test stubs cannot detect hardware access-order/semantics bugs

Register stubs are flat memory: they cannot detect 16-bit access order through the TEMP
register (e.g. `timer_16_bit.c:699-700` writes TCNT low byte first; `uart.c:293` reads
UBRR high byte first) nor write-1-to-clear semantics (TIFR=0 writes). Several
MAJOR/CRITICAL findings are of exactly this kind and pass all host tests. Consider
enriching stubs to emulate these behaviors, per the AGENTS.md stub rules (realistic
hardware behavior). Since drivers perform direct stores into the stub cells, the value
written is observable after each call — a test-side W1C shadow
(`hw = old & ~written`) needs no write interception.

## X-N3 — Test coverage gaps (global)

- No test exercises ISR↔main races (host tests are single-threaded) — document as a
  known limitation or use the existing ISR wrappers (`test_isr_wrapper.h`,
  `test_isr_stub.h`) more systematically.
- Error paths rarely tested: arbitration loss, bus error 0x00, NACK on last byte,
  backlight with I2C not ready, double init, deinit, reconfigure mid-transfer.
- Invalid application configs never tested: `pin >= 8`, `port >= IO_PORT_COUNT`,
  unwired handle, `frequency == 0`, `duty_cycle > 100`, out-of-range id on functions
  that forget to validate it (`i2c_is_master_buffer_locked`, Timebase compute
  functions).
- `Drivers/Io/Tests/Stub/config.c:1` and `pinmapping.h:7` include `<avr/io.h>` in host
  builds, violating the AGENTS.md rule "never include `<avr/*>` under UNIT_TESTING".
