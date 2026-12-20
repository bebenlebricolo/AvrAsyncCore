# 10 — Pwm module (`Modules/Pwm/`)

Static review of `inc/pwm.h`, `src/pwm.c` (3252 lines: hard PWM on 8/16-bit timers,
complementary outputs with dead time, software PWM) and `Tests/` (2409 lines).
Findings sorted by severity.

## Merge status — 2026-12-20

The PWM fix pass is merged on `main` via PR #49 (`a89a3df`). **PWM-M1**,
**PWM-M3–M9** and **PWM-N1–N3** are therefore **FIXED ON MAIN**; PWM-M2 was
already fixed by PR #47. The 2026-12-19 section below is retained as the
validation snapshot. Target validation and the documented residual limits are
unchanged.

## PWM fix pass status — 2026-12-19

Branch `pwm_driver_fixes_after_analysis` at `702afe7`, based on `main` at
`22b910b` (PR #48 merged), is retained as the validation snapshot; the
2026-12-20 merge status above is the current authority. It supersedes the
earlier status sections below for the IDs listed here. The
original findings, references and severity counts remain unchanged as a
historical snapshot. **PWM-M6**, **PWM-M7**, **PWM-M8**, **PWM-M9** and
**PWM-N3** were added during this pass and are excluded from the original counts.

**Validation performed:** 63 PWM tests pass within 277 tests across 12 host
executables; five final shuffled GoogleTest seeds pass (20 additional seeds
also passed during the pass); the AVR `MinSizeRel` build passes. Independent
safety and contract reviews, including follow-up rounds, report no remaining
blocker or new regression. No hardware-in-the-loop test was run. **FIXED IN
CODE** therefore does not prove target hardware behavior, real register timing
or absence of undefined behavior on every AVR target.

| Finding(s) | Status | Evidence and remaining limits |
|---|---|---|
| **PWM-M1** | **FIXED IN CODE** | `7b2bb88`: all ten single-PWM timer calls now use `timer_config->timer_index`. Timer stubs have two isolated instances with `get_config_for(id)`; cross-instance tests cover every affected path and prove the other instance is untouched. |
| **PWM-M2** | **FIXED ON MAIN** | Previous PR #47 commits `c0a4897` and `e1f92e3` remain in the branch base. |
| **PWM-M3** | **FIXED IN CODE** | `c602612`: zero clock/frequency and duty cycle above 100 are rejected, prescaler computation errors are propagated, and OCR/ICR quotients are checked before narrowing casts. Invalid-input, overflow and register-sentinel tests added. |
| **PWM-M4** | **FIXED IN CODE** | `e92e5a1`: software start requires a non-zero period, and a zero period returned by the timebase is rejected instead of checking stale initialisation state. A `UNIT_TESTING`-only state reset makes the tests deterministic. |
| **PWM-M5** | **FIXED IN CODE** | `c602612`: subtraction and toggle halving are ordered before range checks, preventing underflow and zero-TOP configurations from returning OK. Existing valid formulas and minimums are preserved. |
| **PWM-M6** (new, MAJOR) | **FIXED IN CODE** | `86e769d`, tests strengthened in `75dd337`: all three probes reject a zero numeric prescaler before division. Tests use valid compare modes and genuinely unmapped `0xFF` prescalers, so they fail on the vulnerable code. |
| **PWM-M7** (new, MAJOR) | **FIXED IN CODE** | `75dd337`: phase-correct 16-bit probes reject a zero ICR TOP before changing output properties or dividing. Fast ICR remains valid because its denominator is TOP+1. |
| **PWM-M8** (new, MAJOR) | **FIXED IN CODE** | `4a217e7`: invalid PWM types return `PWM_ERROR_CONFIG` before dispatch or array access, including when software instances outnumber hardware instances. `index_valid` also rejects unknown types defensively. |
| **PWM-M9** (new, MAJOR) | **FIXED IN CODE** | `3efc7ec`: a shared 16-bit helper checks minimums, orders subtraction and toggle halving, then escalates the prescaler while the value exceeds 65535. Achievable frequencies are accepted with exact register values instead of being truncated or rejected prematurely. |
| **PWM-N1** | **FIXED IN CODE** | `6eb62c7`: bitwise-OR on error enums is removed. The first init error is captured while all instances are processed, and the existing `PWM_ERROR_CONFIG` mapping is preserved. |
| **PWM-N2** | **FIXED IN CODE** | `05d1bc3`: `pwm_process` keeps the first error while processing every started instance. A two-instance error-then-success test proves both first-error reporting and continued processing. |
| **PWM-N3** (new, MINOR) | **FIXED IN CODE** | `954c328`, followed by `702afe7`: reported frequency is recomputed from the final prescaler and ICR/OCRA after all related writes succeed. OCR/ICR/TOP increments are explicitly 32-bit, preventing AVR wrap to a zero denominator, including OCRA=65535. |

### Residual limits and review notes

- No target-hardware validation was performed. Flat host stubs cannot prove
  register access order, real timer behavior or AVR integer-promotion edge
  cases; the final 32-bit denominator casts were verified by source review and
  AVR builds in addition to host tests.
- Prescaler registers may remain modified when configuration fails during or
  after escalation, matching the pre-existing 8-bit escalation pattern. A
  failed `set_ocra` can also be followed by an attempted `set_ocrb` because of
  the existing `timerr |=` accumulation.
- Pre-existing non-blocking issues retained: FAST probe configurations with
  TOP=0 can report a duty cycle above 100 before narrowing to `uint8_t`;
  `timerr |=` remains in several 16-bit paths; and the toggle fast path has a
  pre-existing round-trip approximation instability.
- Remaining test gaps: timer `next_error` and timebase error injection,
  two-distinct-error process scenarios, observable multi-hard-instance init
  aggregation, and a shared timebase FIFO that does not model identical ticks
  for multiple software instances on the same timebase.
- The helper relies on public input validation for non-zero frequency; this is
  defensive only because all current call sites already enforce it.

## Transverse fix pass status — 2026-12-19 (historical)

On branch `flat_oob_memory_sanity_fixes` (base main `2008257`), **PWM-M2** is
**FIXED IN CODE**; every other PWM finding below remains **OPEN**. The original
findings, references and severity counts (including PWM-M2's historical placement
under the MAJOR heading and its later recalibration to CRITICAL) are retained
unchanged as a historical snapshot; this section was the status authority at
the time and is superseded by the PWM fix pass section above for later IDs.

**Validation performed:** 35 PWM tests pass, within the transverse branch total
of 233 tests across 12 host executables plus a successful AVR `MinSizeRel`
build; two independent reviews report no remaining blocker. No
hardware-in-the-loop test was run. **FIXED IN CODE** therefore means the change
and host/AVR build evidence exist, not that target hardware behavior is proven.
Only PWM-M2 is marked fixed; the PWM module as a whole is not proven.

| Finding(s) | Status | Evidence and remaining limits |
|---|---|---|
| **PWM-M2** | **FIXED IN CODE** | `c0a4897`: `PWM_ERROR_NULL_POINTER` appended to `pwm_error_t`; both `pwm_config_single` and `pwm_probe_config` now reject NULL `properties`/`clock_freq` before any dereference, and the Doxygen return contracts list the new code. Follow-up `e1f92e3` aligns the timebase test stub with the guarded conversions and completes the `pwm_config_single` documentation. Target hardware not validated. |
| **PWM-M1, M3, M4, M5, N1, N2** | **OPEN** | Not in the agreed transverse scope; the earlier follow-up interpretations below (M1 test gap, M3/M5 overlap, M5 severity) still apply. |

> **Follow-up 2026-12-19**: no functional PWM change has been made since the
> original review; all findings below remain open in the current code.
> - **PWM-M2** remains **CRITICAL** despite its historical placement under the
>   MAJOR heading: public calls can dereference unchecked pointers.
> - **PWM-M1** has more affected call sites than the original five examples;
>   tests still use `index == timer_index`, so they do not exercise the bug.
> - **PWM-M3/M5** overlap in the same frequency/OCR calculations but describe
>   different failure modes (invalid-input division/truncation versus
>   subtraction underflow). Keep them cross-referenced, not as independent
>   proof of two separate root causes.
> - **PWM-M5** remains **MAJOR** for an invalid configuration producing a
>   bounded wrong OCR value; escalate only if a deployed use can turn that
>   output into a safety or real-time failure. M5 appearing before M4 is a
>   historical ordering issue; IDs are intentionally not renumbered.
>
> Original references below are snapshot references.

## MAJOR

### PWM-M1 — PWM index used instead of `timer_index` when calling timer APIs
- **Refs**: `src/pwm.c:466`, `:563`, `:678`, `:728`, `:1068` — e.g.
  `timer_8_bit_set_prescaler(index, ...)`, `timer_8_bit_set_ocra/ocrb_register_value(index, ...)`
- The rest of those functions uses `timer_config->timer_index`. If the PWM index differs
  from the wired timer index (`pwm_config.hard[i].timer_index`), the module writes into
  the **wrong timer**.

### PWM-M2 — No `PWM_ERROR_NULL_POINTER`; two public functions dereference unchecked pointers (recalibrated MAJOR → CRITICAL: NULL deref reachable from an app call)
> **Status 2026-12-19: FIXED IN CODE** in `c0a4897` (stub/doc follow-up `e1f92e3`); see the status section above. The text below is the original snapshot.
- **Refs**: `inc/pwm.h:44-52` (enum lacks it), `pwm.c:380` (`pwm_config_single`),
  `:1358` (`pwm_probe_config`) — `properties`/`clock_freq` dereferenced without NULL
  check. Only `pwm_hard_config_complementary` (`:1453`) checks.

### PWM-M3 — Silent truncation / division by zero on invalid config
- `duty_cycle > 100` → `ocr_value > 255` silently truncated to `uint8_t`
  (`pwm.c:507,615,...`); `frequency == 0` → division by zero (`pwm.c:555` and
  `prescaler_value * properties->frequency` denominators); return of
  `compute_closest_prescaler` ignored (`:464`, `:726`) → on failure prescaler stays
  NO_CLOCK → value 0 → division by zero downstream. Neither `duty_cycle <= 100` nor
  `frequency != 0` is validated.

### PWM-M5 — Unachievable-high frequency underflows OCR to 0xFF/0xFFFF and returns OK (new, second pass)
- **Refs**: `src/pwm.c:547, 809, 1204, 1249, 1289` —
  `ocr_value = (*clock_freq / (prescaler_value * properties->frequency)) - 1` underflows
  when the division yields 0 (wraps to 0xFFFFFFFF, truncated to 0xFF/0xFFFF), so the
  `if (0U == ocr_value) return PWM_ERROR_CONFIG` guards (`:553, :815`) never catch the
  too-high case: OK is returned with a wrong OCRA/ICR programmed.
- **Suggested fix**: check the division result *before* subtracting 1.

### PWM-M4 — Software PWM can be started before configuration
- **Refs**: `src/pwm.c:~230` (`pwm_start`), `:443` (`switch_tick = duty*period/100`)
- `period == 0` → end-of-period condition always true → permanent reset each call.
  `duty_cycle > 100` also unchecked here.

## MINOR

- **PWM-N1** `pwm_init` accumulates errors with bitwise OR on enum values
  (`err |= pwm_init_single_hard(...)`, `~:130`) then masks with `PWM_ERROR_CONFIG` —
  works but fragile.
- **PWM-N2** `pwm_process` (`~:3050`) overwrites `ret` each iteration and `continue`s
  after errors — only the last error code is returned.

## Hardware alignment notes (OK)
- Frequency formulas match the datasheets (Fast PWM `f/(N*(TOP+1))`, phase-correct
  `f/(2*N*TOP)`, OCRA toggle divides by 2) across 8-bit, async and 16-bit branches;
  NORMAL polarity = clear-on-match mapping is consistent with the docs; complementary
  mode restricted to phase-correct with symmetric dead time on OCRB.

## Untested areas
- PWM index ≠ timer_index (M1); `duty_cycle > 100`; `frequency == 0`; `pwm_start` before
  soft config (M4); NULL `properties`/`clock_freq` (M2).
