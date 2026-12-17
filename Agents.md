# AGENTS.md — AvrAsyncCore

This document describes the hard rules set for autonomous/AI agents and serves as a "set in stone" reference to guide implementation.

# Project identity

AvrAsyncCore is an **asynchronous, cooperative HAL for 8-bit AVR microcontrollers**.
Primary targets: **ATmega328P / 328PB** (Arduino UNO/Nano, 16 MHz) and **ATtiny88**
(less powerful: every byte and every cycle counts even more).

The HAL is meant to stay valid for a **wide variety of AVR8-based microcontrollers**, not just
the primary targets. Consequences at design time:

- Peripheral **instance counts are compile-time config macros** (`UART_DEVICES_COUNT`,
  `I2C_DEVICES_COUNT`, ...) so single-instance chips (e.g. ATtiny88 has one USART, no USART1)
  are supported by configuration, not by code changes.
- Driver code **never references MCU-specific register symbols** directly: it goes through
  handle pointers wired once by the application (`config.c`), so the same driver compiles for
  any AVR8 core through `-mmcu`.
- **Preprocessor directives select whole code sections** (`UART_IMPLEM_FULL_DRIVER/TX/RX`,
  `I2C_IMPLEM_*`, ...): public APIs must be designed flexible enough to run on small vs
  powerful chips, and compile-time profiles strip what a given target does not need.
- MCU identification must rely on the **compiler-provided `__AVR_<MCU>__` macro** (defined by
  avr-gcc from `-mmcu`). Never force a `__AVR_*__` macro manually in CMake: hardcoding e.g.
  `__AVR_ATmega328P__` while targeting `atmega328pb` makes the wrong macro true on 328PB
  builds (see `Docs/post-mortem/avr-libc-headers-shadowing-host-builds.md`).

Guiding principles:

- **Bare-metal, no OS.** This is a HAL designed to run **without any operating
  system**, in pure bare-metal. That is its trademark and a clear selling point for
  developers who do not need an embedded OS: no RTOS, no scheduler to configure —
  just cooperative, non-blocking drivers on top of the hardware.
- **Pure C** (recent C revisions are accepted), compiled with the AVR GCC toolchain
  (`Toolchain/avr8-gcc-toolchain.cmake`).
- **No dynamic allocation**: no `malloc`/`free`, ever. Everything is static.
- **Cooperative multitasking**: no function ever busy-waits. Every function returns
  as fast as possible; progress state is kept in static structures and resumed on the
  next call (`*_process()` in the main loop, or via an **optional** hardware interrupt —
  both modes must coexist).
- **Hardware-critical performance, very limited CPU**: we push the hardware to its
  limits (multi-MHz PWM from hardware timers, ADC, TWI...) with determinism and no
  useless indirection. The constraint (~2 KB of RAM on a 328P) must give meaning to
  every architectural decision.

# Repository structure

```
Drivers/     Strict hardware-facing drivers: touch registers directly
             (Adc, I2c, Io, Lcd_screen, Timers/Timer_8_bit|Timer_8_bit_async|Timer_16_bit|Timer_generic)
Modules/     Higher-level abstractions combining several drivers, no direct HW access
             (Pwm, Timebase)
Utils/       Small shared helpers (memutils)
ExampleApp/  Reference application wiring drivers + modules together (config, setup, main)
Tests/       Host-side GoogleTest suite aggregating every component's tests
Toolchain/   AVR8 GCC CMake toolchain file
Docs/        Project-level docs that are not code documentation: research notes,
             methods, designs, diagrams, schematics, measurements (see Docs/Readme.md)
```

Each driver/module also has its own `Tests/` (register stubs, I2C bus simulator) and
sometimes its own `Examples/` (client firmware, e.g. `Drivers/I2c/Examples/`).
Layering rule: **a driver talks to the hardware, a module composes drivers**.

# Anatomy of a component

Every driver/module follows the same file layout:

```
<Component>/
├── CMakeLists.txt          # independent CMake target (library) for this component
├── inc/                    # public headers (the public API, e.g. i2c.h, *_reg.h)
├── private_inc/            # private headers (internal types/data, e.g. adc_stack.h)
├── src/                    # implementation (.c)
├── Tests/                  # host GoogleTest suite + Stub/ (register stubs, simulators)
└── Examples/               # optional client firmware using this component
```

When adding a new driver/module:

1. Create the directory tree above under `Drivers/` or `Modules/`.
2. Write its own `CMakeLists.txt` target.
3. **Register the new directory in the parent `CMakeLists.txt`** (`Drivers/CMakeLists.txt`
   or `Modules/CMakeLists.txt`) via `add_subdirectory(...)` — otherwise the component
   is never built.
4. **Use an existing driver as a template**: start from the **ADC driver**, which is
   relatively simple and shows the canonical patterns. Note that **I2C is a very
   complex driver** — but SPI and UART/USART will likely reuse similar patterns from
   it (bus state machine, async transfers, interrupt handling), so read it before
   writing those.

# Implementation style

## API and error handling

- Every public function returns an **explicit error enum** (`*_error_t` with
  `XXX_ERROR_OK` as the first value) — never `void` for an operation that can fail.
- Output parameters are `* const`; pointers are checked against `NULL`
  (`*_ERROR_NULL_POINTER`).
- Each driver exposes a **`get_default_config()`** plus a unitary get/set API per
  parameter (`timer_8_bit_set_prescaler(...)` / `timer_8_bit_get_prescaler(...)`),
  and a lifecycle of `init` / `reconfigure` / `deinit` + `start` / `stop`.
- Naming is `snake_case`, prefixed by component (`timer_8_bit_*`, `pwm_*`, `io_*`).

## Public vs private API

Each component exposes two kinds of headers:

- **Public header** (e.g. `i2c.h`): the API intended for application code. It
  declares the public types, error enums, handles and functions.
- **Private header** (e.g. `i2c_private.h`, or a `private_inc/` directory): encodes
  the **data structures, types and data used internally** by the driver/module.

Private headers are **not meant to be used by application code**. Their real added
value is **enhanced (even exhaustive) testability** of drivers down to the register
level: in a unit-test context they expose the internal data structures of interest so
the internal layer can be tested deeply.

## "Static first" — configuration encoded at compile time

We shift as much of the load as possible to compile time, so the compiler and linker
can optimize well, and so drivers can be **re-cut (repartitioned) if needed**:

- **Handles contain pointers to the raw registers** and are declared `extern` in the
  header, then **hard-encoded once and for all** in an application-level `config.c`,
  using designated initializers:

  ```c
  timer_8_bit_handle_t timer_8_bit_static_handle[TIMER_8_BIT_COUNT] =
  {
      {
          .OCRA = &OCR0A,
          .TCCRA = &TCCR0A,
          /* ... */
      }
  };
  ```

  These handles have no reason to be reconfigured dynamically: they are encoded
  statically. This is also what makes the code **multi-instance** (several timers,
  several TWI units on a 328PB) and **testable on the host** (we inject pointers to
  fake registers).
- Instance counts are **compile-time config macros**
  (`PWM_MAX_HARD_INSTANCES`, `TIMER_8_BIT_COUNT`, `TIMEBASE_MAX_MODULES`...) defined
  in `config.h`, with a `#ifndef` + `#warning` fallback in the component header.
- Static lookup tables (`port_lut`, `io_pins_lut`, `mux_table`) are `static` and
  `const` whenever possible; internal driver state lives in `static` variables in the `.c`.
- No `malloc`, no linked lists, no function pointers except for application callbacks
  that are genuinely needed.
- **Designated initializers fed by well-chosen enums are a preferred style in this
  codebase**: they are among the most explicit and self-documenting constructs
  available in C. Prefer them wherever a configuration or lookup is encoded
  statically.

## Non-blocking / cooperative

- Any long operation is a **state machine**: `xxx_process(id)` advances by one step and
  immediately returns an error code or a state (`XXX_STATE_BUSY`, `READY`...).
- The application loop is a plain cooperative loop:

  ```c
  while (true)
  {
      i2c_process(0U);
      adc_read_values();
      hd44780_lcd_process();
  }
  ```

- Hardware interrupts are **optional**: the driver works with `*_process()` alone, and an
  `ISR(xxx_vect)` may call the internal handler (e.g. `adc_isr_handler()`,
  `timebase_interrupt_callback(0U)`) for better performance. Never block inside an ISR.

# Host testing

Testing in this repo means two things:

1. **Testing strict API contracts and safety.** Tests verify that public APIs honor
   their documented contracts (explicit error codes, `NULL`/out-of-range rejection)
   and that the code is **safe**: no Undefined Behavior, no crashes, no CPU panics.
2. **The role of stubs.** Stubs re-implement the hardware abstractions: they hook
   into the registers and emulate the peripheral's behavior based on the datasheet
   description. For example, the I2C driver ships its own **bus simulator** with
   virtual devices and a simulated TWI peripheral.

Every driver receives stubs that encode the **hardware behavior assumptions**. This is
crucial for developing drivers **without an Atmel-ICE probe or other costly
equipment**. It works well about 90% of the time; in the remaining cases, hardware
behavior must be adjusted against what is observed in the simulator (Microchip's
deployed VHDL simulator) or directly on the chip.

Practical rules:

- Each component has a `Tests/` directory compiled on the host with `UNIT_TESTING`
  defined, using register stubs (`*_registers_stub.c`) and, where relevant, a full
  simulator (e.g. the virtual I2C bus with fake devices).
- **Never add the AVR sysroot (`AVR_INCLUDES`, e.g. `/usr/avr/include`) to a host test
  target.** For `#include <stdint.h>`, `-I` dirs are searched before the system ones, so
  avr-libc's `stdint.h` would shadow the host one — and avr-libc defines `uint32_t` as
  `unsigned long` (8 bytes on x86-64), silently breaking the C/C++ ABI of every shared
  struct. Under `UNIT_TESTING` a driver must not include `<avr/*>` headers at all: register
  stub headers provide the bit definitions instead (see the `adc_reg.h` / `uart_reg.h`
  `#ifdef UNIT_TESTING` pattern). Full story in
  `Docs/post-mortem/avr-libc-headers-shadowing-host-builds.md`.
- **Stubs may be modified, within two rules.**
  1. A stub that represents a hardware component (e.g. an SPI peripheral) must encode
     a **realistic hardware behavior**, as described in the datasheet. If a test
     fails, the driver adapts to the stub, not the other way around — except for a
     documented hardware-behavior adjustment (validated against the VHDL simulator or
     the real chip, see above).
  2. Stubs may also deliberately put the driver into **broken configurations** to
     exercise edge cases and limit behavior.
  - **Invalid use**: encoding an unrealistic or impossible hardware behavior in a
    stub and observing what the driver does with it.
- Debug functions reserved for tests stay behind `#ifdef UNIT_TESTING`.
- Test build: `cd Tests && cmake -B build && cmake --build build && ./run_all_tests.sh`.

# Documentation style

- **APIs are thoroughly documented and must stay that way.** Every public function has
  a Doxygen block: `@brief` (one behavioral sentence, with `Note:` where relevant),
  `@param[in]` / `@param[out]` named and described, and `@return` which **lists every
  possible error code and its cause**:

  ```c
  /**
   * @brief initialises targeted timer with the given configuration. Timer does not start yet, but will be fully configured.
   * @param[in]   id     : targeted timer id (used to fetch internal configuration based on ids)
   * @param[in]   config : container holding timer configuration to be written into its registers
   * @return
   *      TIMER_ERROR_OK                  : operation succeeded
   *      TIMER_ERROR_UNKNOWN_TIMER       : given id is out of range
   *      TIMER_ERROR_ALREADY_INITIALISED : timer already initialised, use reconfigure instead
  */
  ```

- Types (`typedef struct` / `enum`) have a `@brief` and each field an inline
  `/**< ... */` comment.
- File header: `FreeMyCode` block (GPLv3) + GPL license text, `#ifndef XXX_HEADER`
  include guards, `extern "C"` for C++ test compatibility.
- In the code, **comments explain the non-trivial parts** (bit manipulation, register
  choices, trade-offs) — e.g. "Copy the io as we don't want to modify original io
  configuration in-place". No comments that merely paraphrase the code.
- Large visual sections of the code use comment banners (`####...####`) to structure
  headers and `.c` files.

# Build — dual CMake tree

The project uses **two separate CMake build trees**, never mixed:

1. **Cross-compilation tree (firmware, targets AVR hardware)**
   - Root `CMakeLists.txt`, configured with the AVR8 GCC toolchain file
     (`Toolchain/avr8-gcc-toolchain.cmake`), i.e. `avr-gcc` / `avr-libc`.
   - Default target: **ATmega328P @ 16 MHz**; build type `MinSizeRel` to minimize
     flash usage:
     `cmake -B build -DCMAKE_BUILD_TYPE=MinSizeRel && cmake --build build`
     (on Linux, point CMake at the AVR sysroot, e.g.
     `export AVR_FIND_ROOT_PATH=/usr/avr`).
   - Produces the firmware (`.elf`/`.hex`) plus size reports (`avr-size`).
2. **Host tree (tests, compiled natively on the dev machine)**
   - Separate CMake project under `Tests/`, built with the **host compiler**
     (x86-64 or ARM64 depending on the host platform), **not** with avr-gcc.
   - Compiles the drivers with `UNIT_TESTING` defined, links against GoogleTest and
     the register stubs/simulators, and produces one test executable per component:
     `cd Tests && cmake -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build && ./run_all_tests.sh`

In both trees, each driver/module is an **independent CMake target** with its own
sources and its own tests.

# Working rules for agents

- Always read a component's public header and its existing tests before modifying its
  implementation; never break the documented API.
- Any new public API must follow the pattern: error enum + `get_default_config()` +
  unitary get/set + full Doxygen doc.
- Prefer `static` / `const` / designated initializers over any form of dynamic
  initialization; never introduce dynamic allocation.
- Keep functions non-blocking; if an ISR is added, it must call a short internal
  handler, never long logic.
- After any change, build the host tests and run `Tests/run_all_tests.sh`.

# Git commit strategy

- When committing, always use **`git commit -s`** to add a `Signed-off-by:` trailer
  (Developer Certificate of Origin).
- Keep commit messages short and imperative ("Add pwm_hard_update_duty api", not
  "Added..."); one logical change per commit.
- Do not commit build artifacts (`build/` directories are not source).

# Remote repository access and reference (publicly available)

The repository is hosted on Github at: https://github.com/bebenlebricolo/AvrAsyncCore.
You may use the repository link to inspect the public project: https://github.com/users/bebenlebricolo/projects/1 and see what's left in the backlog, when you're reading roadmaps, etc.
Note for agents: always ask (for each new session) before fetching the remote urls.
Optional: on certain host machines, the github cli can be installed on the systems. This can be used to manage the projects, issues and PRs. Agents: always ask for permission before attempting anything with gh cli !

## GitHub issues standard

Issue titles follow the pattern:
"[topic/category] short and meaningful description"

Suggested categories: `driver/<name>`, `module/<name>`, `docs`, `ci`, `test`.
For well rounded features and/or well scoped issues, the topic can appear instead of the category (like [SDK] for an issue that addresses the creation of a PlatformIO library).
The bug/feature nature is carried by the GitHub labels, not by the title category.
Examples:

- Bug: `[driver/I2C] Critical undefined behavior in [somewhere], when [condition]`
  (bracketed parts are placeholders to replace — the example itself is artificial, don't copy it verbatim).
  For findings coming from a static review, embed the stable finding ID, e.g.
  `[driver/I2C] Unbounded OOB write in i2c_read with opcode + length=1 (I2C-C2)`.
- Feature: `[Filters] Add a monotonic hysteresis window filter on discrete data`
  (component-scoped feature example: `[driver/PTC] Peripheral Touch Controller (capacitive touch, ATmega328PB only)`).

Issues raised from a static review (see `Docs/analysis/`) must reference the finding's
stable ID (e.g. `I2C-C2`) in the title or body, so the issue traces back to the report.

The description should embed:
* **Context**: a few lines on where this item is relevant, how it was discovered, and how it links to other topics/issues.
* **Description**: the full body of the issue. A "feature" issue showcases the new functionality or improvement; a "bug" issue describes the bug's behavior and why that behavior is not desirable (sometimes self-explanatory, sometimes worth detailing).
* **Severity** (bugs coming from a review): CRITICAL / MAJOR / MINOR, per the review's severity legend.
* **Sources**: datasheet/errata sections (see the Hard references section below) and `file:line` references in the repo.

# Hard references

This whole project relies on an exact match and implementation of hardware registers abstractions.
Any contributor (and specifically AI agents) need to produce code that is 100% compliant with the hardware specifications of the AVR cores used.
See the following documents (this list is not exhaustive and further datasheets, documentation and errata might be further researched):
* [Microchip Atmega328PB datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/40001906C.pdf)
* [Microchip ATtiny88 datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-9157-Automotive-Microcontrollers-ATtiny88_Datasheet.pdf)
* [Microchip ATmega48A/PA/88/PA/168A/PA/328/P errata document](https://ww1.microchip.com/downloads/en/DeviceDoc/ATmega48APA88APA168APA328P-SiliConErrataClarif-DS80000855A.pdf)

Remember: Datasheets are the only golden source of truth when working with hardware. When writing code that talks to hardware peripherals and register, **ALWAYS** look up the hardware specifications (registers, errata documents if available, etc.)

Whenever applicable, reference sections of datasheets and documents as source (relevant in source code, comments, headers, github issues, project tracking, etc.).