# Driver contract checks and embedded NULL policy

Design reference (2026-12-19). **Status: proposed policy for future implementation; no macro or driver code is changed by this note.** Related issue: [AvrAsyncCore#8](https://github.com/bebenlebricolo/AvrAsyncCore/issues/8).

## Decision summary

| Topic | Decision |
|---|---|
| Current baseline | Keep the existing checks and public error contracts until a separate implementation change adopts this policy. |
| Default | Contract checks are enabled by default. Release or `NDEBUG` must not silently disable them. |
| Opt-out | Any disabled-check profile is explicit, documented, measured, and accepted by the application integrator. |
| Validation location | Validate static configuration once during initialization; retain appropriate checks at public API boundaries. |
| Internal hot paths | Redundant checks may be omitted only after the corresponding invariant is established and documented. |
| NULL severity | Assess read/write direction, access type and size, target memory mapping, reachability, and deployed impact; do not apply a universal NULL = CRITICAL rule. |
| ISR/main shared data | Use short, SREG-saving atomic sections where appropriate; `volatile` alone is not atomicity. |

## Why NULL needs contextual treatment

On an AVR target, dereferencing address zero does not necessarily produce an immediate, visible fault. Depending on the MCU, the accessed type, and the access size, low data-space addresses can alias the register file, I/O locations, or SRAM. A read can return a plausible but meaningless value; a write can corrupt state and cause a later, unrelated failure.

Therefore, a NULL dereference is not automatically CRITICAL in every context. Severity must consider:

- whether the access is a read or a write;
- the accessed type and size;
- the target memory map;
- whether an application can reach the call without a documented precondition;
- the consequence in the deployed system, including corruption, hangs, and real-time impact.

An unchecked write through a public pointer without a non-NULL contract remains a CRITICAL candidate. This contextual rule does not close or downgrade any existing finding by itself.

A NULL check also has a limited scope: it detects literal NULL, not an uninitialized non-NULL pointer, a dangling pointer, an invalid ID, an incorrect length, or an ISR/main race. It is one contract check, not a proof of memory safety.

## Contract-check policy

### Default and explicit opt-out

Use a project-specific configuration macro rather than tying checks to `NDEBUG` or to the build type name. `AAC_CONTRACT_CHECKS` is an illustrative name, not a decided API.

The recommended implementation shape has three behaviors:

1. **Return error** (default): public APIs reject invalid arguments with their documented error enum.
2. **Debug diagnostic**: development builds redirect a violation to an assertion, log, or application-provided hook.
3. **Off**: checks are omitted only by an explicit integrator decision.

The exact macro name, mode values, and whether overrides are global or per component remain open design choices.

Disabling checks changes how a violation is detected; it does not make an invalid pointer valid or make its dereference safe. A Release build is a deployed artifact, not a reason by itself to remove protection.

### Where checks belong

1. **Static configuration and handle wiring**: validate LUTs, register handles, instance counts, and related invariants once during initialization or in a dedicated configuration-validation entry point. Prefer compile-time checks where the C language and the configuration actually permit them; do not assume every pointer can be proven at compile time.
2. **Public API boundaries**: retain appropriate NULL, ID, range, and length checks, especially for caller-owned buffers and operations that write through pointers. These checks are usually small compared with the peripheral transaction they guard, but their cost must still be measured on the constrained targets.
3. **Internal and hot paths**: avoid redundant checks only after the caller and callee share a documented invariant. Do not put long validation, callbacks, bus transactions, or complete state machines inside ISRs or atomic sections.
4. **Other invalid inputs**: treat NULL checks as one part of contract validation. Lengths, ranges, initialization state, pointer lifetime, and shared-data consistency need their own checks or design constraints.

### Client contract when checks are disabled

An integrator selecting the off profile accepts responsibility for all documented preconditions. The driver documentation must state which error returns are no longer guaranteed in that profile. Silence or an undocumented change of API behavior is not an acceptable opt-out.

The current “better safe than sorry” implementation remains the baseline until this policy is implemented and the project rules and driver documentation are updated in a separate change.

### Verification and measurement

- Run the host contract tests with checks enabled: literal NULL, invalid IDs, zero or excessive lengths, and uninitialized/static configuration cases.
- Build a checks-disabled profile to verify compilation and measure flash/RAM impact; this is not a safety test.
- Measure cycles and code size on the actual AVR targets before moving checks out of hot paths. Do not assume either that every check is free or that every check is too expensive.
- Keep host stubs independent of the AVR sysroot. Single-threaded host tests do not prove ISR/main race freedom.

## Related design constraint: atomic ISR/main data

For shared 16-bit data or multi-field snapshots, prefer short critical sections based on avr-libc `<util/atomic.h>`:

```c
#include <util/atomic.h>

ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    /* Short snapshot or read-modify-write of shared data only. */
}
```

`ATOMIC_BLOCK` is provided by avr-libc, not by AVR GCC itself. `ATOMIC_RESTORESTATE` saves and restores SREG; `ATOMIC_FORCEON` is appropriate only when deliberately re-enabling interrupts is part of the contract. Snapshot related fields together when their consistency matters, and keep `volatile` as a separate compiler-visibility tool rather than an atomicity mechanism.

If an atomic abstraction is introduced, provide a deliberate `UNIT_TESTING` implementation without adding an AVR-sysroot dependency to host tests. Relevant static-review findings include X-M3, ADC-M5/M6, UART-M1, I2C-M7, and TB-M1 in [the cross-cutting review](../analysis/2026-12-17-static-driver-review/00-cross-cutting.md).

## Open decisions before implementation

- Final macro name, mode values, and global versus per-component overrides.
- The exact public-API precondition list and the behavior guaranteed in each profile.
- Which initialization-time validators belong in each driver versus a shared utility.
- Migration of `Agents.md`, driver Readmes, Doxygen contracts, and the static-review severity wording.
- Acceptable cycle/flash/RAM thresholds and the target measurement method.
- The implementation order relative to the footprint work tracked by #15 and driver documentation work tracked by #14.

## References

- [Issue #8 — unnecessary NULL-pointer checks](https://github.com/bebenlebricolo/AvrAsyncCore/issues/8)
- [Project rules](../../Agents.md)
- [Static driver review — cross-cutting findings](../analysis/2026-12-17-static-driver-review/00-cross-cutting.md)
- avr-libc `<util/atomic.h>` documentation for `ATOMIC_BLOCK`, `ATOMIC_RESTORESTATE`, and `ATOMIC_FORCEON`.
