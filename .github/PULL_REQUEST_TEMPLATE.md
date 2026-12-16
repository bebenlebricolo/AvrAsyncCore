# Pull Request

Thanks for contributing to AvrAsyncCore. Please keep the description short but complete — see [Contributing.md](../Contributing.md) for the full guidelines.

## What & why

- **Type**: bug fix / feature / docs / refactor / other
- **Root cause** (for a bug) or **motivation** (for a feature):
- **Consequences of this change**: behavior changes, affected components, trade-offs:

## Testing

- [ ] Host test suite passes: `cd Tests && cmake -B build && cmake --build build && ./run_all_tests.sh`
- [ ] Tested on real hardware (ATmega328P/328PB/ATtiny88): yes / no / n-a
- [ ] Evidence attached for non-trivial code (datalogger report, oscilloscope capture, logic-analyzer trace, timing/jitter/power measurements...): yes / no / n-a

## AI assistance

- [ ] This PR was written with the help of an AI agent. I fully understand every line of it and take responsibility for it, as required by [Contributing.md](../Contributing.md).
- [ ] No AI assistance was used.

## Checklist

- [ ] Follows the conventions in [AGENTS.md](../Agents.md) (pure C, no dynamic allocation, non-blocking APIs, explicit error enums, static-first config, full Doxygen docs)
