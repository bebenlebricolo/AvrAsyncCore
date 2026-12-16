cmake_minimum_required(VERSION 3.20)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Adc)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Timers/Timer_8_bit)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Timers/Timer_8_bit_async)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Timers/Timer_16_bit)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Timers/Timer_generic)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/I2c)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Uart)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Lcd_screen)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Io)

