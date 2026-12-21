cmake_minimum_required(VERSION 3.20)

project(i2c_tests)
enable_testing()

######### Compile tested modules as individual libraries #########

### adc_stack library ###
add_library(i2c_driver STATIC
    ../src/i2c.c
)
target_include_directories(i2c_driver PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Stub
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../Utils/inc
    ${AVR_INCLUDES}
)

target_compile_definitions(i2c_driver PRIVATE
    -DUNIT_TESTING
)

########## I2C driver tests ##########

add_executable(i2c_driver_tests
    i2c_driver_tests.cpp
    Stub/i2c_register_stub.c
    Stub/twi_hardware_stub.c
    Stub/I2cBusSimulator.cpp
    Stub/i2c_fake_device.c
    Stub/i2c_fake_slave_application_data.c
)

target_compile_definitions(i2c_driver_tests PRIVATE
    -DUNIT_TESTING
)

if(UNIX)
    target_compile_options(i2c_driver_tests PRIVATE
        -fstack-protector-strong
    )
endif()

target_include_directories(i2c_driver_tests PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Stub
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/Utils/inc
)

target_include_directories(i2c_driver_tests SYSTEM PUBLIC
    ${GTEST_INCLUDE_DIRS}
)

if(WIN32)
    target_link_libraries(i2c_driver_tests i2c_driver memutils ${GTEST_LIBRARIES})
else()
    target_link_libraries(i2c_driver_tests i2c_driver memutils ${GTEST_LIBRARIES} pthread)
endif()

set_target_properties(i2c_driver_tests
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/Drivers/I2c
)

########## I2C multi-instance tests ##########

add_library(i2c_multi_instance_driver STATIC
    ../src/i2c.c
)
target_include_directories(i2c_multi_instance_driver PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/multi_instance
    ${CMAKE_CURRENT_SOURCE_DIR}/../inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Stub
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../Utils/inc
)
target_compile_definitions(i2c_multi_instance_driver PRIVATE
    -DUNIT_TESTING
)

add_executable(i2c_multi_instance_tests
    multi_instance/i2c_multi_instance_tests.cpp
    Stub/i2c_register_stub.c
)
target_compile_definitions(i2c_multi_instance_tests PRIVATE
    -DUNIT_TESTING
)

if(UNIX)
    target_compile_options(i2c_multi_instance_tests PRIVATE
        -fstack-protector-strong
    )
endif()

target_include_directories(i2c_multi_instance_tests PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/multi_instance
    ${CMAKE_CURRENT_SOURCE_DIR}/../inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Stub
    ${CMAKE_SOURCE_DIR}/Utils/inc
)
target_include_directories(i2c_multi_instance_tests SYSTEM PUBLIC
    ${GTEST_INCLUDE_DIRS}
)

if(WIN32)
    target_link_libraries(i2c_multi_instance_tests i2c_multi_instance_driver memutils ${GTEST_LIBRARIES})
else()
    target_link_libraries(i2c_multi_instance_tests i2c_multi_instance_driver memutils ${GTEST_LIBRARIES} pthread)
endif()

set_target_properties(i2c_multi_instance_tests
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/Drivers/I2c
)
