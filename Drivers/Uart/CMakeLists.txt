cmake_minimum_required(VERSION 3.20)

# Stop here as we need an extra config.h file in order to build this driver
# This file provides symbols for the driver to work properly
if(NOT DEFINED CONFIG_FILE_DIR)
    message(FATAL_ERROR " -- No config file directory was provided to UART driver, please provide the \"CONFIG_FILE_DIR\" variable")
endif()

add_library(uart_driver STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/uart.c
)

target_include_directories(uart_driver PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/private_inc
    ${CONFIG_FILE_DIR}
    ${AVR_INCLUDES}
)
