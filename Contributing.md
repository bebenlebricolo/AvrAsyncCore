# Contributing to AvrAsyncCore

Thanks for your interest in AvrAsyncCore.
This is a small, lovingly maintained open-source project (GPLv3), and every contribution is welcome — bug reports, ideas, and code alike.

## What makes a good contribution
Those are indeed very common guidelines you can find everywhere, but for the sake of the exercise, let's break them down again:

- **Keep contributions short and contained.** One bug fix or one feature per pull request, rather than large refactors mixed with unrelated changes.
- **Explain the patch.** In the PR description, describe the **root cause** of the bug (or the motivation for the feature) and the **consequences** of the change: what behavior changes, which components are affected, and any trade-off involved.
- **Test your change.** The host test suite must pass (see below). Patches that are additionally **tested on real hardware** carry extra weight.
- **Attach evidence for non-trivial code.** Anything that supports a non-obvious piece of code is welcome: hardware datalogger reports, oscilloscope captures logic-analyzer traces, measurements of timing/jitter/power, etc.
  - Those real-world measurements are absolute gold and are the ultimate target of the drivers: editing code to make the hardware go bleep-bloop as we expect it. They add huge value to a PR, discussion and code patches.

## Testing expectations

Testing in this project means:

1. **Host unit tests** — every component is unit-tested on the PC with GoogleTest (`Tests/` project, register stubs and simulators). Your change must keep the
   whole suite green: `cd Tests && cmake -B build && cmake --build build && ./run_all_tests.sh`.
2. **Strict API contracts** — public APIs return explicit error codes, never crash on bad input (`NULL` pointers, out-of-range ids), and the code must be free of
   Undefined Behavior, crashes and CPU panics.
3. **Real hardware when possible** — stubs and simulators cover most cases, but a  patch validated on an actual ATmega328P/328PB (or ATtiny88) is more valuable.
   Mention it in the PR and attach any measurements you have.

## Use of AI agents

Working with AI agents (code generation assistants) is **allowed**, provided that:

- the **author fully understands** the code they submit — you are responsible for every line in your PR, as if you had written it yourself;
- the code is **properly tested** (host suite green, hardware validation when relevant);
- the PR description still explains causes and consequences, in your own words.

Undisclosed, unreviewed, or untested AI-generated patches will be closed.

## Workflow

1. Open an issue first for anything non-trivial (bug report or feature proposal) so the approach can be discussed.
2. Fork, create a short-lived branch (`feature/...` or `fix/...`), keep the diff minimal and focused.
3. Follow the coding and documentation conventions described in [AGENTS.md](Agents.md): pure C, no dynamic allocation, non-blocking cooperative
   APIs, explicit error enums, "static first" configuration, full Doxygen docs.
4. Make sure the host tests pass, then open a pull request with a clear description of causes and consequences.

## License

By contributing, you agree that your contributions are licensed under the **GNU GPL v3.0**, like the rest of the project.
