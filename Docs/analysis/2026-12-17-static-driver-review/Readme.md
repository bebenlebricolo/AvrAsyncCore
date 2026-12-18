# Static driver review — 2026-12-17

Read-only static analysis of every driver and module of AvrAsyncCore, performed on
2026-12-17. **No code was modified, nothing was compiled or executed.** Hardware behavior
was judged against the ATmega328P/328PB and ATtiny88 datasheets (see
`AGENTS.md` → *Hard references*).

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

| Level | Meaning |
|---|---|
| **CRITICAL** | Wrong hardware behavior on target, or possible memory corruption (OOB write). Must be fixed before any on-hardware use. |
| **MAJOR** | Incorrect behavior in real conditions (inverted logic, races, missing flag handling) or violation of a documented API contract. |
| **MINOR** | Style, documentation, dead code, or edge cases with limited impact. |

## Summary

| Component | CRITICAL | MAJOR | MINOR | Detail file |
|---|---|---|---|---|
| Io | 2 | 1 | 6 | [01-io.md](01-io.md) |
| Adc | 1 | 8 | 6 | [02-adc.md](02-adc.md) |
| I2c | 2 | 16 | 5 | [03-i2c.md](03-i2c.md) |
| Lcd_screen | 1 | 7 | 7 | [04-lcd-screen.md](04-lcd-screen.md) |
| Timer_8_bit | 2 | 4 | 3 | [05-timer-8-bit.md](05-timer-8-bit.md) |
| Timer_8_bit_async | 2 | 4 | 1 | [06-timer-8-bit-async.md](06-timer-8-bit-async.md) |
| Timer_16_bit | 1 | 5 | 1 | [07-timer-16-bit.md](07-timer-16-bit.md) |
| Timer_generic | 0 | 1 | 4 | [08-timer-generic.md](08-timer-generic.md) |
| Uart | 1 | 4 | 5 | [09-uart.md](09-uart.md) |
| Pwm | 1 | 4 | 2 | [10-pwm.md](10-pwm.md) |
| Timebase | 1 | 7 | 2 | [11-timebase.md](11-timebase.md) |
| Cross-cutting | — | — | — | [00-cross-cutting.md](00-cross-cutting.md) |

## How to use these files

Each component file lists findings sorted by severity, each with:

- a stable **ID** (`<COMPONENT>-<C|M|N><n>`) to reference in GitHub issues,
- **file:line** references,
- a short description, the **impact**, and a **suggested fix direction**,
- an **untested areas** section listing behaviors not covered by the current `Tests/`.

Suggested workflow: open one GitHub issue per CRITICAL/MAJOR finding (or group MINOR
findings per component), referencing the finding ID.

## Limitations of this analysis

- Purely static: no compilation, no execution, no test run. C-level validity beyond the
  cited points was not exhaustively checked; `CMakeLists.txt` wiring and the actual
  `ExampleApp/config.c` handle wiring were not audited.
- Host tests use flat-memory register stubs: they cannot detect **16-bit access order**
  (TEMP latching) or **write-1-to-clear** semantics — several findings below are exactly
  of this kind, which is why the tests pass while the hardware would misbehave.
- ISR↔main races cannot be exercised by the single-threaded host tests; they were
  identified by code inspection only.
