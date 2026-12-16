cmake_minimum_required(VERSION 3.20)

project(uart_tests)
enable_testing()

######### Compile tested module as individual library #########

add_library(uart_driver STATIC
    ../src/uart.c
)
# Note : AVR_INCLUDES is deliberately NOT added here. Under UNIT_TESTING the driver does not
# include <avr/io.h>, and adding /usr/avr/include would shadow the host <stdint.h> with avr-libc's
# (where uint32_t is unsigned long = 8 bytes on x86-64), breaking ABI with the C++ test code.
target_include_directories(uart_driver PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../inc
    ${CMAKE_CURRENT_SOURCE_DIR}/../private_inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Stub
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(uart_driver PRIVATE
    -DUNIT_TESTING
    -DF_CPU=16000000UL
)

########## UART driver tests ##########

add_executable(uart_driver_tests
    uart_driver_tests.cpp
    Stub/uart_register_stub.c
)

target_compile_definitions(uart_driver_tests PRIVATE
    -DUNIT_TESTING
    -DF_CPU=16000000UL
)

if(UNIX)
    target_compile_options(uart_driver_tests PRIVATE
        -fstack-protector-strong
    )
endif()

target_include_directories(uart_driver_tests PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../inc
    ${CMAKE_CURRENT_SOURCE_DIR}/../private_inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Stub
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/Utils/inc
)

target_include_directories(uart_driver_tests SYSTEM PUBLIC
    ${GTEST_INCLUDE_DIRS}
)

if(WIN32)
    target_link_libraries(uart_driver_tests uart_driver ${GTEST_LIBRARIES})
else()
    target_link_libraries(uart_driver_tests uart_driver ${GTEST_LIBRARIES} pthread)
endif()

set_target_properties(uart_driver_tests
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/Drivers/Uart
)
