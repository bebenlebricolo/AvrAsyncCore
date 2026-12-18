#ifndef IO_STUB_PINMAPPING_HEADER
#define IO_STUB_PINMAPPING_HEADER

#ifdef __cplusplus
extern "C"
{
#endif

#include "config.h"

// Host-test pin mapping: pin numbers are plain literals and registers are the
// stubbed ones from config.h, so that no <avr/*> header is included under
// UNIT_TESTING (avr-libc headers shadow the host ones and break the ABI)

// Fake fans
#define PIN_FAN_RIGHT_PORT_REG      (get_stubbed_registers()->st_portb.st_port_reg)
#define PIN_FAN_RIGHT_DDR_REG       (get_stubbed_registers()->st_portb.st_ddr_reg)
#define PIN_FAN_RIGHT_PIN_NUMBER    0
#define PIN_FAN_RIGHT_PIN           (get_stubbed_registers()->st_portb.st_pin_reg)

#define PIN_FAN_LEFT_PORT_REG       (get_stubbed_registers()->st_portb.st_port_reg)
#define PIN_FAN_LEFT_DDR_REG        (get_stubbed_registers()->st_portb.st_ddr_reg)
#define PIN_FAN_LEFT_PIN_NUMBER     1
#define PIN_FAN_LEFT_PIN            (get_stubbed_registers()->st_portb.st_pin_reg)

// Fake switch
#define PIN_POWER_SWITCH_PORT_REG   (get_stubbed_registers()->st_portc.st_port_reg)
#define PIN_POWER_SWITCH_DDR_REG    (get_stubbed_registers()->st_portc.st_ddr_reg)
#define PIN_POWER_SWITCH_PIN_NUMBER 3
#define PIN_POWER_SWITCH_PIN        (get_stubbed_registers()->st_portc.st_pin_reg)

// Fake mosfets high and low sides
#define PIN_MOSFET_HIGH_SIDE_PORT_REG   (get_stubbed_registers()->st_portd.st_port_reg)
#define PIN_MOSFET_HIGH_SIDE_DDR_REG    (get_stubbed_registers()->st_portd.st_ddr_reg)
#define PIN_MOSFET_HIGH_SIDE_PIN_NUMBER 1
#define PIN_MOSFET_HIGH_SIDE_PIN        (get_stubbed_registers()->st_portd.st_pin_reg)

#define PIN_MOSFET_LOW_SIDE_PORT_REG    (get_stubbed_registers()->st_portd.st_port_reg)
#define PIN_MOSFET_LOW_SIDE_DDR_REG     (get_stubbed_registers()->st_portd.st_ddr_reg)
#define PIN_MOSFET_LOW_SIDE_PIN_NUMBER  5
#define PIN_MOSFET_LOW_SIDE_PIN         (get_stubbed_registers()->st_portd.st_pin_reg)

#ifdef __cplusplus
}
#endif

#endif /* IO_STUB_PINMAPPING_HEADER */
