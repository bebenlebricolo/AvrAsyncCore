# 09 — Uart driver (`Drivers/Uart/`)

Static review of `inc/uart.h`, `inc/uart_reg.h`, `private_inc/uart_private.h`,
`src/uart.c` and `Tests/`. The most rule-conformant component of the review. Findings
sorted by severity.

## MAJOR

### UART-M1 — 16-bit ring-buffer `count` shared between ISR and main without atomicity
- **Refs**: incremented in ISR (`uart.c:171`), read-modify-written in main
  (`uart_read` `:830`, `uart_read_byte` `:859`, `uart_flush_rx` `:889`), read by
  `uart_rx_available` (`:875`)
- `volatile` is present (`uart_private.h:58-60,69-71,85`) but a 16-bit RMW is not
  atomic on AVR: if the RX ISR increments `count` between the main loop's read and
  write, bytes are lost. Suggested fix: derive `count = head - tail` instead of
  maintaining a separate counter.

### UART-M2 — `reconfigure` during an ongoing TX leaves orphan bytes
- **Refs**: `src/uart.c:636-655` (`uart_reconfigure`) + `:597` (`uart_apply_config`
  resets state to READY)
- If `uart_write` is in progress (`TX_BUSY`, `tx_buffer.count > 0`), reconfigure resets
  the state to READY with UDRIE disarmed: queued bytes are orphaned and the TX-complete
  callback never fires.

## MINOR

- **UART-N1** TXC is never used: "TX complete" is signaled when the last byte is loaded
  into UDR, not when it is shifted out on the wire — optimistic semantics; matters if
  the app changes baud rate right after. (`uart.c:120-138`, empty TXC handler
  `:946-953`)
- **UART-N2** The TX-complete callback runs in ISR context when the UDRE interrupt is
  used (`uart.c:127-138` called from `uart_isr_udre_handler`) — a long app callback
  would violate the "short ISR" rule; not documented as a constraint.
- **UART-N3** `uart_flush_rx` and `uart_set_tx_complete_callback` don't check
  `is_initialised`, unlike `uart_read`/`uart_read_byte`/`uart_process` (internal-state
  only, so benign, but internally inconsistent). `uart.c:882-895`, `:683`
- **UART-N4** 9-bit mode is configurable but unusable in transfers: TXB8 is never
  sent, RXB8 never read. MPCM bit is defined but has no API. `rx_overflow` is set on RX
  overflow (`uart.c:174-177`, tested) but not exposed through any public API.
- **UART-N5** Register map, UBRR computation (bounds 0..4095, U2X read back from
  hardware before computing), UCSRnA-before-UDR read order, and UDRE-before-write are
  all datasheet-conformant — no hardware alignment issues found.

## Untested areas
- The ISR/main race (single-threaded host tests cannot cover it); `uart_read` with
  `max_length == 0`; `uart_flush_rx` / callback setter on non-initialized instances;
  reconfigure during TX_BUSY; 9-bit transfers; DOR with a full buffer (partially
  covered by `RxRingOverflow`).
