# Cross-cutting findings — 2026-12-17 static review

Systemic patterns observed across several components. See the Readme for context and
the severity legend. These are candidates for project-wide rules or shared fixes.

## Callback simplification addendum — 2026-12-21

Commit `75f8953` replaces the deferred I2C slave-callback subsystem with the
maintainer-selected inline application contract. Handlers run in ISR context
when interrupts are enabled, or in the main loop in polling mode, and must be
short, non-blocking and ISR-safe. Application code owns payload decoding,
buffers and flags. Previous deferred-callback status text below is historical.

Current validation: **49 mono-instance plus 5 two-instance I2C tests, 358 host
tests across 13 executables**, seeds 1–20 for both suites, a full AVR
`MinSizeRel` build and six isolated CMake profiles with `-Werror`. Other
cross-cutting qualifications and target-validation limits are unchanged.

## Current fix-pass addendum — 2026-12-21

`main` at `f3eb46b` also includes the UART documentation merge via PR #52. The
I2C branch `i2c_driver_fixes_after_analysis` at `e87f5cf` is **not merged at the
time of writing**. This addendum supplements, without deleting, the 2026-12-20
status section below.

| ID | Current branch status | Follow-up interpretation |
|---|---|---|
| X-M2 | **I2C FIXED IN CODE; TARGET VALIDATION PENDING** | TWCR writes use full-write helpers and the host models W1C instead of inverted flag semantics. Real target W1C/TEMP behavior remains unproven. |
| X-M3 | **I2C-M7 FIXED IN CODE; TARGET RACES PENDING** | Polling/ISR ownership is exclusive and documented short atomic sections protect transaction publication, snapshots, handle copies and deferred resume. Host tests do not prove ISR/main race freedom. |
| X-N1 | **I2C CONTRACTS FIXED ON BRANCH** | I2C-N2–N5 documentation, register mappings, reset helpers and linkage are completed. Original thermal documentation and historical status text are retained. |
| X-N3 | **I2C COVERAGE EXTENDED** | 56 mono-instance plus 5 direct two-instance tests cover bus errors, retries, NACK/last-byte paths, callbacks, reset and per-instance ISR errors. Full multi-instance bus simulation, real timing/races and target recovery remain open. Timer8BitAsync seed 4 is fixed in `a7c9c5f`. |

Validation on the I2C branch: **365 host tests across 13 executables**, 20
shuffled seeds per I2C suite, and six AVR profiles with `-Werror` before the
final comment-only documentation restoration. No hardware-in-the-loop validation
was run. See `03-i2c.md` for M8/M11/M12 qualifications and the final review scope.

## Current fix-pass status — 2026-12-20

This section is the current authority for the merged fix-pass scopes; the dated
sections below retain their historical branch snapshots.

- `main` at `92ef6dc` includes the transverse NULL/OOB pass via PR #47
  (`c284e93`), Timebase via PR #48 (`22b910b`), PWM via PR #49 (`a89a3df`),
  LCD via PR #50 (`e8cf753`) and UART via PR #51 (`92ef6dc`). Their scoped
  findings are **FIXED ON MAIN**, with residual limitations documented in their
  component files. LCD validation was 52 LCD tests within 308 host tests, and
  UART validation was 48 UART tests within 330 host tests, 20 shuffled seeds,
  TX/RX profile builds and an AVR MinSizeRel build. Independent follow-ups
  report no blocker. No hardware-in-the-loop validation was run. The full
  five-seed host shuffle passes 59/60 executable runs; the only failure is the
  unrelated `timer_8_bit_async` seed-4 order dependency outside these diffs.

| ID | Current status | Follow-up interpretation |
|---|---|---|
| X-M1 | **PARTIAL; SCOPED FIXES MERGED ON MAIN** | ADC/timer handle fixes and the IO/transverse handle-pointer fixes are on `main`; no whole-project handle audit is claimed. LCD print NULL/length guards are on `main` via PR #47. Reachable invalid dereferences remain the criterion for CRITICAL. |
| X-M2 | **PARTIAL; TARGET VALIDATION PENDING** | LCD/UART passes do not change the underlying W1C/TEMP evidence gap. UART adds a host-aware TXC clear helper, but flat stubs still cannot prove real write-1-to-clear behavior or 16-bit access order. |
| X-M3 | **PARTIAL; ADC/TIMEBASE/UART FIXES MERGED ON MAIN** | ADC, Timebase and UART RX/TX/publication atomic sections are on `main`; I2C-M7 remains open. Host tests do not prove ISR/main race freedom on target. |
| X-N1 | **PARTIAL; LCD/UART CONTRACTS MERGED ON MAIN** | ADC/IO contract fixes are on `main`. LCD contracts are merged via PR #50 and UART contracts via PR #51: callbacks are main-context deferred, legacy/accurate TXC modes are explicit, handle replacement is wire-once, and 9-bit/MPCM is rejected. The I2C minimum-length contradiction remains tracked in `03-i2c.md`. |
| X-N2 | **STILL VALID** | LCD stub rejected-write/FIFO handling and UART host-aware TXC clearing improved, but natural asynchronous I2C/USART interleaving, real HD44780 timing, W1C behavior and TEMP ordering still require target validation. |
| X-N3 | **PARTIAL** | LCD adds 52 tests and UART adds 48 tests covering lifecycle, byte streams, invalid contracts, retry/busy recovery, reset isolation, callback chaining and helper bounds. Remaining gaps include target races/timing, natural async I2C/USART, explicit i2c_get_state/timebase failure injection, multi-instance I2C and the other component gaps listed below. |

## Follow-up status — 2026-12-19

The sections below preserve the original 2026-12-17 snapshot. Four code states are
now tracked:

- `main` at `2008257`: the ADC fix branch `adc_fixes_after_analysis` is merged
  (PR #46), with the test/build evidence described in `02-adc.md`.
- Branch `flat_oob_memory_sanity_fixes` (transverse NULL/OOB pass): 12 code/test
  commits on top of `2008257`, not merged at the time of this note. Final
  validation: 233 tests across 12 host executables plus an AVR MinSizeRel build;
  two independent reviews with no remaining blocker; no hardware-in-the-loop
  validation. Scoped FIXED IN CODE statuses cover IO X-M1, I2C-N1, T8-C3,
  T8A-C3, T16-C2, LCD-C1/M3, PWM-M2 and TB-C1/M5; see the component files for
  commit evidence. Six module prescaler stubs were also aligned in `13a79c0`.
  This is code/host-test evidence only; it does not prove entire components or
  target hardware behavior.
- Branch `timebase_module_fixes_after_analysis` at `8aae367`: 26 Timebase tests
  within 250 host tests, five shuffled seeds and an AVR MinSizeRel build pass;
  two independent reviews and follow-ups report no blocker. TB-C2, TB-M1–M4,
  TB-M6–M8 and TB-N1–N4 are fixed in code; target validation and residual
  limitations remain documented in `11-timebase.md`.
- Branch `pwm_driver_fixes_after_analysis` at `702afe7`: 63 PWM tests within
  277 host tests, five final shuffled seeds and an AVR MinSizeRel build pass;
  independent reviews and follow-ups report no blocker. PWM-M1, PWM-M3–M9 and
  PWM-N1–N3 are fixed in code; target validation and residual limitations are
  documented in `10-pwm.md`.

The earlier read-only follow-up changed no code. Global findings remain partial
or open for the other components; in particular UART and I2C-M7 atomicity
(X-M3) remains open. Timebase TB-M1 is fixed in code on the Timebase branch.

| ID | Current status | Follow-up interpretation |
|---|---|---|
| X-M1 | **PARTIAL ON MAIN; ADC FIX MERGED ON MAIN; IO FIXED IN CODE ON TRANSVERSE BRANCH** | The three timer drivers validate their handle fields and UART already had checks, so the original scope was too broad. ADC-M7 is fixed with complete handle validation, deterministic defaults, ExampleApp wiring and lifecycle/ISR guards, now merged on `main` at `2008257` (PR #46). IO register pointers are fixed in code on `flat_oob_memory_sanity_fixes` in `1d32e0e`: `IO_ERROR_NULL_HANDLE` appended, all 13 application-wired register pointers validated at init/deinit, only the selected `pin_reg`/`port_reg` re-checked in the read/write hot paths, and a failed deinit preserves the initialised state; 16 IO host tests. CRITICAL applies only to a reachable invalid dereference, not as a blanket label. Host-test evidence only; no hardware validation. |
| X-M2 | **PARTIAL; ADC FIX MERGED ON MAIN** | Timer TIFR writes use W1C masks. The cited I2C API sites were changed, but raw TWCR read-modify-writes and inverted host `clear_twint` semantics remain. On `main` at `2008257`, ADC polling clears ADIF explicitly, the hardware ISR relies on vector-entry clearing, and init/reinit/stop/deinit clear pending ADIF. Real target W1C validation remains pending; no ADC interrupt storm was reproduced. |
| X-M3 | **PARTIAL; ADC FIX MERGED ON MAIN; TIMEBASE FIX ON BRANCH** | ADC-M5/M6 are fixed on `main` at `2008257` (PR #46): the static pair is removed and narrow SREG-saving sections protect documented lifecycle/stack invariants, the interrupt-mode process transaction and the 16-bit result copy. Polling hot paths and the ISR wrapper have no atomic section; every retained block documents its race and invariant. Single-threaded host tests do not prove race freedom. UART and I2C-M7 remain open; Timebase TB-M1 is fixed in code on `timebase_module_fixes_after_analysis` in `c0ee17b`, with target race validation still pending. `volatile` alone does not protect a 16-bit pointer or counter. |
| X-M4 | **FIXED IN CODE** | All three timer init functions now return `ALREADY_INITIALISED` before reconfigure on `main`. The original line references are historical. |
| X-N1 | **PARTIAL; ADC CONTRACTS MERGED ON MAIN; IO DOC GAP FIXED IN CODE ON TRANSVERSE BRANCH** | ADC-N1/N2 are fixed (lifecycle/process return types, const-correctness and Doxygen contracts aligned, call sites updated) and merged on `main` at `2008257` (PR #46). ADC-N7 also documents the stop-before-active-unregister contract. On `flat_oob_memory_sanity_fixes`, the IO `io_read` `IO_ERROR_CONFIG` Doxygen gap is fixed in code in `1d32e0e`. LCD contract issues and the I2C minimum-length contradiction remain open on `main`; their status is tracked in their own component files. |
| X-N2 | **STILL VALID** | Flat stubs still cannot prove TEMP order, real W1C behavior, or async timing. ADC host tests now use the correct host integer ABI and model ADLAR/ADIF behavior explicitly, but this does not prove target hardware semantics. Timer_16_bit TCNT was fixed; UART UBRR read order and I2C TWINT semantics remain concrete examples. |
| X-N3 | **PARTIAL** | Earlier passes added IO invalid-LUT, timer NULL/double-init, several I2C error-path and extensive ADC lifecycle/reinit/alignment/stack tests; ADC empty stacks, NULL stack/output lookup arguments and active-channel unregister protection are covered too, and the IO `<avr/io.h>` host-stub issue is fixed. On the transverse branch `flat_oob_memory_sanity_fixes`, host tests now also cover the IO NULL register handle (16 IO tests, `1d32e0e`), `i2c_is_master_buffer_locked` with invalid ids in both lock states (26 I2C tests, `4e6b217`) and NULL prescaler lookups in the three timers (17/19/20 tests, `a086ae7`/`e1287a9`/`3bceb0b`); six PWM/Timebase prescaler stubs were aligned with the NO_CLOCK NULL contract (`13a79c0`). The Timebase branch at `8aae367` adds 26 tests covering invalid ids, setup/dry-run errors, arithmetic boundaries, ISR accumulator and multi-instance callbacks, deinit and reinit contracts, plus a software PWM zero-frequency test. The PWM branch at `702afe7` adds 63 tests covering cross-instance timer targeting, invalid configurations, arithmetic boundaries, zero TOP/prescalers, software start, and multi-instance error ordering. Still uncovered: ISR/main races on hardware, multi-instance I2C, bus error `0x00`, several NACK paths, double `io_init`, `io_write` out-of-range/`IO_STATE_UNDEFINED`, real W1C/async timing, and the residual PWM/Timebase stub paths documented in `10-pwm.md` and `11-timebase.md`. |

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
