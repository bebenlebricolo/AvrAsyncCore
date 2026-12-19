# 04 — Lcd_screen driver, HD44780 (`Drivers/Lcd_screen/`)

Static review of `inc/HD44780_lcd.h`, `inc/HD44780_lcd_private.h`,
`src/HD44780_lcd.c` (1216 lines, I2C backpack PCF8574, 4-bit mode) and `Tests/`.
Findings sorted by severity.

> **Follow-up 2026-12-19**: no functional LCD change has been made since the
> original review; the findings remain open in the current code. Impact and
> severity corrections:
> - **LCD-C1** remains **CRITICAL**: the public print path can dereference a
>   NULL caller buffer. The public doc should also list that error explicitly.
> - **LCD-M1/M6**: M6 currently masks M1 by forcing the shift direction to
>   RIGHT. Fix M6 first, then re-test both directions; otherwise M1 remains
>   hidden by the parameter-reset bug.
> - **LCD-M3**: the impact is worse than “length == 0 returns OK”: the first
>   process pass can read `buffer[0]` before the index/length check.
> - **LCD-M4**: reinterpret “busy forever” as **busy while I2C is not READY**.
>   The command is retried on later `process()` calls and can complete when I2C
>   recovers. A permanent lock requires I2C to remain unavailable; that
>   deployed-system condition is a hypothesis, not a confirmed universal impact.
> - **LCD-N2**: the claimed premature `MAX_ERROR_COUNT_HIT` is **not confirmed
>   on the direct reset → process path**. `driver_reset` sets `last_error = OK`
>   and the next process call clears `error_count`. Keep only the narrower
>   residual case where a non-OK error is latched between reset and process.
> - **LCD-N3**: UP/DOWN behavior is covered by a test that codifies OK/no output;
>   this is a documented-contract violation, not an untested path.
>
> Original references below are snapshot references.

## CRITICAL

### LCD-C1 — `hd44780_lcd_print` never NULL-checks `buffer` (new, second pass; verified)
- **Refs**: `src/HD44780_lcd.c:480-501` (no NULL check; `HD44780_LCD_ERROR_NULL_POINTER`
  exists in the enum but is never returned by this function), dereferenced at `:1200`
  on the first `process()` call.
- **Impact**: NULL deref → crash/corruption on target, reachable directly from
  application code. Recalibrated to CRITICAL per the current legend. (The missing
  `length` validation of the same call stays in `LCD-M3`.)
- **Suggested fix**: return `HD44780_LCD_ERROR_NULL_POINTER` when `buffer == NULL`.

## MAJOR

### LCD-M1 — `hd44780_lcd_shift_display(LEFT)` sends the wrong command
- **Refs**: `src/HD44780_lcd.c:1174-1176`
- Uses `HD44780_LCD_CURSOR_OR_SHIFT_CURSOR_ONLY` (0x00) instead of
  `HD44780_LCD_CURSOR_OR_SHIFT_SHIFT_ONLY` (0x08): sends 0x10 (cursor move left) instead of
  0x18 (display shift left). The RIGHT case (`:1168-1171`) is correct. Datasheet command
  0x10 with S/C=1 is violated on this path.

### LCD-M2 — `hd44780_lcd_deinit` declared but never implemented
- **Refs**: `inc/HD44780_lcd.h:241`; no definition in the `.c`; `internal_command_deinit`
  and state `HD44780_LCD_STATE_DEINITIALISING` are dead shells.
- Calling it → link error. Breaks the project init/deinit lifecycle pattern.

### LCD-M3 — `hd44780_lcd_print` ignores its documented contract
- **Refs**: `src/HD44780_lcd.c:480-505` vs doc `inc/HD44780_lcd.h:404-412`
- No NULL check on `buffer` (dereferenced later at `src/HD44780_lcd.c:1200`) and no
  `HD44780_LCD_ERROR_SIZE_ERROR` for `length == 0` or over capacity — `length == 0`
  silently returns OK.

### LCD-M4 — Backlight command can leave the driver busy while I2C is not ready (impact reinterpreted 2026-12-19)
- **Refs**: `src/HD44780_lcd.c:1047-1084` (state set to PROCESSING at `:371`)
- If `i2c_get_state` is not `I2C_STATE_READY`, nothing happens, no error is recorded
  (`last_error` stays OK so the `error_count` mechanism at `:508-518` never fires), and
  the state stays PROCESSING → all later commands get `DEVICE_BUSY`. The existing
  backlight test (`Tests:617-655`) always leaves I2C READY.

### LCD-M5 — `process` forces READY after `MAX_ERROR_COUNT_HIT` even mid-init
- **Refs**: `src/HD44780_lcd.c:511-517`
- After a failed init, the driver accepts commands on a non-initialized display.

### LCD-M6 — `hd44780_lcd_shift_display` parameters wiped before use (new, second pass; verified)
- **Refs**: `src/HD44780_lcd.c:470-474` — `command_sequencer.parameters.shift = shift;`
  is assigned **before** `reset_command_sequencer(true)` (`:473`), which memsets
  `parameters` to 0 (`:92-101`). The requested shift is always wiped to
  `HD44780_LCD_DISPLAY_SHIFT_RIGHT` (0). Compare `hd44780_lcd_print` (`:431-454`),
  which assigns after the reset.
- **Impact**: `shift_display(LEFT)` always shifts right. No test covers
  `shift_display` at all.
- **Suggested fix**: move the assignment after `reset_command_sequencer(true)`.

### LCD-M7 — init ignores the configured `display_enabled` (new, second pass)
- **Refs**: `src/HD44780_lcd.c:995-997` — init case 5 hardcodes
  `internal_configuration.display.enabled = false;` and no later init step applies
  `config->display_controls.display_enabled`. With the default config
  (`display_enabled = true`) the panel stays dark until the app explicitly calls
  `hd44780_lcd_set_display_on_off(true)`.
- **Suggested fix**: apply the configured display state as the final init step.

## MINOR

- **LCD-N1** Public API typo: `hd44780_lcd_confgure_display` (`inc/HD44780_lcd.h:359`,
  `src:327`).
- **LCD-N2** `error_count` is not reset directly by `hd44780_lcd_driver_reset`
  (`src:216-226`), but the original “premature `MAX_ERROR_COUNT_HIT` after a
  reset” impact is **not confirmed on the direct reset → process path**: reset
  sets `last_error = OK` and the next process call clears `error_count`. Only a
  narrower residual sequence with a non-OK error latched in between remains to
  be investigated (follow-up 2026-12-19).
- **LCD-N3** `hd44780_lcd_move_relative` with UP/DOWN or an invalid value returns OK,
  sets READY and sends nothing, although the doc promises
  `HD44780_LCD_ERROR_UNSUPPORTED_VALUE` (`src:1145-1160`, doc `inc/HD44780_lcd.h:384-389`).
- **LCD-N4** The caller's `buffer` pointer is stored and read across several `process()`
  calls (`src:493`, read at `:1200`): a stack buffer reused before printing ends yields
  corrupted output — not documented as forbidden.
- **LCD-N5** (new, second pass) Sticky-error accounting counts `process()` calls, not
  failed transactions (`src:506-534`): one failed write is counted on every call — 10
  calls abort the command even if the bus recovered in between; after
  `MAX_ERROR_COUNT_HIT` every further `process()` re-enters the abort branch.
- **LCD-N6** (new, second pass) `hd44780_lcd_set_entry_mode` stores any value without
  validation (`src:393-410`); the `UNSUPPORTED_VALUE` path of
  `hd44780_lcd_confgure_display` returns without setting `last_error` (`src:337-341`).
- **LCD-N7** (new, second pass) `hd44780_lcd_process()` returns `DEVICE_WRONG_STATE`
  when NOT_INITIALISED without updating `last_error` (`src:526-529`), so
  `hd44780_lcd_get_last_error()` can report a stale OK.

## Hardware alignment notes (OK)
- 4-bit init sequence follows the Hitachi procedure (3 × 0x30 with 40/5/1 ms spacing,
  then 0x2 nibble), PCF8574 mapping and high-nibble-first order are correct; delays
  are fixed instead of Busy-Flag polling (RW never read) — consistent, but the 2 ms E
  pulse (`HD44780_lcd_private.h:71`) only covers the 1.52 ms Clear/Home execution by
  coincidence of the constant.

## Untested areas
- `print` with `length == 0` / `> 80` / `buffer == NULL`; `shift_display` (both directions —
  M1 is undetected); `move_cursor_to_coord` out-of-range checks (`src:410-428`);
  `confgure_display` rejecting 5x10 + 2 lines (`src:334-341`); `driver_reset` after an
  error; `process` in NOT_INITIALISED state; backlight with I2C busy (M4).
