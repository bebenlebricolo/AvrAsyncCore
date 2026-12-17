# 11 — Timebase module (`Modules/Timebase/`)

Static review of `inc/timebase.h`, `inc/timebase_internal.h`, `src/timebase.c` and
`Tests/` (401 lines). Findings sorted by severity.

## MAJOR

### TB-M1 — `tick` shared between ISR and main, neither `volatile` nor atomic
- **Refs**: written in `timebase_interrupt_callback` (`timebase.c:362-380`), read by
  `timebase_get_tick` (`:497`); declared in `timebase_internal.h:44-54`
- 16-bit read on an 8-bit AVR can be torn if the compare-A ISR fires between the two
  byte reads; without `volatile` the compiler may cache it. Most serious safety point
  of this module.

### TB-M2 — Off-by-one in the modulo-65536 wrap distance
- **Refs**: `src/timebase.c:471`: `offset_tick = *new_tick + USHRT_MAX;` — should be
  `USHRT_MAX + 1` (65536). Example: ref=65535, new=0 → duration 0 instead of 1. The test
  (`timebase_tests.cpp:290-295`) encodes the buggy value as expected.

### TB-M3 — `timebase_init` marks the module initialised even on setup failure
- **Refs**: `src/timebase.c:338` — `initialised = true` is set after the setup switch
  unconditionally; if `setup_*_timer` fails, `timebase_get_tick` returns OK with
  tick=0.

### TB-M4 — `timebase_init` never starts the timer
- `setup_*_timer` do stop + reconfigure but no `timer_*_start` → the timer stays in
  NO_CLOCK, no interrupt ever fires, the tick never advances unless the application
  starts the timer itself. Not documented in the header.

### TB-M5 — `compute_period_from_frequency` / `compute_frequency_from_period` don't validate `id`
- **Refs**: `src/timebase.c:~380`, `:~520` — `timebase_static_config[id]` accessed without
  `is_index_valid` → OOB on invalid id (all other public functions validate). NULL
  checks are also inconsistent between the two functions.

### TB-M6 — Division by zero and silent truncation in period computation
- **Refs**: `:390-405` (`calculated_period = multiplicator * 1000U / *frequency`,
  crashes if `frequency == 0`; same via CUSTOM with `custom_target_freq == 0`),
  `:414` (`*period = (uint16_t) calculated_period` without a `> 65535` check; only
  `<= 1` is rejected at `:409`).

### TB-M7 — Setup helpers use an uninitialized `prescaler` and ignore error returns
- **Refs**: `setup_8_bit_timer` `:87-95`, async `:136`, 16-bit `:183` — `ret` of
  `compute_matching_parameters` ignored, `timer_8_bit_prescaler_selection_t prescaler;`
  uninitialized on failure path, `timer_8_bit_stop` return ignored (`:94`, overwritten
  at `:97`) → garbage written into the timer config.

## MINOR

- **TB-N1** `timebase_get_duration` assumes a single wrap between two reads — wrong if
  the main loop is blocked for more than 65536 ticks; not documented as a limitation.

## Untested areas
- Init-failure-then-get_tick (M3); the 65535→0 wrap with the correct value (M2 — the
  test asserts the buggy one); period > 65535; `frequency == 0`; invalid index on the
  compute functions; timer actually started after init (M4).
