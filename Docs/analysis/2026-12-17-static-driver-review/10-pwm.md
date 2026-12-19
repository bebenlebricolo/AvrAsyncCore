# 10 — Pwm module (`Modules/Pwm/`)

Static review of `inc/pwm.h`, `src/pwm.c` (3252 lines: hard PWM on 8/16-bit timers,
complementary outputs with dead time, software PWM) and `Tests/` (2409 lines).
Findings sorted by severity.

## Transverse fix pass status — 2026-12-19

On branch `flat_oob_memory_sanity_fixes` (base main `2008257`), **PWM-M2** is
**FIXED IN CODE**; every other PWM finding below remains **OPEN**. The original
findings, references and severity counts (including PWM-M2's historical placement
under the MAJOR heading and its later recalibration to CRITICAL) are retained
unchanged as a historical snapshot; this section is the current status authority
and supersedes the earlier 2026-12-19 follow-up note below only for PWM-M2.

**Validation performed:** 35 PWM tests pass, within the transverse branch total
of 232 tests across 12 host executables plus a successful AVR `MinSizeRel`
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
