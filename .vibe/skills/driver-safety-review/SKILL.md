---
name: driver-safety-review
description: Load this skill when asked to perform a static code review / safety audit of the AVR drivers and modules (Drivers/, Modules/) of AvrAsyncCore — e.g. "revue statique", "analyse de sécurité", "vérifie la parité driver/hardware", "audite les drivers avant release". Produces a dated findings report under Docs/analysis/ with severity-sorted findings and stable IDs.
---

# Driver safety review

Use this skill to run a **read-only static review** of one or more components
(`Drivers/*`, `Modules/*`) of AvrAsyncCore and document the result as dated Markdown
files under `Docs/analysis/`. This is the method used for
`Docs/analysis/2026-12-17-static-driver-review/` — treat that folder as the reference
example of the expected output shape.

## Ground rules

- **Read-only by default.** Never modify driver/module code during the review. Nothing
  is compiled or executed unless the user explicitly asks for a build/test run.
- The project rules in `AGENTS.md` are the conformance baseline: explicit `*_error_t`
  enums with `*_ERROR_OK` first, NULL checks on pointers, non-blocking cooperative
  state machines (`*_process()`), static-first (no malloc), short ISRs, handles wired
  once in `config.c`, Doxygen contracts. Judge every component against these.
- **Datasheets are the golden source of truth** for hardware behavior (see
  `AGENTS.md` → Hard references: ATmega328PB / ATtiny88 datasheets + errata). Check
  register/bit mappings, write-1-to-clear flags (TIFR, TWINT), 16-bit access order via
  the TEMP register, flag read order (e.g. status register before data register).
- Host tests use flat-memory stubs: they **cannot** detect 16-bit access-order bugs or
  write-1-to-clear semantics, and they are single-threaded so ISR↔main races are
  invisible. Keep this in mind when saying "tests pass" — cross-reference the
  component's `Tests/` to list what is genuinely *not* covered.

## Method — four axes per component

For each component, read the public header(s), private header(s), all `src/*.c`, and
its `Tests/` (including stubs/simulators), then analyze:

1. **Hardware alignment** — right registers/bits/flags, correct access sequences and
   timing assumptions vs the datasheet.
2. **Architecture conformance** — AGENTS.md rules above + consistency with the other
   components (lifecycle, naming, error handling).
3. **Potential bugs & untested areas** — state-machine inconsistencies, off-by-one,
   overflows, missing flag clears, races, unvalidated config from the app side;
   explicitly list behaviors not covered by the existing tests.
4. **Safety** — OOB memory access, NULL dereference, use before init, non-atomic
   16-bit data shared ISR/main, long work in ISRs.

When the volume is large, parallelize the reading with child agents (one per
component or group), giving each the axes above; consolidate the findings yourself so
cross-component architectural divergences are caught.

## Severity legend (use exactly these levels)

Severity measures the **worst-case consequence of the failure in the deployed system**,
not just the defect class. Calibrate with these anchors:

- A failure that can **deadlock/block the MCU** (e.g. infinite ISR loop, livelock,
  stuck state machine) on a system that must react in time to prevent material damage
  or personal harm outranks a misconfiguration that is merely hard to debug.
- **Memory corruption** (OOB write, NULL deref reachable from app config) is always
  CRITICAL regardless of how unlikely the trigger seems.
- A wrong-but-bounded hardware setting (e.g. an inverted pull-up bit) that cannot
  escalate beyond "feature broken, debug annoying" is typically MAJOR.

When unsure between two levels, pick the **higher** one and record the reasoning plus
the trigger conditions in the finding (see confidence levels below).

- **CRITICAL** — possible memory corruption (OOB write), or a failure mode that can
  hang/livelock the firmware or break real-time reaction on target (e.g. infinite ISR
  loop). Fix before any on-hardware use.
- **MAJOR** — incorrect behavior in real conditions (inverted logic, races, missing
  flag handling) or violation of a documented API contract.
- **MINOR** — style, doc, dead code, limited-impact edge cases.

## Output format

Write the results to `Docs/analysis/<YYYY-MM-DD>-static-driver-review/` (UTC date of the
review):

```
Docs/analysis/<date>-static-driver-review/
├── Readme.md                 # context, scope table, method, severity legend, summary counts, limitations
├── 00-cross-cutting.md       # systemic patterns shared by several components
├── 01-<component>.md         # one file per component, findings sorted by severity
├── 02-....md
└── ...
```

- Project docs are **in English** (convention from `Docs/Readme.md`).
- Every finding gets a stable ID `<COMPONENT>-<C|M|N><n>` (e.g. `I2C-C1`, `T8-M2`)
  so it can be referenced from GitHub issues, plus `file:line` references, a short
  description, the impact, and a suggested fix direction.
- Every finding also carries a **confidence level** and what would refute it:
  - `CONFIRMED` — verified by direct reading of the code and the datasheet (state the
    datasheet section);
  - `PROBABLE` — very likely, but depends on a configuration or a call pattern (state
    which);
  - `HYPOTHESIS` — needs on-hardware or ISR-context validation to confirm (state the
    experiment that would refute it);
  - `STYLE` — architectural/documentation improvement, not a defect.
  Severity is intrinsic gravity only; record trigger conditions and application impact
  separately from the severity label.
- For ISR↔main shared-data fixes, prefer `ATOMIC_BLOCK` / SREG save-restore over raw
  `cli()/sei()`, keep critical sections short, and don't introduce cross-module
  dependencies in the fix.
- Each component file ends with an **Untested areas** section.
- The Readme ends with a **Limitations** section (static only, stub blind spots,
  single-threaded tests).
- The findings are meant to feed GitHub issues: one issue per CRITICAL/MAJOR finding
  (MINOR findings grouped per component). **Never** fetch remote URLs or use the
  `gh` CLI without explicit per-session permission (AGENTS.md → Remote repository).

## After the review

- Summarize counts (CRITICAL/MAJOR/MINOR per component) in the final answer.
- Do not commit anything unless the user asks for a commit (then follow the AGENTS.md
  commit strategy: `git commit -s`, short imperative message).
