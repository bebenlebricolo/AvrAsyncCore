# AvrAsyncCore

**A modular, fully testable, asynchronous core for 8-bit AVR — built to use *all* of the silicon you already own.**

> There are tens of millions of perfectly capable ATmega328 boards in the world,
> sold as "blink an LED" toys, with most of their real capability left dormant
> behind a beginner-friendly abstraction. AvrAsyncCore exists to hand that
> capability back.

---

## Why this exists

Somewhere in a drawer you probably have an Arduino UNO or Nano from years ago.
It still works. It is still, by any reasonable measure, a capable little computer:
a 16–20 MHz core, hardware timers able to synthesize multi-MHz PWM for power
electronics, an ADC, I2C, and more — all on inexpensive, robust silicon with an
energy envelope that is genuinely hard to beat.

The point of this project is **not** to chase newer, shinier parts with smaller
process nodes. There will always be something faster. The point is to do *more*
with what is already on your desk: to push the hardware to its limits, to leverage
every bit of the die, and to find the beauty in doing a lot with a few kilobytes.

AvrAsyncCore favours readable, consistent driver interfaces over raw register
access. That convenience comes with some overhead: a purpose-built driver that
accesses registers directly can be more compact and faster. The HAL does not
prevent application-specific optimisations; it provides a clean interface and
delegates as much work as possible to the hardware.

Constraint breeds craft: when you only have ~2 KB of RAM, every architectural
decision has to *mean* something. This codebase tries to make that trade-off
explicit rather than promise the smallest or fastest solution in every case.

If that resonates with you — readability, minimalism, sustainability through reuse,
and deliberate engineering on humble hardware — you're in the right place.

## What it is

AvrAsyncCore is a layered, **non-blocking** Hardware Abstraction Layer and a
cooperative "async core" for AVR microcontrollers (primary targets: the
ATmega328P / 328PB, i.e. the Arduino UNO / Nano, at 16 MHz, and the ATtiny88).
Instead of an RTOS (often too
heavy and too much overhead for tiny parts) or the Arduino stack (easy, but
leaving most performance and determinism on the table), it occupies the middle
ground:

- **Bare-metal performance and determinism**, with
- **Structured, asynchronous, cooperative drivers**, that are
- **Modular, multi-instance, and — unusually for embedded C — genuinely unit-testable.**

You trade some of Arduino's hand-holding for performance, modularity, and control.

## What makes it different

### Asynchronous, non-blocking by design
Drivers never busy-wait. Each exposes a state machine driven either by a
`*_process()` call in your main loop **or** by the relevant hardware interrupt.
The CPU is free to do useful work instead of spinning. A typical application loop
is a clean cooperative scheduler:

```c
while (true)
{
    i2c_process(0U);
    adc_read_values();
    hd44780_lcd_process();
    /* ... */
}
```

### Genuinely testable embedded code
This is the project's standout feature. The drivers are compiled and
**unit-tested on the host (PC) with GoogleTest** — no microcontroller required.
That includes a full **I2C bus simulator** with virtual devices and a simulated
TWI peripheral, exercising master/slave, transmit/receive, and mode-transition
scenarios that are nearly impossible to cover reliably on real silicon.

Most embedded HALs are untestable by construction. This one was designed the
other way around.

### Multi-instance via dependency injection
Drivers don't hard-code register addresses; they receive them through a handle:

```c
config.handle._TWCR = &TWCR0;   /* ATmega328PB names TWI0 registers with a 0 suffix */
config.handle._TWBR = &TWBR0;
/* ... */
```

This is what enables both **multiple peripheral instances** (e.g. the two TWI
units and two USARTs on an ATmega328PB driven by a single driver) **and** host-side testing
(inject pointers to fake registers).

### Consistent, defensive API
Every public function returns an explicit error enum, output parameters are
`* const`, and each driver ships a `get_default_config()` plus a unitary
get/set API for fine-grained control. The whole codebase reads as one library,
not a pile of experiments.

### Modular CMake build
Each driver and module is an independent CMake target with its own tests.
Cross-compilation for AVR is handled by a dedicated toolchain file
(`Toolchain/avr8-gcc-toolchain.cmake`); the test suite builds natively for your
host.

## Architecture

The codebase is organised in clear layers:

```
Drivers/     Hardware-facing peripheral drivers (touch registers directly)
Modules/     Higher-level features built on top of drivers (no direct HW access)
Utils/       Small shared helpers (e.g. memutils)
ExampleApp/  Reference application wiring it all together
Tests/       Host-side GoogleTest build aggregating every component's tests
Toolchain/   AVR8 GCC CMake toolchain file
Docs/        Research notes, methods, post-mortems (not code documentation)
```

The distinction is principled: **drivers** speak to hardware; **modules**
compose drivers into higher-level capabilities (e.g. a software timebase built
on a hardware timer).

### What's included today

| Component | Type | Status |
|----------|------|--------|
| ADC | Driver | Implemented + tested |
| I2C / TWI (master & slave, async) | Driver | Implemented + tested (with bus simulator) |
| UART / USART (USART0 & USART1, async TX + RX ring buffer, polling or interrupt) | Driver | Implemented + tested (#10) |
| IO (GPIO) | Driver | Implemented + tested |
| HD44780 LCD | Driver | Implemented + tested |
| Timer 8-bit / 16-bit / 8-bit async / generic | Driver | Implemented + tested |
| Timebase | Module | Implemented + tested |
| PWM (software + hardware, complementary outputs & dead time) | Module | Implemented + tested (PR #6) |

## Origins: LabBenchPowerSupply

AvrAsyncCore grew out of the **LabBenchPowerSupply** idea: a bench power supply
built around an Arduino Nano, converting mains-derived voltage down to a
regulated 0-16 V with voltage and current control. That project has not (yet)
seen the light of day: the child outgrew the parent, and AvrAsyncCore became
the project in its own right.

## Getting started

### Prerequisites
- An AVR toolchain on `PATH`: `avr-gcc`, `avr-g++`, `avr-objcopy`, `avr-size`,
  `avr-objdump` (plus `avr-libc`). On Windows, an Atmel Studio 7 installation is
  auto-detected from the registry.
- CMake ≥ 3.20
- For the tests: a host C/C++ compiler and **GoogleTest** (`find_package(GTest)`).

### Build the firmware (cross-compiled for AVR)

The root build is configured for the ATmega328PB at 16 MHz and selects the AVR
toolchain automatically (the same drivers compile unchanged for the ATmega328P
and the ATtiny88 — see the multi-MCU rules in [AGENTS.md](AGENTS.md)).

```sh
cmake -B build -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build
```

On Linux you may need to point CMake at your AVR sysroot, e.g.:

```sh
export AVR_FIND_ROOT_PATH=/usr/avr   # or /usr/lib/avr, /usr/local/avr, ...
```

### Build and run the tests (natively, on your machine)

The test suite is a separate CMake project under `Tests/`. It builds the drivers
for the host with `UNIT_TESTING` defined and links against GoogleTest.

```sh
cd Tests
# On Linux, AVR register headers are taken from /usr/avr/include by default.
# On Windows, pass the path explicitly, e.g. -DAVR_INCLUDES=C:/path/to/avr/include
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./run_all_tests.sh
```

`run_all_tests.sh` walks `build/bin/`, runs every test executable it finds, and
prints a summary of any failures. No microcontroller required to run the tests —
that's the point.

## Roadmap

- Drivers for the remaining ATmega328PB peripherals: EEPROM (#12),
  Watchdog, SPI, sleep modes & power management, external interrupts, clock
  system (CCP), analog comparator, capacitive touch (PTC), output compare
  modulator (OCM), and the Timer3/Timer4 instances. (UART is done: #10.)
- CI/CD: build pipelines and test runs on every push are in place (#3);
  still open: Doxygen documentation published automatically (#4) and code
  coverage for all targets (#5).
- An `Examples/` folder and a `Readme.md` in each driver/module, explaining
  what it does and how to use it (#14) — including a minimal UART echo example.
- Keep the HAL portable across AVR8 MCUs (ATmega328P/328PB, ATtiny88, …):
  instance counts as config macros, handle-based register access, compile-time
  profiles to strip unused code on small parts (rules in [AGENTS.md](AGENTS.md)).
- Formalise the cooperative **"core"** into a proper, reusable scheduler so the
  name fully earns itself.
- Explore portability of the architecture beyond AVR (the testable, async,
  dependency-injected design is largely silicon-agnostic).
## Status & philosophy of "done"

This is a long-running, lovingly built personal project, intentionally
incomplete in places rather than rushed. The foundations (drivers, modules,
testing infrastructure) are solid and tested; some higher-level features are
still in progress. Contributions, questions, and curiosity are welcome.

## License

Released under the **GNU General Public License v3.0**. See [LICENSE](LICENSE).
