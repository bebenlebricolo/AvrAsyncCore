# Cross-cutting findings — 2026-12-17 static review

Systemic patterns observed across several components. See the Readme for context and
the severity legend. These are candidates for project-wide rules or shared fixes.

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
- Suggested fix: compute derived values (`count = head - tail`), or wrap critical
  sections in `cli()/sei()`, or use atomic 16-bit access patterns.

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
