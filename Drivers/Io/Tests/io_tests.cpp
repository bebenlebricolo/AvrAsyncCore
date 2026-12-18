/*

------------------
@<FreeMyCode>
FreeMyCode version : 1.0 RC alpha
    Author : bebenlebricolo
    License :
        name : GPLv3
        url : https://www.gnu.org/licenses/quick-guide-gplv3.html
    Date : 12/02/2021
    Project : AvrAsyncCore
    Description : The Avr Async Core provides a complete Hardware Abstraction Layer (HAL), in pure C, supporting cooperative multitasking patterns.
<FreeMyCode>@
------------------

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

#include <gtest/gtest.h>
#include "io.h"
#include "config.h"

class IoDriverTests : public ::testing::Test
{
public :
    void SetUp() override
    {
    }

    void TearDown() override
    {
        (void) io_deinit();
        memset(get_stubbed_registers(), 0, sizeof(stubbed_registers_t));
    }
};

TEST_F(IoDriverTests, test_init)
{
    io_error_t err = io_init();
    ASSERT_EQ(IO_ERROR_OK, err);
    auto stubs = get_stubbed_registers();
    ASSERT_EQ(stubs->st_mcucr, 0);

    ASSERT_EQ(stubs->st_porta.st_ddr_reg, 0);
    ASSERT_EQ(stubs->st_porta.st_pin_reg, 0);
    ASSERT_EQ(stubs->st_porta.st_port_reg, 0);

    ASSERT_EQ(stubs->st_portb.st_port_reg, 0x02);
    ASSERT_EQ(stubs->st_portb.st_pin_reg, 0);
    ASSERT_EQ(stubs->st_portb.st_ddr_reg, 0x3);

    ASSERT_EQ(stubs->st_portc.st_port_reg, 0);
    ASSERT_EQ(stubs->st_portc.st_pin_reg, 0);
    ASSERT_EQ(stubs->st_portc.st_ddr_reg, 0);

    ASSERT_EQ(stubs->st_portd.st_port_reg, (uint8_t)(1 << 5U));
    ASSERT_EQ(stubs->st_portd.st_pin_reg, 0);
    ASSERT_EQ(stubs->st_portd.st_ddr_reg, 1 << 5U | 1 << 1U);

    ASSERT_TRUE(io_is_initialised());
}

TEST_F(IoDriverTests, test_deinit)
{
    io_error_t err = io_init();
    ASSERT_EQ(IO_ERROR_OK, err);
    ASSERT_TRUE(io_is_initialised());

    err = io_deinit();
    ASSERT_EQ(IO_ERROR_OK, err);
    ASSERT_FALSE(io_is_initialised());

    // Register-level effect of deinit: all pins back to high impedance inputs,
    // pull-ups globally disabled (PUD set)
    auto stubs = get_stubbed_registers();
    ASSERT_EQ(stubs->st_portb.st_ddr_reg, 0);
    ASSERT_EQ(stubs->st_portd.st_ddr_reg, 0);
    ASSERT_EQ(stubs->st_mcucr, 0x10);
}

TEST_F(IoDriverTests, test_deinit_requires_init)
{
    ASSERT_EQ(IO_ERROR_NOT_INITIALISED, io_deinit());
    ASSERT_FALSE(io_is_initialised());

    ASSERT_EQ(IO_ERROR_OK, io_init());
    ASSERT_EQ(IO_ERROR_OK, io_deinit());
    ASSERT_FALSE(io_is_initialised());
}

TEST_F(IoDriverTests, test_read)
{
    io_state_t state = IO_STATE_UNDEFINED;
    io_error_t err = IO_ERROR_OK;
    err = io_read(PIN_POWER_SWITCH, &state);
    ASSERT_EQ(IO_ERROR_NOT_INITIALISED, err);

    err = io_init();
    ASSERT_EQ(IO_ERROR_OK, err);
    auto stubs = get_stubbed_registers();
    stubs->st_portc.st_pin_reg |= 0xF0;

    // Check out of range detection
    err = io_read(IO_MAX_PINS, &state);
    ASSERT_EQ(IO_ERROR_INDEX_OUT_OF_RANGE, err);

    err = io_read(PIN_POWER_SWITCH, &state);
    ASSERT_EQ(state, IO_STATE_LOW);
    ASSERT_EQ(IO_ERROR_OK, err);

    stubs->st_portc.st_pin_reg |= (1 << 3U);
    err = io_read(PIN_POWER_SWITCH, &state);
    ASSERT_EQ(state, IO_STATE_HIGH);
    ASSERT_EQ(IO_ERROR_OK, err);

    stubs->st_portc.st_pin_reg &= ~(1 << 3U);
    err = io_read(PIN_POWER_SWITCH, &state);
    ASSERT_EQ(state, IO_STATE_LOW);
    ASSERT_EQ(IO_ERROR_OK, err);
}

TEST_F(IoDriverTests, test_write)
{
    io_error_t err = IO_ERROR_OK;
    err = io_write(PIN_POWER_SWITCH, IO_STATE_HIGH);
    ASSERT_EQ(IO_ERROR_NOT_INITIALISED, err);

    err = io_init();
    ASSERT_EQ(IO_ERROR_OK, err);
    auto stubs = get_stubbed_registers();
    ASSERT_EQ(stubs->st_portb.st_port_reg, 0x2);

    io_write(PIN_FAN_RIGHT, IO_STATE_HIGH);
    ASSERT_EQ(stubs->st_portb.st_port_reg, 0x3);

    io_write(PIN_FAN_LEFT, IO_STATE_LOW);
    ASSERT_EQ(stubs->st_portb.st_port_reg, 0x1);

    ASSERT_EQ(stubs->st_portd.st_port_reg, 1 << 5U);
    io_write(PIN_MOSFET_LOW_SIDE, IO_STATE_LOW);
    ASSERT_EQ(stubs->st_portd.st_port_reg, 0x0);

    io_write(PIN_MOSFET_HIGH_SIDE, IO_STATE_HIGH);
    ASSERT_EQ(stubs->st_portd.st_port_reg, 0x2);

    io_write(PIN_MOSFET_LOW_SIDE, IO_STATE_HIGH);
    ASSERT_EQ(stubs->st_portd.st_port_reg, 1 << 1U | 1 << 5U);

    io_write(PIN_MOSFET_HIGH_SIDE, IO_STATE_LOW);
    ASSERT_EQ(stubs->st_portd.st_port_reg, 1 << 5U);

    io_write(PIN_MOSFET_HIGH_SIDE, IO_STATE_HIGH);
    ASSERT_EQ(stubs->st_portd.st_port_reg, 1 << 1U | 1 << 5U);
}


TEST_F(IoDriverTests, test_init_with_pull_up_clears_pud)
{
    // Reconfigure the power switch pin (PINC3) as a pull-up input for this test
    io_pins_lut[PIN_POWER_SWITCH].direction = IO_IN_PULL_UP;

    io_error_t err = io_init();
    ASSERT_EQ(IO_ERROR_OK, err);
    auto stubs = get_stubbed_registers();
    // PUD (MCUCR.4) disables all pull-ups when set: it must be cleared here
    ASSERT_EQ(stubs->st_mcucr, 0);
    // Pull-up configuration = DDRx bit cleared + PORTx bit set
    ASSERT_EQ(stubs->st_portc.st_ddr_reg, 0);
    ASSERT_EQ(stubs->st_portc.st_port_reg, (uint8_t)(1 << 3U));

    err = io_deinit();
    ASSERT_EQ(IO_ERROR_OK, err);
    // Deinit must set PUD to globally disable pull-ups (0x10 = PUD bit)
    ASSERT_EQ(stubs->st_mcucr, 0x10);

    // Restore the original configuration for the other tests
    io_pins_lut[PIN_POWER_SWITCH].direction = IO_IN_TRISTATE;
}

TEST_F(IoDriverTests, test_read_null_pointer)
{
    // NULL output pointer must be rejected even before initialisation
    ASSERT_EQ(IO_ERROR_NULL_POINTER, io_read(PIN_POWER_SWITCH, NULL));

    ASSERT_EQ(IO_ERROR_OK, io_init());
    ASSERT_EQ(IO_ERROR_NULL_POINTER, io_read(PIN_POWER_SWITCH, NULL));
}

TEST_F(IoDriverTests, test_init_rejects_invalid_port)
{
    // An out-of-range port would index past port_lut[] in the driver
    io_pins_lut[PIN_POWER_SWITCH].port = (io_port_t)IO_PORT_COUNT;

    ASSERT_EQ(IO_ERROR_CONFIG, io_init());
    ASSERT_FALSE(io_is_initialised());

    // Restore the original configuration for the other tests
    io_pins_lut[PIN_POWER_SWITCH].port = IO_PORT_C;
}

TEST_F(IoDriverTests, test_init_rejects_invalid_pin)
{
    // A pin >= 8 would be an undefined shift in the driver
    io_pins_lut[PIN_POWER_SWITCH].pin = 8U;

    ASSERT_EQ(IO_ERROR_CONFIG, io_init());
    ASSERT_FALSE(io_is_initialised());

    // Restore the original configuration for the other tests (PINC3)
    io_pins_lut[PIN_POWER_SWITCH].pin = 3U;
}

TEST_F(IoDriverTests, test_read_write_reject_invalid_lut_entry)
{
    ASSERT_EQ(IO_ERROR_OK, io_init());

    // Corrupt the LUT after init: read/write must refuse it defensively
    io_pins_lut[PIN_POWER_SWITCH].port = (io_port_t)7U;
    io_state_t state = IO_STATE_UNDEFINED;
    ASSERT_EQ(IO_ERROR_CONFIG, io_read(PIN_POWER_SWITCH, &state));
    ASSERT_EQ(IO_ERROR_CONFIG, io_write(PIN_POWER_SWITCH, IO_STATE_HIGH));

    // Restore the original configuration for the other tests
    io_pins_lut[PIN_POWER_SWITCH].port = IO_PORT_C;
}

TEST_F(IoDriverTests, test_init_deinit_skip_unpopulated_lut_entries)
{
    auto stubs = get_stubbed_registers();
    // Preset port A registers to observe whether the driver touches them
    stubs->st_porta.st_ddr_reg = 0xFF;
    stubs->st_porta.st_port_reg = 0xFF;

    // Leave one LUT entry unpopulated (all-zero, as after static initialization);
    // an all-zero entry maps to port A pin 0
    io_t saved = io_pins_lut[PIN_POWER_SWITCH];
    memset(&io_pins_lut[PIN_POWER_SWITCH], 0, sizeof(io_t));

    ASSERT_EQ(IO_ERROR_OK, io_init());
    // Port A must be left untouched by init
    ASSERT_EQ(stubs->st_porta.st_ddr_reg, 0xFF);
    ASSERT_EQ(stubs->st_porta.st_port_reg, 0xFF);

    ASSERT_EQ(IO_ERROR_OK, io_deinit());
    // ... and by deinit as well
    ASSERT_EQ(stubs->st_porta.st_ddr_reg, 0xFF);
    ASSERT_EQ(stubs->st_porta.st_port_reg, 0xFF);

    // Restore the original configuration for the other tests
    io_pins_lut[PIN_POWER_SWITCH] = saved;
}

TEST_F(IoDriverTests, test_init_output_undefined_state_leaves_level_untouched)
{
    auto stubs = get_stubbed_registers();
    // Preset the mosfet high side pin (PIND1) level high
    stubs->st_portd.st_port_reg = (uint8_t)(1 << 1U);

    // Configure it as an output with an undefined state
    io_t saved = io_pins_lut[PIN_MOSFET_HIGH_SIDE];
    io_pins_lut[PIN_MOSFET_HIGH_SIDE].state = IO_STATE_UNDEFINED;

    ASSERT_EQ(IO_ERROR_OK, io_init());
    // DDR bit set (pin is an output) but PORT bit left untouched;
    // the low side mosfet (PIND5, HIGH) is still driven high
    ASSERT_EQ(stubs->st_portd.st_ddr_reg, (uint8_t)(1 << 5U | 1 << 1U));
    ASSERT_EQ(stubs->st_portd.st_port_reg, (uint8_t)(1 << 5U | 1 << 1U));

    // Restore the original configuration for the other tests
    io_pins_lut[PIN_MOSFET_HIGH_SIDE] = saved;
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}