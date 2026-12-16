# Build & test — working methods

AvrAsyncCore uses **two separate CMake build trees** that are never mixed:

| Tree | Location | Compiler | Purpose |
|---|---|---|---|
| Firmware (cross) | `build/` at repo root | `avr-gcc` / avr-libc (`Toolchain/avr8-gcc-toolchain.cmake`) | Build all drivers, modules, ExampleApp for AVR (default: ATmega328PB @ 16 MHz) |
| Host tests | `Tests/build/` | host compiler (x86-64 / ARM64) | Build and run the GoogleTest unit-test suite with register stubs |

## 1. Build the firmware (AVR cross-compilation)

```sh
cmake -B build -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build --parallel
```

On Linux, if the AVR sysroot is not auto-detected:

```sh
export AVR_FIND_ROOT_PATH=/usr/avr   # or /usr/lib/avr, depending on the distro
```

Outputs: `.elf` / `.hex` firmware plus `avr-size` reports.

## 2. Build and run the host unit tests

```sh
cmake -S Tests -B Tests/build -DCMAKE_BUILD_TYPE=Debug
cmake --build Tests/build --parallel
cd Tests && ./run_all_tests.sh
```

Notes:

- `Tests/CMakeLists.txt` expects AVR headers at `/usr/avr/include` on UNIX. On
  distros where avr-libc installs to `/usr/lib/avr/include` (e.g. Ubuntu), either:
  `sudo ln -s /usr/lib/avr/include /usr/avr/include`, or pass the path explicitly on
  platforms that support it (`-DAVR_INCLUDES=...` on Windows).
- Test binaries land in `Tests/build/bin/<Component>/`. Once built there, VSCode
  (CMake Tools) discovers them and can run them individually.
- The CI (`.github/workflows/ci.yml`) runs exactly these steps, exports GoogleTest
  JUnit XML to `Tests/build/test-results/`, prints a summary table in the workflow
  summary, and archives the results as an artifact (30-day retention).

## 3. Building the tests from the repo root (proposal)

To avoid switching directories, custom targets can be added to the root
`CMakeLists.txt` (the AVR toolchain is not propagated to the child CMake process,
so the tests still build with the host compiler):

```cmake
add_custom_target(host_tests
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_SOURCE_DIR}/Tests
                              -B ${CMAKE_CURRENT_SOURCE_DIR}/Tests/build
                              -DCMAKE_BUILD_TYPE=Debug
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_CURRENT_SOURCE_DIR}/Tests/build --parallel
)

add_custom_target(run_tests
    COMMAND ${CMAKE_COMMAND} -E chdir ${CMAKE_CURRENT_SOURCE_DIR}/Tests ./run_all_tests.sh
    DEPENDS host_tests
)
```

Then, from the repo root:

```sh
cmake --build build --target host_tests   # build tests into Tests/build
cmake --build build --target run_tests    # build + run tests
```

## 4. CI reference

The canonical, always-up-to-date sequence is the GitHub Actions workflow in
`.github/workflows/ci.yml` (jobs `host-tests` and `avr-cross-build`, triggered on
push/PR to `main`).
