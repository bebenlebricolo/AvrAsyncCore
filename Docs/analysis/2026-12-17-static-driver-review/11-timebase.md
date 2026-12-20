# 11 — Timebase module (`Modules/Timebase/`)

Static review of `inc/timebase.h`, `inc/timebase_internal.h`, `src/timebase.c` and
`Tests/` (401 lines). Findings sorted by severity.

## Merge status — 2026-12-20

The Timebase fix pass is merged on `main` via PR #48 (`22b910b`). **TB-C2**,
**TB-M1–M4**, **TB-M6–M8** and **TB-N1–N4** are therefore **FIXED ON MAIN**;
TB-C1/TB-M5 were already fixed by PR #47. The 2026-12-19 section below is
retained as the validation snapshot. Target validation and the documented
residual limits are unchanged.

## Timebase fix pass status — 2026-12-19

Branch `timebase_module_fixes_after_analysis` at `8aae367`, based on `main` at
`c284e93` (PR #47 merged), is retained as the validation snapshot; the
2026-12-20 merge status above is the current authority. It supersedes the
earlier status sections below for the IDs listed here. The
original findings, references and severity counts remain unchanged as a
historical snapshot. **TB-C2**, **TB-M8**, **TB-N3** and **TB-N4** were added
during this pass and are excluded from the original counts.

**Validation performed:** 26 Timebase tests pass within 250 tests across 12
host executables; five shuffled GoogleTest seeds pass; the AVR `MinSizeRel`
build passes. Two independent reviews, each with a follow-up round, report no
remaining blocker or new regression. AVR disassembly of `timebase_get_tick`
confirms SREG save, `cli`, both byte reads and SREG restore, with the caller
output write outside the atomic section. No hardware-in-the-loop test was run.
**FIXED IN CODE** therefore does not prove target hardware behavior or the
absence of ISR/main races.

| Finding(s) | Status | Evidence and remaining limits |
|---|---|---|
| **TB-C1, TB-M5** | **FIXED ON MAIN** | Previous PR #47 commits `7123b1c` and `52936e0` remain in the branch base. |
| **TB-C2** (new, CRITICAL) | **FIXED IN CODE** | `462ed5d`: `timebase_compute_timer_parameters` validates `id` before any `timebase_static_config[id]` access and before NULL checks. Doxygen corrected; invalid-id, NULL and precedence tests added. This closes the adjacent gap left open by PR #47. |
| **TB-M1** | **FIXED IN CODE; TARGET VALIDATION PENDING** | `c0ee17b`: ISR-shared tick/accumulator fields are volatile; short SREG-saving sections protect the main-context tick read, accumulator clear/publication and reset. The ISR needs no nested block because AVR vector entry disables interrupts. Functional wrap/publication tests added; host tests do not prove race freedom. |
| **TB-M2** | **FIXED IN CODE** | `14e3466`: wrap distance uses 65536 with an explicit 32-bit addition. Literal boundary tests cover 65535→0 and the maximum representable duration. |
| **TB-M3** | **FIXED IN CODE** | `b3e24d8`: setup failures leave the module uninitialised. `98cdaf0` additionally preserves a previously valid instance when reinit fails during timescale/type validation, before any state mutation. |
| **TB-M4** | **CONTRACT DOCUMENTED (MINOR)** | `72bbe9d`: `ExampleApp` explicitly calls `timer_*_start()`, so init intentionally configures without starting the timer. The public header now documents application-owned start and the complete error contract. |
| **TB-M6** | **FIXED IN CODE** | `4a75ab5`: zero frequency and periods above 65535 are rejected with appended `TIMEBASE_ERROR_FREQUENCY_TOO_LOW`; existing enum values are unchanged. A configuration-time 64-bit intermediate prevents overflow before range checks. Boundary and intermediate-overflow tests added; PWM stub aligned. |
| **TB-M7** | **FIXED IN CODE** | `36a6057`: all setup helpers initialise prescalers, check compute/stop errors and publish the accumulator only after successful reconfigure. Stub error injection covers all three architectures. |
| **TB-M8** (new, MAJOR) | **FIXED IN CODE** | `a0f09cb`: the public dry-run `timebase_compute_timer_parameters` now propagates timer computation errors instead of using an uninitialised prescaler. Outputs remain unchanged on failure; Doxygen and tests cover all architectures. |
| **TB-N1** | **CONTRACT DOCUMENTED** | `5b764f1`: both duration APIs document that intervals must be shorter than 65536 ticks because two 16-bit snapshots cannot distinguish multiple wraps. |
| **TB-N2** | **FIXED IN CODE** | `a564414`: per maintainer decision, deinit disables only compare A, stops the underlying timer without `timer_*_deinit()`, and ignores callbacks while uninitialised. Other interrupt bits are preserved. Timer failures leave the Timebase state initialised for retry; this partial-failure behavior is documented. |
| **TB-N3** (new, MINOR) | **FIXED IN CODE** | `52fa9e1`: reverse conversion uses a wide intermediate and rejects results rounded to zero or exceeding 32 bits. Outputs remain unchanged on errors; Doxygen, PWM stub and arithmetic boundary tests aligned. |
| **TB-N4** (new, MINOR) | **FIXED IN CODE** | `98cdaf0`: timescale and timer-type validation happen before state mutation, so a failed reinit validation preserves the previous valid instance and its deinit path. Setup failures retain TB-M3 behavior. |

### Residual limits and review notes

- No target-hardware validation was performed. Host stubs still cannot prove
  ISR/main race freedom, real W1C behavior, TEMP access order or peripheral
  timing. Both conversion directions use configuration-time 64-bit arithmetic
  and its AVR helper routines; flash/cycle budget remains a target consideration.
- Setup failure after a previously successful init can leave the old timer
  running while the module is uninitialised. The public init contract now
  explicitly requires the application to stop or reconfigure that timer
  directly before retrying.
- Remaining non-blocking test-stub gaps: error injection for
  `get/set_interrupt_config`, `get_default_config` and `reconfigure`; async
  `check_reg_busy`/handle realism; full PWM forward-stub range modeling; and
  init/deinit/get_tick coverage on instances 1/2.
- Pre-existing and out of scope: cross-enum prescaler type-punning in
  `timebase_compute_timer_parameters` (currently size-safe with the used
  `-fshort-enums` values), and the obsolete two-argument `timebase_init` call
  in `Drivers/Lcd_screen/Examples/App/src/module_setup.c`.
- Non-blocking review cosmetics retained: `custom_target_freq == 0` maps to
  `FREQUENCY_TOO_HIGH` in the forward conversion and `FREQUENCY_TOO_LOW` in the
  reverse conversion, and the init type pre-check duplicates the switch cases.

## Transverse fix pass status — 2026-12-19 (historical)

On branch `flat_oob_memory_sanity_fixes` (base main `2008257`), **TB-C1** and
**TB-M5** are **FIXED IN CODE** for the two named conversion APIs
(`timebase_compute_period_from_frequency` and
`timebase_compute_frequency_from_period`) only; every other Timebase finding
below remains **OPEN**. The original findings, references and severity counts are
retained unchanged as a historical snapshot; this section was the status authority
at the time and is superseded by the Timebase fix pass section above for later IDs.

**Validation performed:** 10 Timebase tests pass, within the transverse branch
total of 233 tests across 12 host executables plus a successful AVR `MinSizeRel`
build; two independent reviews report no remaining blocker. No
hardware-in-the-loop test was run. **FIXED IN CODE** therefore means the change
and host/AVR build evidence exist, not that target hardware behavior is proven.
Only the scoped IDs/APIs are marked fixed; the Timebase module as a whole is not
proven.

| Finding(s) | Status | Evidence and remaining limits |
|---|---|---|
| **TB-C1** | **FIXED IN CODE** (named APIs only) | `7123b1c`: `timebase_compute_period_from_frequency` now validates `id` with `is_index_valid` (`TIMEBASE_ERROR_INVALID_INDEX`) and rejects NULL `frequency`/`period` (`TIMEBASE_ERROR_NULL_POINTER`) before any dereference or `timebase_static_config[id]` access; Doxygen return contract completed. Follow-up `52936e0` documents the `funit` parameter and adds precedence tests (index validation takes precedence over the NULL checks). Target hardware not validated. |
| **TB-M5** | **FIXED IN CODE** (named APIs only) | `7123b1c`: both `timebase_compute_period_from_frequency` and `timebase_compute_frequency_from_period` now validate `id` before accessing `timebase_static_config[id]` and check their pointers consistently; invalid-id and NULL regression tests added, with the precedence cases from `52936e0`. |
| **Adjacent scope note** | **CLOSED LATER AS TB-C2** | `timebase_compute_timer_parameters` id validation was not in the agreed scope of this pass and was open at that time. It is fixed in `462ed5d`; see the current Timebase fix pass section above. |
| **TB-M1–M4, M6, M7, N1, N2** | **OPEN** | Not fixed in this pass. **TB-M6** (division by zero / silent truncation) and all other findings remain open; the **TB-M4** start-contract and **TB-N2** deinit-contract decisions are still pending before final severity assignment. |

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
> **Status 2026-12-19: FIXED IN CODE** for the two named conversion APIs in `7123b1c` (doc/precedence follow-up `52936e0`); see the status section above. The text below is the original snapshot.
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
> **Status 2026-12-19: FIXED IN CODE** for the two named conversion APIs in `7123b1c` (doc/precedence follow-up `52936e0`); see the status section above. The text below is the original snapshot.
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
