# 09 — Uart driver (`Drivers/Uart/`)

Static review of `inc/uart.h`, `inc/uart_reg.h`, `private_inc/uart_private.h`,
`src/uart.c` and `Tests/`. The most rule-conformant component of the review. Findings
sorted by severity.

## Merge status — 2026-12-20

The UART fix pass is merged on `main` via PR #51 (`92ef6dc`). **UART-C2**,
**UART-M1–M8** and **UART-N1–N9** are therefore **FIXED ON MAIN**; UART-C1
remains refuted as written. The branch section below is retained as the
validation snapshot. Target validation and the documented legacy/accurate-mode
limits are unchanged.

## UART fix pass status — 2026-12-20

Branch `uart_driver_fixes_after_analysis` at `d1d5827`, based on `main` at
`e8cf753` (LCD PR #50 merged), is retained as the validation snapshot; the merge
status above is the current authority. It resolves or explicitly documents the
original findings and the follow-up findings added during independent reviews.
**UART-C2**, **UART-M5–M8** and **UART-N6–N9** are new and excluded from the
original severity counts. Original findings and references remain as historical
snapshots below.

**Validation performed:** 48 UART tests pass within 330 tests across 12 host
executables; 20 shuffled UART seeds pass; TX-only and RX-only profiles compile with
`-Werror`; the AVR `MinSizeRel` build passes. AVR disassembly confirms low-byte-first
UBRR reads and SREG save/restore around the atomic sections. Independent TX and
safety reviews, including follow-up rounds, report no remaining blocker or regression.
A five-seed shuffle of every host executable passes 59/60 runs; the only failure is
the unrelated `timer_8_bit_async` seed-4 order dependency outside this diff. **No
hardware-in-the-loop validation was run.**

| Finding(s) | Status | Evidence and remaining limits |
|---|---|---|
| **UART-C1** | **REFUTED AS WRITTEN** | The proposed main-context interleaving inside the UDRE ISR is unreachable without nested interrupts. It is not counted as an active CRITICAL. The distinct reachable TX race is tracked as UART-C2. Issue #40 must be reinterpreted accordingly. |
| **UART-C2** (new, MAJOR, probable) | **FIXED IN CODE; TARGET VALIDATION PENDING** | `a99b635`: interrupt-mode `uart_write` no longer calls `uart_tx_step` after re-arming UDRIE, so only the ISR consumes the TX ring. UDRIE is disabled before READY is published. This closes the stale-UDRE double-consumer/byte-clobber path; exact timing still needs target validation. |
| **UART-M1** | **FIXED IN CODE; TARGET VALIDATION PENDING** | `64832c7`: short restore-state atomic sections protect RX producer/consumer head, tail and count RMWs. Bytes are consumed individually to avoid long interrupt exclusion. Host tests do not prove race freedom. |
| **UART-M2** | **FIXED IN CODE** | `fe6bb55`: reconfigure and all configuration setters reject active TX with `UART_ERROR_BUSY` before any register or state write. Deinit is the documented cancellation path. |
| **UART-M3** | **FIXED IN CODE** | `fb8bea3`: `uart_read_ubrr` reads UBRRL before UBRRH so the high byte comes from TEMP. AVR disassembly confirms the load order; physical TEMP behavior remains a target check. |
| **UART-M4** | **FIXED IN CODE** | `fbe42da`: `uart_get_rx_overflow` exposes the latch with `UART_ERROR_BUFFER_FULL`/`OK`; flush and lifecycle resets clear it. |
| **UART-M5** (new, MAJOR) | **FIXED IN CODE** | `fe6bb55`: interrupt-mode changes are rejected during active TX, preventing a polling transfer from being orphaned by a no-op process path. |
| **UART-M6** (new, MAJOR) | **FIXED IN CODE** | `5ef9777`: sequential division prevents `divisor * baudrate` overflow/division-by-zero, and double-speed recomputation errors are returned before U2X or state changes. |
| **UART-M7** (new, MAJOR) | **FIXED IN CODE** | `25e378b`: callback, register-handle and full-configuration publication use short atomic sections; callback pointer is volatile. Deinit publication was aligned in `6b6b2a9`. |
| **UART-M8** (new, CRITICAL, probable) | **FIXED IN CODE; TARGET VALIDATION PENDING** | `6b6b2a9`: handles are wire-once after init and reconfigure requires the same handle, preventing cross-peripheral RX ISR livelock. Deinit is required before changing peripherals. |
| **UART-N1** | **OPT-IN CONTRACT; ACCURATE MODE FIXED IN CODE** | `6b6b2a9`, layout compatibility in `78e7e87`: `wait_for_txc=false` preserves legacy last-UDR completion and never arms TXCIE. `true` clears stale TXC after every UDR load and completes only after frame shift-out. The legacy configuration window is documented below. |
| **UART-N2** | **FIXED IN CODE** | `59574ea`: callbacks are deferred to main-context `uart_process`, never ISR or `uart_write`; chaining is allowed, recursive process calls are forbidden, and notifications coalesce. |
| **UART-N3** | **FIXED IN CODE + CONTRACT DOCUMENTED** | `3b5d5f0`: RX/TX status queries require init. Callback registration remains intentionally allowed before init because it only stores a pointer. |
| **UART-N4** | **FIXED IN CODE + CONTRACT DOCUMENTED** | `88ee86b`: 9-bit/MPCM is explicitly unsupported by the 8-bit payload API and rejected before any write. Frame enums and UBRR are validated before publication. |
| **UART-N5** | **VERIFIED CONFORMANT + HARDENED** | `5ef9777`: register map, UBRR bounds, U2X read-back, UCSRnA-before-UDR and UDRE-before-write are covered; M3/M6 close the read-order and computation error paths. |
| **UART-N6** (new, MINOR) | **FIXED IN CODE** | `6b6b2a9`: `uart_get_interrupt_mode` returns the configured mode instead of deriving it from RXCIE, which is absent in TX-only builds. |
| **UART-N7** (new, MINOR) | **FIXED IN CODE** | `6b6b2a9`: deinit rejects a wired but uninitialised instance with `UART_ERROR_NOT_INITIALISED`. |
| **UART-N8** (new, MINOR) | **CONTRACT DOCUMENTED** | `6b6b2a9`: UBRR truncation toward zero is documented; `uart_get_baudrate` exposes the effective rate and its error. No rounding behavior was changed. |
| **UART-N9** (new, MINOR) | **CONTRACT DOCUMENTED** | `6b6b2a9`: reconfigure documents that the RX ring and overflow latch are preserved; applications must call `uart_flush_rx` to discard old-frame data. |

### Interrupt wiring and migration

`wait_for_txc` is a trailing config field, so existing positional initializers keep
their layout and zero-initialize it to `false`. The default legacy mode never arms
TXCIE and needs no new vector. In both modes, TX complete callbacks are now deferred
to `uart_process()` in main-loop context.

For wire-accurate completion, set `wait_for_txc=true` and wire all three handlers for
each used instance, then call `uart_process()` regularly:

```c
ISR(USART0_RX_vect)   { uart_isr_rx_handler(0U); }
ISR(USART0_UDRE_vect) { uart_isr_udre_handler(0U); }
ISR(USART0_TX_vect)   { uart_isr_tx_handler(0U); }

while (true)
{
    uart_process(0U);
}
```

Use the corresponding USART1 vectors and instance id `1U` for the second peripheral.
Legacy mode keeps the early configuration window after the last UDR load; accurate
mode keeps `TX_BUSY` until TXC and closes that window.

### Residual limits and review notes

- No target-hardware validation was performed. Flat stubs do not prove real W1C/TXC,
  TEMP, UDRE timing or ISR/main race freedom. Accurate mode needs a target run with
  back-to-back writes and an RX stress drain before production reliance.
- Legacy mode intentionally preserves the early last-UDR completion contract and its
  configuration window; this is documented rather than hidden. Accurate mode is opt-in.
- Two instances deliberately wired to identical handles remain an application
  misconfiguration outside this pass; M8 prevents handle changes, not handle sharing.
- The full-suite shuffle retains the unrelated `timer_8_bit_async` seed-4 failure
  documented in `06-timer-8-bit-async.md` and the summary Readme.

> **Historical status — 2026-12-19 — UART-C1 is NOT CONFIRMED as written.** The proposed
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
> All other UART findings were open in the code at that follow-up. **UART-N2** should be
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

## Remaining validation areas — 2026-12-20

- On-target accurate-mode TXC/W1C behavior, back-to-back writes at maximum baud,
  logic-analyzer verification on TXD, and continuous RX stress during application drains.
- Natural UDRE/TXC/RXC timing and TEMP behavior, which the flat host stub cannot model.
- Deliberate duplicate-handle wiring between two instances (application misconfiguration,
  not a driver-reachable trigger in this repository).
