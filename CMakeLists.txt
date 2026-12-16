cmake_minimum_required(VERSION 3.20)

# Use AVR GCC toolchain (needs to be added before the project is declared, otherwise CMake does not take it into account)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/Toolchain/avr8-gcc-toolchain.cmake)
endif()


project(AvrAsyncCoreLibs C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_C_STANDARD 17)


# This option, disabled by default, allows CMake to configure subproject and build examples that are located within
# Driver's or Module's "examples" folder.
# The aim behind that is to validate that the examples are well declared and build fine altogether with regular codebase
option(BUILD_EXAMPLES "Will configure example projects as well" OFF )

############################################################################################################################################
############################################# Checking environment is setup correctly ######################################################
############################################################################################################################################

# If we are not in a submodule (this project is used as a standalone project)
# we do not want to set the CONFIG FILE
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    # This variable is needed by some drivers in order to locate the config.h file
    # Provided by the application
    set (CONFIG_FILE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/ExampleApp/inc)
    set(AVR_MCU atmega328pb)
    set(AVR_MCU_SPEED 16000000)

    # Global definitions for avr-gcc
    # Note : the MCU identification macro (e.g. __AVR_ATmega328PB__) is defined by avr-gcc
    # itself from -mmcu. Do NOT force AVR_MCU_HEADER_DEFINITION manually here : hardcoding a
    # wrong one (e.g. __AVR_ATmega328P__ while targeting atmega328pb) would make
    # #ifdef __AVR_ATmega328P__ true on 328PB builds. See Docs/post-mortem/.
    add_compile_definitions(
        F_CPU=${AVR_MCU_SPEED}
    )
    add_compile_options(-mmcu=${AVR_MCU})

endif()

if (NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    message(ERROR " This async core needs to know about toolchain file, please set the CMAKE_TOOLCHAIN_FILE variable to a valid toolchain file !")
    message(STATUS "Some example toolchain files can be found at : https://github.com/bebenlebricolo/CMakeAS7-Toolchains")
endif()

# Check that the config file directory was specified
if (NOT DEFINED CONFIG_FILE_DIR)
    message(ERROR " Some drivers need to know the CONFIG_FILE_DIR variable ! You must use it to point to your config.h file's parent directory !")
endif()

if (NOT DEFINED AVR_MCU)
    message(WARNING " AVR_MCU was not found at this point, drivers need that variable in order to target the right MCU !")
endif()

if (NOT DEFINED AVR_MCU_SPEED)
    message(WARNING " AVR_MCU_SPEED was not found at this point, drivers need that variable in order to handle the right CPU clock speed !")
endif()

# AVR_MCU_HEADER_DEFINITION is intentionally NOT set nor required anymore : avr-gcc defines
# the correct __AVR_<MCU>__ macro automatically from -mmcu. Forcing one manually risks
# defining a macro that does not match the targeted MCU (see Docs/post-mortem/).
if (DEFINED AVR_MCU_HEADER_DEFINITION)
    message(WARNING " AVR_MCU_HEADER_DEFINITION is set but ignored : avr-gcc already defines the real __AVR_<MCU>__ macro from -mmcu. Remove it to avoid MCU-macro mismatches !")
endif()

############################################################################################################################################
###################################################### Configuring all the libs ############################################################
############################################################################################################################################

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Drivers)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Modules)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Utils)

# If we are not in a submodule (this project is used as a standalone project)
# we do not want to set the CONFIG FILE
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ExampleApp)
endif()
