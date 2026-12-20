# 04 — Lcd_screen driver, HD44780 (`Drivers/Lcd_screen/`)

Static review of `inc/HD44780_lcd.h`, `inc/HD44780_lcd_private.h`,
`src/HD44780_lcd.c` (1216 lines, I2C backpack PCF8574, 4-bit mode) and `Tests/`.
Findings sorted by severity.

## Merge status — 2026-12-20

The LCD fix pass is merged on `main` via PR #50 (`e8cf753`). All scoped LCD
findings are therefore **FIXED ON MAIN**. The branch section below is retained
as the validation snapshot; target validation and residual stub limits are
unchanged.

## LCD fix pass status — 2026-12-20

Branch `lcd_driver_fixes_after_analysis` at `c23e2ad`, based on `main` at
`a89a3df` (PR #49 merged), is retained as the validation snapshot; the merge
status above is the current authority. It resolves every previously open finding below and the follow-up findings
added during validation. **LCD-M8**, **LCD-M9** and **LCD-N8–N14** are new and
excluded from the original severity counts. The original findings, references
and severity counts remain unchanged as a historical snapshot.

**Validation performed:** 52 LCD tests pass within 308 tests across 12 host
executables; 20 shuffled LCD seeds pass; the AVR `MinSizeRel` build passes.
Independent safety and contract reviews, including follow-up rounds, report no
remaining blocker or new regression. A five-seed shuffle of every host
executable passes 59/60 runs; the only failure is the unrelated
`timer_8_bit_async` seed-4 order dependency outside the LCD diff. **No
hardware-in-the-loop validation was run.** FIXED IN CODE therefore does not
prove target timing, electrical behavior or real I2C recovery.

| Finding(s) | Status | Evidence and remaining limits |
|---|---|---|
| **LCD-C1, LCD-M3** | **FIXED ON MAIN** | Previous PR #47 commits `28ced74` and `11f3ee6` reject NULL/zero/excessive print requests before sequencer access and keep caller-argument errors out of device-failure accounting. |
| **LCD-M1** | **FIXED IN CODE** | `e0869af`: LEFT now uses S/C=1 and emits display-shift command `0x18`; RIGHT emits `0x1C`. Byte-exact tests cover both directions. |
| **LCD-M2** | **FIXED IN CODE** | `709f5e4`: asynchronous deinit sequences display/cursor/blink off, backlight off, then full driver reset to NOT_INITIALISED. Invalid-state, byte-stream and re-init tests added. |
| **LCD-M4** | **FIXED IN CODE** | `4efe0c1`: backlight waits report I2C_BUSY, remain pending without counting a device failure, and complete only after a successful write. Busy/recovery test added. |
| **LCD-M5** | **FIXED IN CODE** | `4f12b73`, with deinit coverage in `c23e2ad`: abort maps INITIALISING/DEINITIALISING to NOT_INITIALISED and PROCESSING to READY instead of unconditionally forcing READY. |
| **LCD-M6** | **FIXED IN CODE** | `38221f9`: shift parameters are stored after the sequencer reset and invalid directions are rejected before arming. This commit precedes M1 so the LEFT command bug is no longer masked. |
| **LCD-M7** | **FIXED IN CODE** | `ec0cd00`: init keeps the datasheet-required display-off step, then restores the requested `display_enabled` state in a final display-control step. Enabled and disabled configurations are tested. |
| **LCD-M8** (new, MAJOR) | **FIXED IN CODE** | `9c52964`: a rejected bootup E-high/E-low write restarts the same boot step instead of advancing `sequence.count` without a successful write. Both failure paths and persistent-error abort are tested. |
| **LCD-M9** (new, MAJOR) | **FIXED IN CODE** | `9de2f3d`: a rejected regular E-high write returns before `pulse_sent` is set, preventing E-low or byte completion from being reported for a nibble never latched. High/low retry tests added. |
| **LCD-N1** | **FIXED IN CODE** | `805c803`: correctly spelled `hd44780_lcd_configure_display` added; the legacy misspelled symbol remains as a deprecated wrapper for source and link compatibility. |
| **LCD-N2** | **FIXED IN CODE** | `a7a7b90` clears the error counter and initializes `last_error` to OK; `31c80c6` also makes driver reset clear nested handler/count/parameter state. Deterministic and shuffled-order regressions added. |
| **LCD-N3** | **FIXED IN CODE** | `e611e1a`: UP, DOWN and unknown relative moves return UNSUPPORTED_VALUE before changing state or arming a command. |
| **LCD-N4** | **CONTRACT DOCUMENTED** | `49bd96e`: print documents that the caller buffer is not copied and must remain alive and unchanged until the command completes or is aborted. No RAM buffer was added. |
| **LCD-N5** | **FIXED IN CODE** | `a7a7b90`: only fresh device-operation failures increment the counter, success resets it, busy waits do not increment it, and MAX_ERROR_COUNT_HIT aborts once instead of remaining sticky. |
| **LCD-N6** | **FIXED IN CODE** | `28310a3`: entry-mode and display-format setters reject unknown enums and latch UNSUPPORTED_VALUE; valid byte streams are preserved. |
| **LCD-N7** | **FIXED IN CODE** | `a7a7b90`: process in NOT_INITIALISED returns and latches DEVICE_WRONG_STATE without feeding the device-failure counter. |
| **LCD-N8** (new, MINOR) | **FIXED IN CODE** | `16d863e`: bootup and regular command busy waits now report I2C_BUSY like backlight, without incrementing the failure counter. Init and home busy/recovery tests added. Permanent lock still requires a permanently unavailable bus, which remains a target hypothesis. |
| **LCD-N9** (new, MINOR) | **FIXED IN CODE** | `af4df97`: `hd44780_lcd_set_display_on_off` now uses the same full sequencer reset as every other command-arming API. No current public-state behavior changes. |
| **LCD-N10** (new, MINOR, test only) | **FIXED IN CODE** | `4bace09`: CircularBuffer uses `index < size` and resets its index on assignment/clear, removing the latent one-past-end read. |
| **LCD-N11, LCD-N14** (new, MINOR, test only) | **FIXED IN CODE** | `d87b2be`: tick copies use `length * sizeof(uint16_t)` and FIFO reads check empty length/index before accessing the backing array. Tick-sequence and 45-empty-read tests added. |
| **LCD-N12** (new, MINOR) | **FIXED IN CODE** | `71f20ac`: init shares the setter validators and rejects invalid entry mode/font/line values before configuration or state mutation; the public init error contract is aligned. |
| **LCD-N13** (new, MINOR, test only) | **FIXED IN CODE** | `cf67f91`: rejected or busy I2C writes are no longer published as sent, and stub clear resets `is_new`. Direct rejected/busy/success tests added. |

### Residual limits and review notes

- No target-hardware validation was performed. Flat host stubs do not prove
  HD44780 execution timing, PCF8574 electrical behavior, natural asynchronous
  I2C interleaving or real NACK/busy recovery.
- `i2c_get_state` and timebase failure injection remain unavailable in the
  current stubs. Fixture `process_command()` helpers also retain their
  pre-existing unbounded wait for READY; new regression tests use bounded loops.
- `last_error` reports the latest event: a subsequent I2C_BUSY wait can replace
  an earlier latched device error while the consecutive-failure counter is
  preserved. This does not re-trigger a sticky abort.
- The pre-existing Clear/Home execution-time reliance on the 2 ms enable-pulse
  constant still requires target measurement, as noted below.

## Transverse fix pass status — 2026-12-19

On branch `flat_oob_memory_sanity_fixes` (base main `2008257`), **LCD-C1** and
**LCD-M3** are **FIXED IN CODE**; every other LCD finding below remains **OPEN**.
The original findings, references and severity counts are retained unchanged as a
historical snapshot. The 2026-12-20 section above is the current authority; this
section records only the transverse scope and supersedes the earlier 2026-12-19
follow-up note below only for the IDs listed here.

**Validation performed:** 21 LCD tests pass, within the transverse branch total
of 233 tests across 12 host executables plus a successful AVR `MinSizeRel`
build; two independent reviews report no remaining blocker. No
hardware-in-the-loop test was run. **FIXED IN CODE** therefore means the change
and host/AVR build evidence exist, not that target hardware behavior is proven.
Only the scoped IDs are marked fixed; the LCD module as a whole is not proven.

| Finding(s) | Status | Evidence and remaining limits |
|---|---|---|
| **LCD-C1** | **FIXED IN CODE** | `28ced74`: `hd44780_lcd_print` rejects a NULL `buffer` with `HD44780_LCD_ERROR_NULL_POINTER` before the sequencer store, so the first `process()` can no longer dereference NULL. Header return contract updated; regression tests cover the rejected requests. Target hardware not validated. |
| **LCD-M3** | **FIXED IN CODE** | `28ced74`: the same guard returns `HD44780_LCD_ERROR_SIZE_ERROR` for `length == 0` or `length > HD44780_LCD_MAX_CHARACTERS` before any sequencer access, enforcing the documented contract. Follow-up `11f3ee6` excludes these print argument errors (`NULL_POINTER`/`SIZE_ERROR`) from the `process()` device `error_count`, so repeated caller mistakes cannot latch `MAX_ERROR_COUNT_HIT` on a healthy display; `last_error` reporting and genuine I2C error counting are preserved. |
| **LCD-M1, M2, M4–M7, N1–N7** | **OPEN** | Not in the agreed transverse scope. Ordering constraint unchanged: **M6 still precedes M1** — fix the parameter-wipe bug first, then re-test both shift directions, otherwise M1 remains hidden. |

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
> **Status 2026-12-19: FIXED IN CODE** in `28ced74` (error-count follow-up `11f3ee6`); see the status section above. The text below is the original snapshot.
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
> **Status 2026-12-19: FIXED IN CODE** in `28ced74` (error-count follow-up `11f3ee6`); see the status section above. The text below is the original snapshot.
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

## Remaining validation areas — 2026-12-20

- Real target init/deinit/shift/print timing, NACK recovery and shared-bus
  behavior, including the physical display state after an aborted deinit.
- `move_cursor_to_coord` out-of-range boundary tests (the original snapshot
  reference was `src:410-428`).
- Natural asynchronous I2C interleaving and explicit `i2c_get_state`/timebase
  failure injection in the host stubs.
