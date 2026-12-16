# Post-mortem: avr-libc headers shadowing host headers in test builds, and forced MCU macros

Date: 2026-12-16
Component: `Drivers/Uart` host tests (`UNIT_TESTING` builds)
Related: root `CMakeLists.txt`, `Tests/CMakeLists.txt`

## TL;DR

1. Adding `-I/usr/avr/include` (`AVR_INCLUDES`) to a **host** test target makes avr-libc's
   `<stdint.h>` shadow the host one. avr-libc defines `uint32_t` as `unsigned long`, which is
   **8 bytes on x86-64** (it is 4 bytes on AVR). C driver objects and C++ test objects then
   disagree on the layout of any shared struct containing `uint32_t` -> silent ABI break.
   Rule: **never add `AVR_INCLUDES` to host test targets**; under `UNIT_TESTING`, drivers must
   not include `<avr/*>` headers at all (register stubs provide the bit definitions instead).
2. The root `CMakeLists.txt` used to force `-D__AVR_ATmega328P__` even when
   `AVR_MCU=atmega328pb`. avr-gcc already defines the real macro (`__AVR_ATmega328PB__`) from
   `-mmcu`, so the forced one was both redundant and wrong: `#ifdef __AVR_ATmega328P__` would
   be true on 328PB builds. Fixed: no MCU macro is forced anymore.

## Symptom

The first `Drivers/Uart` GoogleTest suite failed with a struct field appearing shifted:

```
EXPECT_EQ(def.char_size, UART_CHAR_SIZE_8_BIT);
  def.char_size        Which is: 0
  UART_CHAR_SIZE_8_BIT Which is: 3
EXPECT_EQ(def.parity, UART_PARITY_NONE);
  def.parity        Which is: 3     <- char_size value read in parity's slot
  UART_PARITY_NONE  Which is: 0
```

while `sizeof(uart_config_t)` and every `offsetof()` were **identical** on the C and C++ sides
(72 bytes, `char_size` at offset 4 in both). A raw byte dump of the struct filled by the C
driver showed `9600` stored as an 8-byte little-endian value (`80 25 00 00 00 00 00 00`) and
`3` at byte offset 8 instead of 4.

## Root cause

The host test build compiled the driver C file with:

```
C_INCLUDES = -I.../Drivers/Uart/inc -I.../private_inc -I.../Stub -I.../Tests -I/usr/avr/include
```

For `#include <stdint.h>`, GCC searches `-I` directories **before** the system directories,
so `/usr/avr/include/stdint.h` (avr-libc) won over the host `/usr/include/stdint.h`.
avr-libc's `stdint.h` contains:

```c
typedef unsigned long int uint32_t;   /* 4 bytes on AVR, 8 bytes on x86-64 LP64 ! */
```

The C++ test translation units were compiled **without** `-I/usr/avr/include`, so they used the
host `stdint.h` where `uint32_t` is `unsigned int` (4 bytes). Result: in the C driver object,
`uart_config_t.baudrate` occupied 8 bytes (confirmed by `objdump`: `movq $0x2580,(%rax)`),
pushing `char_size` to offset 8; in the C++ test object it was at offset 4.

## Fix

- `Drivers/Uart/Tests/CMakeLists.txt` deliberately does **not** add `${AVR_INCLUDES}` to the
  `uart_driver` target (with an explanatory comment). This is safe because under
  `UNIT_TESTING`, `uart_reg.h` does not include `<avr/io.h>` and provides the register bit
  definitions itself.
- General rule added to `AGENTS.md` (Host testing section): host test targets must never
  include the AVR sysroot headers; `UNIT_TESTING` builds must be self-contained w.r.t. avr-libc.

## Second issue found while investigating: forced MCU macro

Root `CMakeLists.txt` had:

```cmake
set(AVR_MCU atmega328pb)
set(AVR_MCU_HEADER_DEFINITION __AVR_ATmega328P__)   # wrong: does not match AVR_MCU
add_compile_definitions(F_CPU=... ${AVR_MCU_HEADER_DEFINITION})
```

avr-gcc defines `__AVR_ATmega328PB__` by itself from `-mmcu=atmega328pb`. Forcing
`__AVR_ATmega328P__` on top meant both macros were defined on a 328PB build, so any future
`#ifdef __AVR_ATmega328P__` would misfire. Fixed in root `CMakeLists.txt`: no MCU macro is
defined manually anymore; a warning is emitted if `AVR_MCU_HEADER_DEFINITION` is still set by
a parent project. Rule added to `AGENTS.md`: driver code must rely on the compiler-provided
`__AVR_<MCU>__` macro (from `-mmcu`), never on a manually forced one.

## Lessons / rules going forward

- Host (`UNIT_TESTING`) builds and firmware builds must not share include paths that pull in
  avr-libc headers. Keep `AVR_INCLUDES` for the AVR tree only.
- If a host test ever needs a symbol normally coming from `<avr/io.h>`, the register stub
  headers must provide it under `#ifdef UNIT_TESTING` (pattern already used by `adc_reg.h`).
- When debugging "impossible" struct layout mismatches between C and C++ TUs in this project,
  check `sizeof(uint32_t)` on both sides first (`-I/usr/avr/include` is the prime suspect).
- Never hardcode `__AVR_*__` macros in CMake; `-mmcu` is the single source of truth.
