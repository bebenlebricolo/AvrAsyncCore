# IO driver — future pin-change interrupt (PCINT) / event support

Architecture note (2026-12-18). The IO driver (`Drivers/Io/`) is **polling-only**
today: `io_read()` samples `PINx` on demand and nothing reacts to pin changes on
their own. This note records the intended design for adding asynchronous
pin-change events later, so the work is not rediscovered from scratch.

## Why

Several use cases need edge notification instead of polling, e.g. a power switch
or button that should wake / trigger application logic without the main loop
busy-waiting on `io_read()`.

## Hardware facts (ATmega328P / ATmega328PB)

- Pin Change Interrupts are grouped per port: `PCICR.PCIE0` (PORTB), `PCIE1`
  (PORTC), `PCIE2` (PORTD); pin masks live in `PCMSK0/1/2`.
- One shared vector per group (`PCINT0_vect`, `PCINT1_vect`, `PCINT2_vect`); the
  ISR must identify which pin changed (read `PINx`, diff against last known state).
- A pin-change interrupt triggers on **any logical change** (both edges); there is
  no edge-selection register. Flag `PCIFx` in `PCIFR` is cleared by writing 1.
- On ATmega328PB there is no PORT A, so only three groups exist.

## Intended design

1. **Registration API** (additive, keeps the polling API untouched), e.g.
   `io_error_t io_register_pin_change_callback(uint8_t index, io_callback_t cb, void * user);`
   stored per LUT index in a small static table.
2. **Enable at init**: for LUT entries configured as inputs (`IO_IN_TRISTATE` /
   `IO_IN_PULL_UP`) with a registered callback, `io_init()` sets the corresponding
   `PCMSK` bit and `PCICR.PCIEx`. `io_deinit()` clears them.
3. **Short ISR rule**: the `PCINTx_vect` handler only records that a change
   happened (e.g. sets a bitmask / snapshots `PINx`); it never calls application
   code directly.
4. **Dispatch in the cooperative loop**: a new `io_process(void)` (called from the
   main loop, like other drivers' `process()` functions) diffs the snapshot against
   the last reported state, resolves the LUT index from port + pin, and invokes the
   registered callback with the new `io_state_t`. This keeps ISRs short and gives
   deterministic ordering.
5. **Debounce / filtering** stays application-side (callback or a module on top);
   the driver reports raw changes.

## Integration points in `Drivers/Io/src/io.c`

- `io_reg_config_t` gains `pcicr_reg`, `pcifr_reg`, `pcmsk_reg[IO_PORT_COUNT]`
  (app-provided register addresses, same pattern as `mcucr_reg`).
- `io_init()` / `io_deinit()` enable/disable PCINT masks; ISR + `io_process()`
  added under the same `ISR()` / `UNIT_TESTING` stub pattern used by the other
  drivers (see e.g. the TWI driver's ISR handling and its host stubs).
- Host tests: extend `Tests/Stub/config.c` with stubbed PCICR/PCIFR/PCMSK
  registers and drive `io_process()` from the test to assert callback dispatch.

## Open questions

- Callback signature: `(io_state_t new_state, void * user)` vs event struct.
- Whether `io_process()` should also re-drive outputs (currently write-only) —
  out of scope for this note.
