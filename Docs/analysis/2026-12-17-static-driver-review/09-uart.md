# 09 — Uart driver (`Drivers/Uart/`)

Static review of `inc/uart.h`, `inc/uart_reg.h`, `private_inc/uart_private.h`,
`src/uart.c` and `Tests/`. The most rule-conformant component of the review. Findings
sorted by severity.

> **Follow-up 2026-12-19 — UART-C1 is NOT CONFIRMED as written.** The proposed
> interleaving requires the main context to run between two instructions of the
> same UDRE ISR (`state = READY` and the UDRIE clear). Normal AVR ISR entry
> prevents that interleaving unless nested interrupts are explicitly enabled,
> which this handler does not do. `uart_write` also sets TX_BUSY before re-arming
> UDRIE. **Do not count UART-C1 as an active CRITICAL** without a concrete
> instruction-level interleaving that reaches the reported stall. The original
> text below is retained only as the historical hypothesis.
>
> This does not prove the TX path race-free: the main-context call to
> `uart_tx_step` after re-arming UDRIE, and the shared TX count/tail accesses,
> need a separate analysis before assigning a new finding or severity.
>
> All other UART findings remain open in the current code. **UART-N2** should be
> considered **MAJOR** if the application callback is arbitrary or unbounded,
> because it can run in either ISR or main context; keep it MINOR only if the
> API explicitly imposes a short, ISR-safe callback contract. UART-M4 and N4
> overlap on the unexposed RX-overflow state and should be cross-referenced
> rather than counted as independent issues.

## CRITICAL (historical heading; UART-C1 is not confirmed in the 2026-12-19 follow-up)

### UART-C1 — TX hang race between UDRE-ISR completion and `uart_write` (NOT CONFIRMED as written, follow-up 2026-12-19)
> **Original hypothesis below is retained for traceability only; it is not
> confirmed as written. In particular, do not rely on its enum-size argument.**
- **Refs**: `src/uart.c:127-137` (`uart_tx_step` sets `state = UART_STATE_READY` at
  `:130` *before* clearing UDRIE at `:133`), racing `uart_write` (`:759-780`) which
  re-enables UDRIE on seeing READY. If the ISR's `&= ~UDRIE_MSK` lands after the
  main-context re-arm, UDRIE ends 0 with `tx_buffer.count > 0` and state TX_BUSY — and
  since `uart_process()` is a no-op in interrupt mode, no further UDRE interrupt ever
  fires → the transmission stalls permanently. `uart_state_t` is a 16-bit enum under
  avr-gcc, so the `state` read is itself non-atomic, widening the window.
- **Impact**: permanent TX hang in the deployed firmware (interrupt workflow only).
  Confidence: HYPOTHESIS — single-threaded host tests cannot see it; refute on hardware
  with a tight `uart_write` loop and observe stalls.
- **Suggested fix**: clear UDRIE *before* setting READY in `uart_tx_step`, or make
  completion a single ISR-owned write.

## MAJOR

### UART-M1 — 16-bit ring-buffer `count` shared between ISR and main without atomicity
- **Refs**: incremented in ISR (`uart.c:171`), read-modify-written in main
  (`uart_read` `:830`, `uart_read_byte` `:859`, `uart_flush_rx` `:889`), read by
  `uart_rx_available` (`:875`)
- `volatile` is present (`uart_private.h:58-60,69-71,85`) but a 16-bit RMW is not
  atomic on AVR: if the RX ISR increments `count` between the main loop's read and
  write, bytes are lost. Suggested fix: derive `count = head - tail` instead of
  maintaining a separate counter.
- **Implementation hint (2026-12-19)**: prefer the derived-count design; otherwise
  see `00-cross-cutting.md` → *Implementation and policy hints* and protect the
  head/tail/count snapshot or RMW with a short
  `ATOMIC_BLOCK(ATOMIC_RESTORESTATE)`. This does not by itself resolve the
  separate TX interleaving noted in the UART-C1 follow-up.

### UART-M2 — `reconfigure` during an ongoing TX leaves orphan bytes
- **Refs**: `src/uart.c:636-655` (`uart_reconfigure`) + `:597` (`uart_apply_config`
  resets state to READY)
- If `uart_write` is in progress (`TX_BUSY`, `tx_buffer.count > 0`), reconfigure resets
  the state to READY with UDRIE disarmed: queued bytes are orphaned and the TX-complete
  callback never fires.

### UART-M3 — `uart_get_baudrate` reads UBRR high byte first (new, second pass; verified)
- **Refs**: `src/uart.c:293` — `((*handle->UBRRH & 0x0FU) << 8U) | *handle->UBRRL`.
  Per the datasheet ("Accessing 16-Bit Registers"), a 16-bit read must read the **low**
  byte first (which latches the high byte into TEMP); reading high first returns
  whatever TEMP holds from an unrelated prior 16-bit access. The write path
  (`:94-95`, high first) is correct.
- **Impact**: `uart_get_baudrate` can report a garbage baud rate on target. Corrects
  the previous UART-N5 claim of full UBRR conformance. Flat-memory stub cannot catch it.
- **Suggested fix**: read `UBRRL` first, then `UBRRH`.

### UART-M4 — RX overflow is unobservable by the application (new, second pass; extends N4)
- **Refs**: `inc/uart.h:110` (`UART_ERROR_BUFFER_FULL` declared but never returned by
  any function), `private_inc/uart_private.h:85` + `src/uart.c:175` (`rx_overflow` set
  on drop, no public getter).
- **Impact**: silent data loss in real deployments; documented error code is dead.
- **Suggested fix**: add `uart_rx_overflowed(id, bool*)` or return
  `UART_ERROR_BUFFER_FULL` from a drain call, and document it.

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
  datasheet-conformant. **Correction (amendment):** the UBRR *read* order in
  `uart_get_baudrate` is not conformant — see `UART-M3`.

## Untested areas
- The ISR/main race (single-threaded host tests cannot cover it); `uart_read` with
  `max_length == 0`; `uart_flush_rx` / callback setter on non-initialized instances;
  reconfigure during TX_BUSY; 9-bit transfers; DOR with a full buffer (partially
  covered by `RxRingOverflow`).
