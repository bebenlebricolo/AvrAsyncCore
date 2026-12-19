# 11 — Timebase module (`Modules/Timebase/`)

Static review of `inc/timebase.h`, `inc/timebase_internal.h`, `src/timebase.c` and
`Tests/` (401 lines). Findings sorted by severity.

> **Follow-up 2026-12-19**: no functional Timebase change has been made since
> the original review; the findings remain open in the current code.
> - **TB-C1** remains **CRITICAL** for the reachable NULL dereference and
>   invalid-index access; it overlaps TB-M5 and should be cross-referenced.
> - **TB-M4** needs a contract decision before final severity assignment. If
>   `timebase_init` is intended to provide a running timebase, this is MAJOR.
>   If the application explicitly owns `timer_*_start`, it is a MINOR
>   documentation gap. The current header does not resolve that intention.
> - **TB-M6** correction: `custom_target_freq == 0` is in the numerator in the
>   CUSTOM branch; it produces a zero period that is rejected, not a division
>   by zero. Division by zero still requires `*frequency == 0`.
> - **TB-N2** is a **MAJOR candidate**, not automatically MINOR: deinit leaves
>   the timer/interrupt active and the callback does not check `initialised`.
>   Confirm the intended deinit contract before fixing the final severity.
>
> Original references below are snapshot references.

## CRITICAL

### TB-C1 — `timebase_compute_period_from_frequency` NULL-derefs `frequency` and never validates `id` (new, second pass)
- **Refs**: `src/timebase.c:370-399` — no NULL check on `frequency`/`period`
  (dereferenced at `:387-399`) and no `is_index_valid(id)` although the doc promises
  `TIMEBASE_ERROR_INVALID_INDEX`. NULL `frequency` → NULL deref from an app call
  (CRITICAL per legend); bad `id` → OOB read of `timebase_static_config[id]` (see TB-M5).
- **Suggested fix**: add both checks first (pattern already used at `timebase.c:444`).

## MAJOR

### TB-M1 — `tick` shared between ISR and main, neither `volatile` nor atomic
- **Refs**: written in `timebase_interrupt_callback` (`timebase.c:362-380`), read by
  `timebase_get_tick` (`:497`); declared in `timebase_internal.h:44-54`
- 16-bit read on an 8-bit AVR can be torn if the compare-A ISR fires between the two
  byte reads; without `volatile` the compiler may cache it. Most serious safety point
  of this module.
- **Implementation hint (2026-12-19)**: see `00-cross-cutting.md` →
  *Implementation and policy hints*. Use `volatile` where required for visibility
  and a short `ATOMIC_BLOCK(ATOMIC_RESTORESTATE)` for a coherent tick/accumulator
  snapshot or update; keep the interrupt callback itself short.

### TB-M2 — Off-by-one in the modulo-65536 wrap distance
- **Refs**: `src/timebase.c:471`: `offset_tick = *new_tick + USHRT_MAX;` — should be
  `USHRT_MAX + 1` (65536). Example: ref=65535, new=0 → duration 0 instead of 1. The test
  (`timebase_tests.cpp:290-295`) encodes the buggy value as expected.

### TB-M3 — `timebase_init` marks the module initialised even on setup failure
- **Refs**: `src/timebase.c:338` — `initialised = true` is set after the setup switch
  unconditionally; if `setup_*_timer` fails, `timebase_get_tick` returns OK with
  tick=0.

### TB-M4 — `timebase_init` never starts the timer (severity pending start-contract decision)
- `setup_*_timer` do stop + reconfigure but no `timer_*_start` → the timer stays in
  NO_CLOCK, no interrupt ever fires, the tick never advances unless the application
  starts the timer itself. Not documented in the header.

### TB-M5 — `compute_period_from_frequency` / `compute_frequency_from_period` don't validate `id`
- **Refs**: `src/timebase.c:~380`, `:~520` — `timebase_static_config[id]` accessed without
  `is_index_valid` → OOB on invalid id (all other public functions validate). NULL
  checks are also inconsistent between the two functions.

### TB-M6 — Division by zero and silent truncation in period computation
- **Refs**: `:390-405` (`calculated_period = multiplicator * 1000U / *frequency`,
  which divides by zero if `frequency == 0`), `:414` (`*period = (uint16_t)
  calculated_period` without a `> 65535` check; only `<= 1` is rejected at `:409`).
- **Follow-up correction (2026-12-19)**: in the CUSTOM branch,
  `custom_target_freq` is in the numerator. `custom_target_freq == 0` therefore
  produces a zero calculated period that is rejected; it is not an independent
  division-by-zero path. The `*frequency == 0` division-by-zero finding remains.

### TB-M7 — Setup helpers use an uninitialized `prescaler` and ignore error returns
- **Refs**: `setup_8_bit_timer` `:87-95`, async `:136`, 16-bit `:183` — `ret` of
  `compute_matching_parameters` ignored, `timer_8_bit_prescaler_selection_t prescaler;`
  uninitialized on failure path, `timer_8_bit_stop` return ignored (`:94`, overwritten
  at `:97`) → garbage written into the timer config.

## MINOR

- **TB-N1** `timebase_get_duration` assumes a single wrap between two reads — wrong if
  the main loop is blocked for more than 65536 ticks; not documented as a limitation.
- **TB-N2** (new, second pass; **MAJOR candidate** pending deinit-contract confirmation)
  `timebase_deinit` (`timebase.c:418-431`) only resets
  internal state: it never stops the underlying timer nor disables its compare
  interrupt, so the hardware keeps running and `timebase_interrupt_callback` keeps
  incrementing a "deinitialised" module's tick.

## Untested areas
- Init-failure-then-get_tick (M3); the 65535→0 wrap with the correct value (M2 — the
  test asserts the buggy one); period > 65535; `frequency == 0`; invalid index on the
  compute functions; timer actually started after init (M4).
