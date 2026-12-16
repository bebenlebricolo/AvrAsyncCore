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

#include "gtest/gtest.h"
#include "uart.h"
#include "uart_private.h"
#include "uart_register_stub.h"

/* Tests run with F_CPU = 16 MHz (see Tests/CMakeLists.txt compile definitions) */

class UartTestFixture : public ::testing::Test
{
public:
    static constexpr uint8_t INSTANCE_0 = 0U;
    static constexpr uint8_t INSTANCE_1 = 1U;
    static constexpr uint8_t INVALID_ID = UART_DEVICES_COUNT;

    uart_config_t config;
    uart_handle_t handle;

protected:
    void SetUp() override
    {
        uart_driver_reset_memory();
        for (uint8_t i = 0U; i < UART_DEVICES_COUNT; i++)
        {
            uart_register_stub_erase(i);
        }
        /* by default, tests target USART0 (instance 0) */
        uart_register_stub_init_handle(INSTANCE_0, &handle);
        ASSERT_EQ(uart_get_default_config(&config), UART_ERROR_OK);
        config.handle = handle;
    }
};

TEST_F(UartTestFixture, DefaultConfigIs9600_8N1_NormalSpeed_Polling)
{
    uart_config_t def;
    ASSERT_EQ(uart_get_default_config(&def), UART_ERROR_OK);
    EXPECT_EQ(def.baudrate, 9600UL);
    EXPECT_EQ(def.char_size, UART_CHAR_SIZE_8_BIT);
    EXPECT_EQ(def.parity, UART_PARITY_NONE);
    EXPECT_EQ(def.stop_bits, UART_STOP_BITS_1);
    EXPECT_FALSE(def.double_speed);
    EXPECT_FALSE(def.interrupt_enabled);
}

TEST_F(UartTestFixture, DefaultConfigRejectsNullPointer)
{
    EXPECT_EQ(uart_get_default_config(nullptr), UART_ERROR_NULL_POINTER);
}

TEST_F(UartTestFixture, SetHandleGuards)
{
    EXPECT_EQ(uart_set_handle(INSTANCE_0, &handle), UART_ERROR_OK);
    EXPECT_EQ(uart_set_handle(INSTANCE_0, nullptr), UART_ERROR_NULL_POINTER);
    EXPECT_EQ(uart_set_handle(INVALID_ID, &handle), UART_ERROR_DEVICE_NOT_FOUND);

    uart_handle_t zeroed = {};
    EXPECT_EQ(uart_set_handle(INSTANCE_0, &zeroed), UART_ERROR_NULL_HANDLE);
}

TEST_F(UartTestFixture, GetHandleRoundTripsWhatWasSet)
{
    ASSERT_EQ(uart_set_handle(INSTANCE_1, &handle), UART_ERROR_OK);

    uart_handle_t out = {};
    EXPECT_EQ(uart_get_handle(INSTANCE_1, &out), UART_ERROR_OK);
    EXPECT_EQ(out.UCSRA, handle.UCSRA);
    EXPECT_EQ(out.UCSRB, handle.UCSRB);
    EXPECT_EQ(out.UCSRC, handle.UCSRC);
    EXPECT_EQ(out.UBRRH, handle.UBRRH);
    EXPECT_EQ(out.UBRRL, handle.UBRRL);
    EXPECT_EQ(out.UDR, handle.UDR);

    EXPECT_EQ(uart_get_handle(INSTANCE_1, nullptr), UART_ERROR_NULL_POINTER);
    EXPECT_EQ(uart_get_handle(INVALID_ID, &out), UART_ERROR_DEVICE_NOT_FOUND);
}

TEST_F(UartTestFixture, Init9600_8N1_WritesExpectedRegisters)
{
    /* 16 MHz, normal speed : UBRR = 16000000 / (16 * 9600) - 1 = 103 */
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    EXPECT_EQ(regs.ubrrh_reg, 0U);
    EXPECT_EQ(regs.ubrrl_reg, 103U);
    EXPECT_EQ(regs.ucsrc_reg, 0x06U);                       /* async, 8 data bits, no parity, 1 stop */
    EXPECT_EQ(regs.ucsrb_reg, RXEN_MSK | TXEN_MSK);          /* RX + TX enabled, no interrupt        */
    EXPECT_EQ(regs.ucsra_reg, 0U);                          /* U2X off                             */

    uart_state_t state = UART_STATE_NOT_INITIALISED;
    ASSERT_EQ(uart_get_state(INSTANCE_0, &state), UART_ERROR_OK);
    EXPECT_EQ(state, UART_STATE_READY);
}

TEST_F(UartTestFixture, InitTwiceIsRejected)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    EXPECT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_ALREADY_INITIALISED);
}

TEST_F(UartTestFixture, InitGuards)
{
    EXPECT_EQ(uart_init(INVALID_ID, &config), UART_ERROR_DEVICE_NOT_FOUND);
    EXPECT_EQ(uart_init(INSTANCE_0, nullptr), UART_ERROR_NULL_POINTER);

    uart_config_t no_handle;
    ASSERT_EQ(uart_get_default_config(&no_handle), UART_ERROR_OK);
    EXPECT_EQ(uart_init(INSTANCE_0, &no_handle), UART_ERROR_NULL_HANDLE);
}

TEST_F(UartTestFixture, BaudrateGuards)
{
    ASSERT_EQ(uart_set_handle(INSTANCE_0, &handle), UART_ERROR_OK);
    EXPECT_EQ(uart_set_baudrate(INSTANCE_0, 0UL), UART_ERROR_INVALID_CONFIG);
    /* higher than what a 12-bit UBRR can generate at 16 MHz in normal mode */
    EXPECT_EQ(uart_set_baudrate(INSTANCE_0, 2000000UL), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_set_baudrate(INVALID_ID, 9600UL), UART_ERROR_DEVICE_NOT_FOUND);
}

TEST_F(UartTestFixture, GetBaudrateRecomputesFromRegisters)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    uint32_t baud = 0U;
    ASSERT_EQ(uart_get_baudrate(INSTANCE_0, &baud), UART_ERROR_OK);
    /* effective baud rate with UBRR = 103 : 16 MHz / (16 * 104) = 9615 bps */
    EXPECT_EQ(baud, 9615UL);

    EXPECT_EQ(uart_get_baudrate(INSTANCE_0, nullptr), UART_ERROR_NULL_POINTER);
    EXPECT_EQ(uart_get_baudrate(INVALID_ID, &baud), UART_ERROR_DEVICE_NOT_FOUND);
}

TEST_F(UartTestFixture, DoubleSpeed115200WritesU2XAndUbrr16)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    ASSERT_EQ(uart_set_double_speed(INSTANCE_0, true), UART_ERROR_OK);
    ASSERT_EQ(uart_set_baudrate(INSTANCE_0, 115200UL), UART_ERROR_OK);

    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    EXPECT_NE(regs.ucsra_reg & U2X_MSK, 0U);
    /* 16 MHz, double speed : UBRR = 16000000 / (8 * 115200) - 1 = 16 */
    EXPECT_EQ(regs.ubrrh_reg, 0U);
    EXPECT_EQ(regs.ubrrl_reg, 16U);

    bool double_speed = false;
    ASSERT_EQ(uart_get_double_speed(INSTANCE_0, &double_speed), UART_ERROR_OK);
    EXPECT_TRUE(double_speed);
}

TEST_F(UartTestFixture, FrameFormat9E2IsWrittenAndReadBack)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    ASSERT_EQ(uart_set_character_size(INSTANCE_0, UART_CHAR_SIZE_9_BIT), UART_ERROR_OK);
    ASSERT_EQ(uart_set_parity(INSTANCE_0, UART_PARITY_EVEN), UART_ERROR_OK);
    ASSERT_EQ(uart_set_stop_bits(INSTANCE_0, UART_STOP_BITS_2), UART_ERROR_OK);

    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    /* async (UMSEL=00) | UCSZ[1:0]=11 | UPM=10 | USBS=1 -> 0x2E, UCSZ2 set in UCSRnB */
    EXPECT_EQ(regs.ucsrc_reg, 0x2EU);
    EXPECT_NE(regs.ucsrb_reg & UCSZ2_MSK, 0U);

    uart_char_size_t char_size = UART_CHAR_SIZE_5_BIT;
    uart_parity_t parity = UART_PARITY_NONE;
    uart_stop_bits_t stop_bits = UART_STOP_BITS_1;
    ASSERT_EQ(uart_get_character_size(INSTANCE_0, &char_size), UART_ERROR_OK);
    ASSERT_EQ(uart_get_parity(INSTANCE_0, &parity), UART_ERROR_OK);
    ASSERT_EQ(uart_get_stop_bits(INSTANCE_0, &stop_bits), UART_ERROR_OK);
    EXPECT_EQ(char_size, UART_CHAR_SIZE_9_BIT);
    EXPECT_EQ(parity, UART_PARITY_EVEN);
    EXPECT_EQ(stop_bits, UART_STOP_BITS_2);
}

TEST_F(UartTestFixture, InterruptModeEnablesRxAndUdreInterrupts)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    ASSERT_EQ(uart_set_interrupt_mode(INSTANCE_0, true), UART_ERROR_OK);

    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    EXPECT_EQ(regs.ucsrb_reg & (RXCIE_MSK | UDRIE_MSK), RXCIE_MSK | UDRIE_MSK);

    bool use_interrupts = false;
    ASSERT_EQ(uart_get_interrupt_mode(INSTANCE_0, &use_interrupts), UART_ERROR_OK);
    EXPECT_TRUE(use_interrupts);

    ASSERT_EQ(uart_set_interrupt_mode(INSTANCE_0, false), UART_ERROR_OK);
    EXPECT_EQ(regs.ucsrb_reg & (RXCIE_MSK | UDRIE_MSK | TXCIE_MSK), 0U);
}

TEST_F(UartTestFixture, ReconfigureAppliesNewConfigOnInitialisedInstance)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    uart_config_t reconfigured = config;
    reconfigured.baudrate = 115200UL;
    reconfigured.double_speed = true;
    reconfigured.parity = UART_PARITY_ODD;
    ASSERT_EQ(uart_reconfigure(INSTANCE_0, &reconfigured), UART_ERROR_OK);

    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    EXPECT_EQ(regs.ubrrl_reg, 16U);                 /* 115200 in double speed mode */
    EXPECT_NE(regs.ucsra_reg & U2X_MSK, 0U);
    EXPECT_EQ(regs.ucsrc_reg & UPM_MSK, UART_PARITY_ODD << UPM0_BIT);
}

TEST_F(UartTestFixture, ReconfigureRequiresInitFirst)
{
    EXPECT_EQ(uart_reconfigure(INSTANCE_0, &config), UART_ERROR_NOT_INITIALISED);
    EXPECT_EQ(uart_reconfigure(INVALID_ID, &config), UART_ERROR_DEVICE_NOT_FOUND);
    EXPECT_EQ(uart_reconfigure(INSTANCE_0, nullptr), UART_ERROR_NULL_POINTER);
}

TEST_F(UartTestFixture, DeinitClearsRegistersAndState)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    ASSERT_EQ(uart_deinit(INSTANCE_0), UART_ERROR_OK);

    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    EXPECT_EQ(regs.ucsrb_reg, 0U);
    EXPECT_EQ(regs.ucsra_reg, 0U);

    uart_state_t state = UART_STATE_READY;
    ASSERT_EQ(uart_get_state(INSTANCE_0, &state), UART_ERROR_OK);
    EXPECT_EQ(state, UART_STATE_NOT_INITIALISED);

    /* instance can be initialised again after a deinit */
    EXPECT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
}

TEST_F(UartTestFixture, BothInstancesAreIndependent)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    uart_config_t config_1 = config;
    uart_handle_t handle_1 = {};
    uart_register_stub_init_handle(INSTANCE_1, &handle_1);
    config_1.handle = handle_1;
    config_1.baudrate = 19200UL;
    ASSERT_EQ(uart_init(INSTANCE_1, &config_1), UART_ERROR_OK);

    /* instance 0 untouched : still 9600 (UBRR = 103), instance 1 : UBRR = 16000000/(16*19200)-1 = 51 */
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ubrrl_reg, 103U);
    EXPECT_EQ(uart_register_stub[INSTANCE_1].ubrrl_reg, 51U);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
