# Static driver review — 2026-12-17

Read-only static analysis of every driver and module of AvrAsyncCore, performed on
2026-12-17. **No code was modified, nothing was compiled or executed.** Hardware behavior
was judged against the ATmega328P/328PB and ATtiny88 datasheets (see
`AGENTS.md` → *Hard references*).

## Follow-up — 2026-12-19 (current-code re-review)

A read-only follow-up re-checked the findings against `main` at `b547475`.
The 2026-12-18 fix passes for IO, I2C and the timers are merged on `main`;
ADC, LCD, UART, PWM and Timebase had no functional changes since the original
review. **No driver/module code or test was changed, and no build or test was
run during this follow-up.**

The original findings and stable IDs are retained for traceability. Some
erroneous snapshot sentences are explicitly corrected and marked with the
follow-up date. A `FIXED` annotation means that the cited code change exists;
it does **not** prove hardware correctness, complete resolution, or test
execution. Where this follow-up disagrees with an earlier annotation, the dated
`Follow-up 2026-12-19` note is authoritative. In particular:

- `volatile` does not make a shared 16-bit access atomic;
- flat host stubs do not validate TEMP access order, real write-1-to-clear
  behavior, or asynchronous-timer timing;
- a hypothesis is not a confirmed CRITICAL finding; trigger conditions and
  confidence must be stated separately from severity.

The summary below preserves the **original** severity counts. It is not a
current open-issue count, and the C/M/N letter in an ID and the section
headings are historical grouping, not current severity labels. Read the latest
dated note in each finding for its current status and severity.

Three new follow-up findings were added for public prescaler helpers that
dereference NULL without a documented precondition: **T8-C3**, **T8A-C3**, and
**T16-C2**. They are OPEN/CRITICAL under the reachable-NULL rule and are not
included in the original counts below.

See `00-cross-cutting.md` → *Implementation and policy hints* for avr-libc
`ATOMIC_BLOCK(ATOMIC_RESTORESTATE)` guidance and the possible future
Debug/Release NULL-check policy. These are documentation pointers only; they do
not change the current code or the severity of the existing findings.

## ADC fix-pass amendment — 2026-12-19

Branch `adc_fixes_after_analysis` contains fixes for **ADC-M1–M10** and
**ADC-N1–N8**. Independent review of that series added **ADC-M10** (stale ADMUX
channel before the first conversion); final review added **ADC-N7** (active-channel
removal while enabled) and **ADC-N8** (NULL stack lookup outputs). All three are
fixed on the branch and excluded from the original severity counts below.
A subsequent maintainer-review refinement narrowed the ADC atomic sections to
documented critical invariants; polling hot paths and the ISR wrapper no longer
disable interrupts, while dynamic stack mutations remain transactional.

Unlike the earlier read-only follow-up, this fix pass compiled and executed the
tests: 29 ADC driver tests, 11 ADC stack tests, all 12 host suites, and the AVR
`MinSizeRel` build pass. No hardware-in-the-loop test was run. Status annotations
for this branch mean **FIXED IN CODE**, with target validation still required
for ISR/main races, real W1C behavior and peripheral timing. See `02-adc.md` for
the finding-by-finding evidence and `00-cross-cutting.md` for the global impact.

## Transverse NULL/OOB fix-pass amendment — 2026-12-19

Branch `flat_oob_memory_sanity_fixes` (12 code/test commits, based on `main` at
`2008257` — which already merges the ADC fix pass via PR #46 — and not merged
back at the time of writing) fixes a scoped set of reachable NULL-dereference /
OOB findings: **X-M1 (IO portion only)**, **T8-C3**, **T8A-C3**, **T16-C2**,
**LCD-C1**, **LCD-M3**, **PWM-M2**, **TB-C1**, **TB-M5** and **I2C-N1**. No
other finding is marked fixed by this pass, and no whole component is claimed
proven. The pass is merged on `main` via PR #47 (`c284e93`), so its current
scoped finding statuses are **FIXED ON MAIN**.

Unlike the earlier read-only follow-up, this pass compiled and ran the tests:
233 host tests across the 12 host executables plus the AVR `MinSizeRel` build,
then two independent reviews with no remaining blocker. **No
hardware-in-the-loop validation was run.** Here **FIXED IN CODE** means the
cited change and its host-test evidence exist on the branch; target validation
(real W1C behavior, peripheral timing, ISR/main races) is still required. Where
this amendment disagrees with the earlier 2026-12-19 read-only follow-up
(notably T8-C3/T8A-C3/T16-C2, listed OPEN there), this amendment is
authoritative.

| Scoped ID | Commit(s) | FIXED IN CODE — change and test evidence on the branch |
|---|---|---|
| X-M1 (IO handle pointers only) | `1d32e0e` | New `IO_ERROR_NULL_HANDLE`; all 13 application-wired register pointers validated before init/deinit register access, selected `pin_reg`/`port_reg` rechecked in read/write hot paths; failed deinit keeps the driver initialised. Tests cover every pointer and rejected register access. The same commit completes the `io_read`/`io_write` Doxygen `@return` lists, closing the IO-M2 `io_read` doc gap. (Timer/ADC portions of X-M1 were already fixed on `main` / via PR #46.) |
| T8-C3 | `a086ae7` | `timer_8_bit_prescaler_from_value(NULL)` returns the documented NO_CLOCK sentinel instead of dereferencing NULL; signature preserved. Tests: NULL, valid and unknown lookups; PWM/Timebase prescaler stubs aligned in `13a79c0`. |
| T8A-C3 | `e1287a9` | Same NULL → NO_CLOCK guard in `timer_8_bit_async_prescaler_from_value`; lookup regression tests; stubs aligned in `13a79c0`. |
| T16-C2 | `3bceb0b` | Same NULL → NO_CLOCK guard in `timer_16_bit_prescaler_from_value`; lookup regression tests; stubs aligned in `13a79c0`. |
| LCD-C1, LCD-M3 | `28ced74`, `11f3ee6` | `hd44780_lcd_print` rejects NULL `buffer` (`NULL_POINTER`) and zero/excessive `length` (`SIZE_ERROR`) before the command sequencer stores the message, so the first `process()` no longer reads `buffer[0]` on an invalid request. Tests: rejected requests, sequencer inactivity, valid boundaries; `11f3ee6` keeps these argument errors out of the device error counter. |
| PWM-M2 | `c0a4897`, `e1f92e3` | New `PWM_ERROR_NULL_POINTER` (appended, existing values unchanged); `pwm_config_single`/`pwm_probe_config` reject NULL `properties`/`clock_freq` before any dereference or driver dispatch, index-error precedence preserved. Regression tests for hardware and software calls; PWM timebase stub mirrors the Timebase guards (`e1f92e3`). |
| TB-C1, TB-M5 | `7123b1c`, `52936e0` | `timebase_compute_period_from_frequency` and `timebase_compute_frequency_from_period` validate `id` before touching `timebase_static_config` and reject NULL input/output pointers; index-before-NULL precedence pinned by combined invalid-id + NULL tests; Doxygen return contracts completed. |
| I2C-N1 | `4e6b217` | `i2c_is_master_buffer_locked` validates `id` before reading `master_buffer` and fails closed (`true`) on an unknown instance; bool API preserved. Tests: invalid ids in both lock states. |

Adjacent gap deliberately left out: `timebase_compute_timer_parameters` (directly
and via `convert_timescale_to_frequency`) still indexes
`timebase_static_config[id]` without an `is_index_valid(id)` check. That id gap
was open after this pass and is fixed later as **TB-C2** in `462ed5d`; see the
Timebase fix-pass amendment below.

## Timebase fix-pass amendment — 2026-12-19

Branch `timebase_module_fixes_after_analysis` at `8aae367`, based on `main` at
`c284e93` (PR #47 merged), fixes **TB-C2**, **TB-M1–M4**, **TB-M6–M8** and
**TB-N1–N4**. TB-C1/TB-M5 were already fixed by PR #47. New IDs **TB-C2**,
**TB-M8**, **TB-N3** and **TB-N4** were added during this pass and are excluded
from the original severity counts below. TB-M4 is resolved as an
application-owned-start documentation contract; TB-N2 follows the maintainer's
selected stop-and-disable deinit contract. The pass is merged on `main` via
PR #48 (`22b910b`), so its current finding statuses are **FIXED ON MAIN**.

Validation: **26 Timebase tests within 250 host tests across 12 executables**,
five shuffled GoogleTest seeds, and the AVR `MinSizeRel` build pass. Two
independent reviews and their follow-up rounds report no remaining blocker or
new regression. AVR disassembly confirms the SREG-saving 16-bit tick read in
`timebase_get_tick`. **No hardware-in-the-loop validation was run.** Both
conversion directions use configuration-time 64-bit intermediates and their AVR
helper routines; target flash/cycle budget and ISR/main behavior still require
target evaluation. See `11-timebase.md` for commit-level evidence and residual
stub, lifecycle and pre-existing limitations.

## PWM fix-pass amendment — 2026-12-19

Branch `pwm_driver_fixes_after_analysis` at `702afe7`, based on `main` at
`22b910b` (PR #48 merged), fixes **PWM-M1**, **PWM-M3–M9** and **PWM-N1–N3**.
PWM-M2 was already fixed by PR #47. New IDs **PWM-M6**, **PWM-M7**, **PWM-M8**,
**PWM-M9** and **PWM-N3** were added during this pass and are excluded from the
original severity counts below. The pass is merged on `main` via PR #49
(`a89a3df`), so its current finding statuses are **FIXED ON MAIN**.

Validation: **63 PWM tests within 277 host tests across 12 executables**, five
final shuffled GoogleTest seeds (20 additional seeds during the pass), and the
AVR `MinSizeRel` build pass. Independent safety and contract reviews, including
follow-up rounds, report no remaining blocker or new regression. **No
hardware-in-the-loop validation was run.** Final review also confirmed explicit
32-bit OCR/ICR/TOP increments to prevent AVR denominator wrap and frequency
reporting only after successful register writes. See `10-pwm.md` for
commit-level evidence and residual hardware, stub and pre-existing limitations.

## LCD fix-pass amendment — 2026-12-20

Branch `lcd_driver_fixes_after_analysis` at `c23e2ad`, based on `main` at
`a89a3df` (PR #49 merged), resolves **LCD-M1**, **LCD-M2**, **LCD-M4–M7** and
**LCD-N1–N7**. LCD-C1/LCD-M3 were already fixed by PR #47. Independent review
follow-ups added **LCD-M8**, **LCD-M9** and **LCD-N8–N14**, all resolved in
code or by a documented contract and excluded from the original severity counts.
LCD-N4 documents the asynchronous caller-buffer lifetime without adding a RAM
copy; LCD-N8 remains MINOR because recovery is cooperative and a permanent lock
requires a permanently unavailable bus, which is still a target hypothesis. The
pass is merged on `main` via PR #50 (`e8cf753`), so its current finding statuses
are **FIXED ON MAIN**.

Validation: **52 LCD tests within 308 host tests across 12 executables**, 20
shuffled LCD seeds, and the AVR `MinSizeRel` build pass. Independent safety and
contract reviews, including follow-up rounds, report no remaining blocker or
new regression. A five-seed shuffle of every host executable passes 59/60 runs;
the only failure is the unrelated `timer_8_bit_async` seed-4 order dependency
outside the LCD diff. **No hardware-in-the-loop validation was run.** See
`04-lcd-screen.md` for commit-level evidence and residual target/stub limits.

## UART fix-pass amendment — 2026-12-20

Branch `uart_driver_fixes_after_analysis` at `d1d5827`, based on `main` at
`e8cf753` (LCD PR #50 merged), resolves or documents **UART-C2**, **UART-M1–M8**
and **UART-N1–N9**. UART-C1 is refuted as written and is not counted as an active
CRITICAL; the distinct reachable stale-UDRE race is tracked as UART-C2. New IDs
are excluded from the original severity counts. The pass is merged on `main`
via PR #51 (`92ef6dc`), so its current finding statuses are **FIXED ON MAIN**.

Validation: **48 UART tests within 330 host tests across 12 executables**, 20
shuffled UART seeds, TX-only/RX-only profile builds with `-Werror`, and the AVR
`MinSizeRel` build pass. Independent TX and safety reviews, including follow-up
rounds, report no remaining blocker or regression. A five-seed shuffle of every
host executable passes 59/60 runs; the only failure is the unrelated
`timer_8_bit_async` seed-4 order dependency outside this diff. **No
hardware-in-the-loop validation was run.**

`wait_for_txc` defaults to `false`, preserving legacy completion without a TX
vector and preserving positional config initializers. Accurate mode is opt-in:
it clears stale TXC after every UDR load and requires the RX/UDRE/TXC handlers
plus regular `uart_process()` calls. Callbacks are always deferred to main
context. See `09-uart.md` for finding-level evidence, migration wiring and
residual target-validation limits.

## Callback simplification addendum — 2026-12-21

Commit `75f8953` simplifies the I2C slave callback design following maintainer
feedback. **I2C-M10 is now resolved by an explicit inline application contract**:
handlers run in the ISR when `interrupt_enabled=true`, or in the main loop in
polling mode. They must be short, non-blocking and ISR-safe; the application owns
payload decoding, buffers and flags. The deferred-event machinery and its
clock-stretch/lifecycle complexity were removed. The previous M10 amendment
below is retained as history, not as the current design.

Current validation: **49 mono-instance plus 5 two-instance I2C tests, 358 host
tests across 13 executables**, seeds 1–20 for both I2C suites, a full AVR
`MinSizeRel` build and six isolated CMake profile builds with `-Werror`.
Other finding statuses are unchanged. Original thermal documentation and
historical review text are preserved. No hardware-in-the-loop validation was run.

## I2C and Timer8BitAsync fix-pass amendment — 2026-12-21

Branch `i2c_driver_fixes_after_analysis` at `e87f5cf`, based on `main` at
`f3eb46b`, is **not merged at the time of writing**. It resolves or documents
**I2C-M1, M2, M7, M9, M10, M12, M13 and N2–N5**, adds **I2C-M17/M18**, and
implements application-owned recovery for **I2C-M11** without an automatic
timeout. **I2C-M8 remains unconfirmed** and M13 remains a defensive correction;
neither is reopened without a concrete trigger. C1/C2, M3–M6, M14–M16 and N1
were already fixed on `main`. See `03-i2c.md` for the finding-by-finding status,
commit evidence and residual target-validation limits. Original review text and
the original thermal documentation are retained; `e87f5cf` restores documentation
that was too broadly rewritten during the pass.

Validation: **56 mono-instance I2C tests plus 5 two-instance tests, 365 host
tests across 13 executables**, 20 shuffled seeds for each I2C suite, and six AVR
implementation profiles with `-Werror`. The Timer8BitAsync seed-4 order
dependency is fixed in `a7c9c5f` by using the existing fixture; its 19 tests pass
with seeds 1–20. AVR `MinSizeRel` and profile builds passed before the final
comment-only documentation restoration. Final deferred-callback design review
reports no code-correctness blocker; a final whole-branch review remains
separate. **No hardware-in-the-loop validation was run.** Real W1C/timing,
ISR/main races, clock stretching, post-STOP readdress behavior and bus-lock
recovery remain target-validation work. I2C-M11 is an application-owned
recovery contract, not an automatic timeout.

The summary table below retains its 2026-12-20 snapshot for traceability; this
amendment and `03-i2c.md` are authoritative for current I2C and Timer8BitAsync
status on the branch.

## Amendment — 2026-12-17 (second independent pass merged)

This report was amended on 2026-12-17 after a second, fully independent static review
(performed blind, without reading this report) was cross-checked against it:

- Findings unique to the second pass were merged in with the next free IDs (e.g.
  `I2C-C2`, `LCD-C1`, `UART-C1`, `ADC-M8`). Every point on which the two passes
  diverged was re-verified directly in the source before merging.
- Severities were recalibrated to the current legend: NULL dereference or OOB write
  reachable from application code/config is **CRITICAL**; a bounded
  wrong-hardware-setting (e.g. inverted PUD bit) is **MAJOR**; when unsure, the higher
  level is kept. Recalibrated findings keep their stable ID and are marked
  "(recalibrated ...)" — the C/M/N letter in an ID reflects its original class.
- Known correction: `09-uart.md` UART-N5 claimed full UBRR datasheet conformance — the
  read order in `uart_get_baudrate` (`uart.c:293`, high byte first) is wrong; see the
  new `UART-M3`.

## Purpose

This review serves two goals:

1. **Driver ↔ hardware parity**: verify that each driver manipulates the right
   registers, bits, flags and access sequences for the real AVR8 peripherals.
2. **Safety**: verify the project rules from `AGENTS.md` (explicit error enums, NULL
   checks, non-blocking state machines, static-first, short ISRs, no dynamic allocation)
   and hunt for memory-safety issues (OOB access, NULL dereference, torn 16-bit
   reads/writes between ISR and main loop).

The output of this review is meant to feed **GitHub issues** (bugs and improvements)
so that the remaining work can be tracked. Each finding carries a stable ID
(e.g. `I2C-C1`) that can be referenced in issue titles/bodies.

## Scope

| # | Component | Path | Files reviewed |
|---|---|---|---|
| 01 | Io | `Drivers/Io/` | `inc/io.h`, `src/io.c`, `Tests/` |
| 02 | Adc | `Drivers/Adc/` | `inc/adc.h`, `inc/adc_reg.h`, `private_inc/adc_stack.h`, `src/adc.c`, `src/adc_stack.c`, `Tests/` |
| 03 | I2c | `Drivers/I2c/` | `inc/i2c.h`, `inc/i2c_private.h`, `inc/i2c_reg.h`, `src/i2c.c`, `Tests/` (incl. TWI stub + bus simulator) |
| 04 | Lcd_screen | `Drivers/Lcd_screen/` | `inc/HD44780_lcd.h`, `inc/HD44780_lcd_private.h`, `src/HD44780_lcd.c`, `Tests/` |
| 05 | Timer_8_bit | `Drivers/Timers/Timer_8_bit/` | `inc/timer_8_bit.h`, `inc/timer_8_bit_reg.h`, `src/timer_8_bit.c`, `Tests/` |
| 06 | Timer_8_bit_async | `Drivers/Timers/Timer_8_bit_async/` | `inc/timer_8_bit_async.h`, `inc/timer_8_bit_async_reg.h`, `src/timer_8_bit_async.c`, `Tests/` |
| 07 | Timer_16_bit | `Drivers/Timers/Timer_16_bit/` | `inc/timer_16_bit.h`, `inc/timer_16_bit_reg.h`, `src/timer_16_bit.c`, `Tests/` |
| 08 | Timer_generic | `Drivers/Timers/Timer_generic/` | `inc/timer_generic.h`, `src/timer_generic.c`, `Tests/` |
| 09 | Uart | `Drivers/Uart/` | `inc/uart.h`, `inc/uart_reg.h`, `private_inc/uart_private.h`, `src/uart.c`, `Tests/` |
| 10 | Pwm (module) | `Modules/Pwm/` | `inc/pwm.h`, `src/pwm.c`, `Tests/` |
| 11 | Timebase (module) | `Modules/Timebase/` | `inc/timebase.h`, `inc/timebase_internal.h`, `src/timebase.c`, `Tests/` |

Cross-cutting (systemic) findings are in [`00-cross-cutting.md`](00-cross-cutting.md).

## Method

For each component, four axes were analyzed:

1. **Hardware alignment** — registers, bit fields, flag semantics (incl. write-1-to-clear
   flags such as TIFR/TWINT), 16-bit access order via TEMP register, timing assumptions.
2. **Architecture conformance** — `AGENTS.md` rules: error enum with `*_ERROR_OK` first,
   NULL checks, `get_default_config()` + unitary get/set + `init/reconfigure/deinit` +
   `start/stop`, snake_case naming, static-first, consistency between components.
3. **Potential bugs & untested areas** — state-machine inconsistencies, races, off-by-one,
   overflows, missing flag clears; cross-referenced with the existing `Tests/` suites to
   list what is *not* covered.
4. **Safety** — OOB memory access, NULL dereference, use of uninitialized state,
   long work inside ISRs, non-atomic 16-bit accesses shared between ISR and main loop.

## Severity legend

Legend revised in the 2026-12-19 follow-up. The original counts below were
assigned under the 2026-12-17 legend and are retained only as historical counts.

| Level | Meaning |
|---|---|
| **CRITICAL** | Possible memory corruption (including a reachable NULL/OOB access), or a credible failure mode that can hang/livelock the firmware or break a required real-time reaction. Record the trigger and confidence; an unconfirmed hypothesis is not counted as a confirmed CRITICAL. |
| **MAJOR** | Incorrect behavior in real conditions (inverted logic, races, missing flag handling), a bounded wrong hardware setting, or violation of a documented API contract. |
| **MINOR** | Style, documentation, dead code, or edge cases with limited impact. |

> **Status note — 2026-12-21**: the table below is the historical 2026-12-20
> snapshot. See the I2C and Timer8BitAsync fix-pass amendment above and
> `03-i2c.md` for current branch status; no original status rows were removed.

## Summary

| Component | CRITICAL | MAJOR | MINOR | Current status (2026-12-20) | Detail file |
|---|---:|---:|---:|---|---|
| Io | 2 | 1 | 6 | Code fixes present on `main`. X-M1 IO handle-pointer portion merged on `main` via PR #47 (`c284e93`, commit `1d32e0e`), which also closes the `io_read` `IO_ERROR_CONFIG` doc gap (IO-M2); the global PUD side effect still needs follow-up. | [01-io.md](01-io.md) |
| Adc | 1 | 8 | 6 | Fixes for M1–M10/N1–N8 merged on `main` via PR #46 (`2008257`); M10/N7/N8 were added during review and are excluded from the original counts. Target hardware validation remains pending. | [02-adc.md](02-adc.md) |
| I2c | 2 | 16 | 5 | C1/C2 fixed; M2/M7/M12 partial; M8 not confirmed as written; M10/M11 open. I2C-N1 merged on `main` via PR #47 (`c284e93`, commit `4e6b217`); other N findings unchanged. | [03-i2c.md](03-i2c.md) |
| Lcd_screen | 1 | 7 | 7 | LCD-C1/LCD-M3 fixed on `main` via PR #47. LCD-M1/M2/M4–M9 and LCD-N1–N14 merged on `main` via PR #50 (`e8cf753`); new IDs are excluded from the original counts. Target validation and residual stub limits remain documented. | [04-lcd-screen.md](04-lcd-screen.md) |
| Timer_8_bit | 2 | 4 | 3 | C/M code fixes present on `main`; T8-C1 severity reinterpreted as MAJOR; N1–N3 open. T8-C3 merged on `main` via PR #47 (`c284e93`, commit `a086ae7`). | [05-timer-8-bit.md](05-timer-8-bit.md) |
| Timer_8_bit_async | 2 | 4 | 1 | Fixes present on `main` except T8A-M3 hardware validation; T8A-C1 severity reinterpreted as MAJOR. T8A-C3 merged on `main` via PR #47 (`c284e93`, commit `e1287a9`). A separate seed-4 test-order dependency remains outside the LCD/UART passes. | [06-timer-8-bit-async.md](06-timer-8-bit-async.md) |
| Timer_16_bit | 1 | 5 | 1 | C/M code fixes present on `main`; handle count corrected to 13; N1 open. T16-C2 merged on `main` via PR #47 (`c284e93`, commit `3bceb0b`). | [07-timer-16-bit.md](07-timer-16-bit.md) |
| Timer_generic | 0 | 1 | 4 | M1/N4 fixed; N1–N3 open; no follow-up severity change. | [08-timer-generic.md](08-timer-generic.md) |
| Uart | 1 | 4 | 5 | UART-C1 refuted as written. UART-C2, M1–M8 and N1–N9 merged on `main` via PR #51 (`92ef6dc`); new IDs are excluded from the original counts. Legacy mode is preserved by default; accurate TXC mode is opt-in. Target validation remains documented. | [09-uart.md](09-uart.md) |
| Pwm | 1 | 4 | 2 | PWM-M2 fixed on `main` via PR #47. PWM-M1, PWM-M3–M9 and PWM-N1–N3 merged on `main` via PR #49 (`a89a3df`); new IDs are excluded from the original counts. Target validation and residual stub/pre-existing limitations remain documented. | [10-pwm.md](10-pwm.md) |
| Timebase | 1 | 7 | 2 | TB-C1/TB-M5 fixed on `main` via PR #47. TB-C2, TB-M1–M4, TB-M6–M8 and TB-N1–N4 merged on `main` via PR #48 (`22b910b`); new IDs are excluded from the original counts. Target validation and residual stub/lifecycle limitations remain documented. | [11-timebase.md](11-timebase.md) |
| Cross-cutting | — | — | — | Original systemic statements are historical; see the dated status table in the file. | [00-cross-cutting.md](00-cross-cutting.md) |

## How to use these files

Each component file lists findings sorted by severity, each with:

- a stable **ID** (`<COMPONENT>-<C|M|N><n>`) to reference in GitHub issues,
- **file:line** references,
- a short description, the **impact**, and a **suggested fix direction**,
- an **untested areas** section listing behaviors not covered by the current `Tests/`.

Suggested workflow: open one GitHub issue per confirmed CRITICAL/MAJOR finding
(or group MINOR findings per component), referencing the finding ID. Before
opening or closing an issue, check the latest dated follow-up note: a code fix,
a host-test assertion, and hardware validation are three different states.

## Limitations of this analysis

- Purely static: no compilation, no execution, no test run. C-level validity beyond the
  cited points was not exhaustively checked; `CMakeLists.txt` wiring and the actual
  `ExampleApp/config.c` handle wiring were not audited.
- Host tests use flat-memory register stubs: they cannot detect **16-bit access order**
  (TEMP latching) or **write-1-to-clear** semantics — several findings below are exactly
  of this kind, which is why the tests pass while the hardware would misbehave.
- ISR↔main races cannot be exercised by the single-threaded host tests; they were
  identified by code inspection only.
- The 2026-12-19 follow-up was also static: it did not run tests, exercise hardware,
  or exhaustively re-audit CMake and every application handle wiring. Original
  `file:line` references are snapshot references and may have drifted after fixes.
