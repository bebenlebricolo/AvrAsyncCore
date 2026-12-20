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
    EXPECT_FALSE(def.wait_for_txc);
}

TEST_F(UartTestFixture, DefaultConfigRejectsNullPointer)
{
    EXPECT_EQ(uart_get_default_config(nullptr), UART_ERROR_NULL_POINTER);
}

TEST_F(UartTestFixture, PositionalConfigInitializerPreservesHandleLayout)
{
    const uart_config_t positional = {
        9600UL,
        UART_CHAR_SIZE_8_BIT,
        UART_PARITY_NONE,
        UART_STOP_BITS_1,
        false,
        false,
        handle
    };

    EXPECT_EQ(positional.handle.UCSRA, handle.UCSRA);
    EXPECT_EQ(positional.handle.UDR, handle.UDR);
    EXPECT_FALSE(positional.wait_for_txc);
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

TEST_F(UartTestFixture, BaudrateComputationRejectsOverflowingInputs)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    EXPECT_EQ(uart_set_baudrate(INSTANCE_0, 0x10000000UL), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_set_baudrate(INSTANCE_0, 0xFFFFFFFFUL), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_set_baudrate(INSTANCE_0, 1UL), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].config.baudrate, 9600UL);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ubrrl_reg, 103U);

    /* Highest normal-speed baud with raw = 1, hence UBRR = 0 */
    EXPECT_EQ(uart_set_baudrate(INSTANCE_0, 1000000UL), UART_ERROR_OK);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ubrrh_reg, 0U);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ubrrl_reg, 0U);
}

TEST_F(UartTestFixture, DoubleSpeedRejectsUnrepresentableBaudWithoutWrites)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    ASSERT_EQ(uart_set_baudrate(INSTANCE_0, 300UL), UART_ERROR_OK);
    ASSERT_EQ(uart_register_stub[INSTANCE_0].ubrrh_reg, 0x0DU);
    ASSERT_EQ(uart_register_stub[INSTANCE_0].ubrrl_reg, 0x04U);

    EXPECT_EQ(uart_set_double_speed(INSTANCE_0, true), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ucsra_reg & U2X_MSK, 0U);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ubrrh_reg, 0x0DU);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ubrrl_reg, 0x04U);
    EXPECT_FALSE(uart_internal_state[INSTANCE_0].config.double_speed);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].config.baudrate, 300UL);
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

TEST_F(UartTestFixture, GetBaudrateUsesFullTwelveBitUbrr)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    uart_register_stub[INSTANCE_0].ubrrh_reg = 0x0AU;
    uart_register_stub[INSTANCE_0].ubrrl_reg = 0xBCU;

    uint32_t baud = 0U;
    ASSERT_EQ(uart_get_baudrate(INSTANCE_0, &baud), UART_ERROR_OK);
    /* UBRR = 0xABC = 2748 : 16 MHz / (16 * 2749) = 363 bps.
     * The flat stub cannot model TEMP; AVR disassembly checks the read order. */
    EXPECT_EQ(baud, 363UL);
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

TEST_F(UartTestFixture, FrameFormat8E2IsWrittenAndReadBack)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    ASSERT_EQ(uart_set_character_size(INSTANCE_0, UART_CHAR_SIZE_8_BIT), UART_ERROR_OK);
    ASSERT_EQ(uart_set_parity(INSTANCE_0, UART_PARITY_EVEN), UART_ERROR_OK);
    ASSERT_EQ(uart_set_stop_bits(INSTANCE_0, UART_STOP_BITS_2), UART_ERROR_OK);

    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    /* async (UMSEL=00) | UCSZ[1:0]=11 | UPM=10 | USBS=1 -> 0x2E, UCSZ2 clear for 8-bit */
    EXPECT_EQ(regs.ucsrc_reg, 0x2EU);
    EXPECT_EQ(regs.ucsrb_reg & UCSZ2_MSK, 0U);

    uart_char_size_t char_size = UART_CHAR_SIZE_5_BIT;
    uart_parity_t parity = UART_PARITY_NONE;
    uart_stop_bits_t stop_bits = UART_STOP_BITS_1;
    ASSERT_EQ(uart_get_character_size(INSTANCE_0, &char_size), UART_ERROR_OK);
    ASSERT_EQ(uart_get_parity(INSTANCE_0, &parity), UART_ERROR_OK);
    ASSERT_EQ(uart_get_stop_bits(INSTANCE_0, &stop_bits), UART_ERROR_OK);
    EXPECT_EQ(char_size, UART_CHAR_SIZE_8_BIT);
    EXPECT_EQ(parity, UART_PARITY_EVEN);
    EXPECT_EQ(stop_bits, UART_STOP_BITS_2);
}

TEST_F(UartTestFixture, UnsupportedFrameConfigsAreRejectedWithoutWrites)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];

    EXPECT_EQ(uart_set_character_size(INSTANCE_0, UART_CHAR_SIZE_9_BIT), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_set_character_size(INSTANCE_0, static_cast<uart_char_size_t>(0xFFU)), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_set_parity(INSTANCE_0, static_cast<uart_parity_t>(0xFFU)), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_set_stop_bits(INSTANCE_0, static_cast<uart_stop_bits_t>(0xFFU)), UART_ERROR_INVALID_CONFIG);

    uart_config_t unsupported = config;
    unsupported.char_size = UART_CHAR_SIZE_9_BIT;
    EXPECT_EQ(uart_reconfigure(INSTANCE_0, &unsupported), UART_ERROR_INVALID_CONFIG);

    EXPECT_EQ(regs.ucsrc_reg, 0x06U);
    EXPECT_EQ(regs.ucsrb_reg, RXEN_MSK | TXEN_MSK);
    EXPECT_EQ(regs.ucsra_reg, 0U);
    EXPECT_EQ(regs.ubrrl_reg, 103U);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].config.char_size, UART_CHAR_SIZE_8_BIT);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].config.parity, UART_PARITY_NONE);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].config.stop_bits, UART_STOP_BITS_1);

    uart_handle_t handle_1 = {};
    uart_register_stub_init_handle(INSTANCE_1, &handle_1);
    unsupported.handle = handle_1;
    EXPECT_EQ(uart_init(INSTANCE_1, &unsupported), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_internal_state[INSTANCE_1].state, UART_STATE_NOT_INITIALISED);
    EXPECT_EQ(uart_register_stub[INSTANCE_1].ucsrc_reg, 0U);
    EXPECT_EQ(uart_register_stub[INSTANCE_1].ucsrb_reg, 0U);
    EXPECT_EQ(uart_register_stub[INSTANCE_1].ucsra_reg, 0U);
    EXPECT_EQ(uart_register_stub[INSTANCE_1].ubrrl_reg, 0U);
}

TEST_F(UartTestFixture, InvalidBaudDoesNotPartiallyReconfigure)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    uart_config_t reconfigured = config;
    reconfigured.baudrate = 0UL;
    EXPECT_EQ(uart_reconfigure(INSTANCE_0, &reconfigured), UART_ERROR_INVALID_CONFIG);

    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    EXPECT_EQ(regs.ucsrc_reg, 0x06U);
    EXPECT_EQ(regs.ucsrb_reg, RXEN_MSK | TXEN_MSK);
    EXPECT_EQ(regs.ucsra_reg, 0U);
    EXPECT_EQ(regs.ubrrl_reg, 103U);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].config.baudrate, 9600UL);
}

TEST_F(UartTestFixture, InterruptModeEnablesRxInterruptOnly)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    ASSERT_EQ(uart_set_interrupt_mode(INSTANCE_0, true), UART_ERROR_OK);

    const uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    /* RXCIE is set ; UDRIE is managed dynamically by the TX state machine and stays off while idle */
    EXPECT_EQ(regs.ucsrb_reg & RXCIE_MSK, RXCIE_MSK);
    EXPECT_EQ(regs.ucsrb_reg & (UDRIE_MSK | TXCIE_MSK), 0U);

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

TEST_F(UartTestFixture, HandleReplacementRequiresDeinit)
{
    config.interrupt_enabled = true;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    uart_handle_t handle_1 = {};
    uart_register_stub_init_handle(INSTANCE_1, &handle_1);
    EXPECT_EQ(uart_set_handle(INSTANCE_0, &handle_1), UART_ERROR_ALREADY_INITIALISED);

    uart_config_t cross_handle = config;
    cross_handle.handle = handle_1;
    EXPECT_EQ(uart_reconfigure(INSTANCE_0, &cross_handle), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].config.handle.UCSRA, handle.UCSRA);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ucsrb_reg & RXCIE_MSK, RXCIE_MSK);

    ASSERT_EQ(uart_deinit(INSTANCE_0), UART_ERROR_OK);
    ASSERT_EQ(uart_set_handle(INSTANCE_0, &handle_1), UART_ERROR_OK);
    config.handle = handle_1;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ucsrb_reg, 0U);
    EXPECT_EQ(uart_register_stub[INSTANCE_1].ucsrb_reg, RXEN_MSK | TXEN_MSK | RXCIE_MSK);
}

TEST_F(UartTestFixture, DeinitRequiresInit)
{
    uart_handle_t handle_1 = {};
    uart_register_stub_init_handle(INSTANCE_1, &handle_1);
    ASSERT_EQ(uart_set_handle(INSTANCE_1, &handle_1), UART_ERROR_OK);

    EXPECT_EQ(uart_deinit(INSTANCE_1), UART_ERROR_NOT_INITIALISED);
    EXPECT_EQ(uart_register_stub[INSTANCE_1].ucsrb_reg, 0U);
}

TEST_F(UartTestFixture, InterruptModeGetterUsesConfiguredMode)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    ASSERT_EQ(uart_set_interrupt_mode(INSTANCE_0, true), UART_ERROR_OK);
    uart_register_stub[INSTANCE_0].ucsrb_reg &= (uint8_t)~RXCIE_MSK;

    bool use_interrupts = false;
    ASSERT_EQ(uart_get_interrupt_mode(INSTANCE_0, &use_interrupts), UART_ERROR_OK);
    EXPECT_TRUE(use_interrupts);

    ASSERT_EQ(uart_set_interrupt_mode(INSTANCE_0, false), UART_ERROR_OK);
    uart_register_stub[INSTANCE_0].ucsrb_reg |= RXCIE_MSK;
    ASSERT_EQ(uart_get_interrupt_mode(INSTANCE_0, &use_interrupts), UART_ERROR_OK);
    EXPECT_FALSE(use_interrupts);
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

/* #############################################################################################
   ######################################## Transfer tests #####################################
   ############################################################################################# */

static int g_tx_callback_count = 0;
static void test_tx_complete_callback(void) { g_tx_callback_count++; }

class UartTransferTestFixture : public UartTestFixture
{
protected:
    void SetUp() override
    {
        UartTestFixture::SetUp();
        g_tx_callback_count = 0;
        config.wait_for_txc = true;
        ASSERT_EQ(uart_set_tx_complete_callback(INSTANCE_0, test_tx_complete_callback), UART_ERROR_OK);
    }

    /* Simulate the hardware : data register empty and ready for the next byte */
    static void stub_set_udre(const uint8_t id) { uart_register_stub[id].ucsra_reg |= UDRE_MSK; }
    /* Simulate the hardware : the complete frame has been shifted out */
    static void stub_set_txc(const uint8_t id) { uart_register_stub[id].ucsra_reg |= TXC_MSK; }
    /* Simulate the hardware : one frame received (RXC set, reading UDR clears it on real HW) */
    static void stub_push_rx_byte(const uint8_t id, const uint8_t byte, const uint8_t error_bits)
    {
        uart_register_stub[id].ucsra_reg |= RXC_MSK | error_bits;
        uart_register_stub[id].udr_reg = byte;
    }
    static void stub_clear_rxc(const uint8_t id) { uart_register_stub[id].ucsra_reg &= (uint8_t)~RXC_MSK; }
};

TEST_F(UartTransferTestFixture, TxPollingWriteDrainsBufferAndFiresCallback)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    stub_set_udre(INSTANCE_0);

    const uint8_t payload[] = { 'H', 'i' };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 2U), UART_ERROR_OK);

    /* First byte is kicked immediately since UDRE was already set */
    EXPECT_EQ(uart_register_stub[INSTANCE_0].udr_reg, 'H');
    uart_state_t state = UART_STATE_READY;
    ASSERT_EQ(uart_get_state(INSTANCE_0, &state), UART_ERROR_OK);
    EXPECT_EQ(state, UART_STATE_TX_BUSY);
    bool busy = false;
    ASSERT_EQ(uart_is_tx_busy(INSTANCE_0, &busy), UART_ERROR_OK);
    EXPECT_TRUE(busy);

    /* Polling pushes the last byte but remains busy until TXC */
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].udr_reg, 'i');
    ASSERT_EQ(uart_get_state(INSTANCE_0, &state), UART_ERROR_OK);
    EXPECT_EQ(state, UART_STATE_TX_BUSY);
    EXPECT_EQ(g_tx_callback_count, 0);
    EXPECT_FALSE(uart_internal_state[INSTANCE_0].tx_complete_pending);

    /* TXC marks the complete frame shifted out; the next process completes and pumps the callback */
    stub_set_txc(INSTANCE_0);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    ASSERT_EQ(uart_get_state(INSTANCE_0, &state), UART_ERROR_OK);
    EXPECT_EQ(state, UART_STATE_READY);
    EXPECT_EQ(g_tx_callback_count, 1);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ucsra_reg & TXC_MSK, 0U);

    /* No new completion : callback is not fired again */
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(g_tx_callback_count, 1);
}

TEST_F(UartTransferTestFixture, TxPollingIgnoresMidTransferTxcLatch)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    stub_set_udre(INSTANCE_0);

    const uint8_t payload[] = { 'H', 'i' };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 2U), UART_ERROR_OK);
    ASSERT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 1U);

    /* A previous frame completes while the second byte is still pending. */
    stub_set_txc(INSTANCE_0);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].udr_reg, 'i');
    EXPECT_EQ(uart_internal_state[INSTANCE_0].state, UART_STATE_TX_BUSY);
    EXPECT_EQ(g_tx_callback_count, 0);
    EXPECT_FALSE(uart_internal_state[INSTANCE_0].tx_complete_pending);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ucsra_reg & TXC_MSK, 0U);

    /* Only the final frame completion may finish the transfer. */
    stub_set_txc(INSTANCE_0);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].state, UART_STATE_READY);
    EXPECT_EQ(g_tx_callback_count, 1);
}

TEST_F(UartTransferTestFixture, TxWriteIsBusyWhileTransferOngoing)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    /* UDRE not set : nothing is kicked, transfer stays pending */
    const uint8_t payload[] = { 'A' };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_OK);
    EXPECT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_BUSY);

    /* Once UDRE is set, polling drains the pending byte but TXC is still required */
    stub_set_udre(INSTANCE_0);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].udr_reg, 'A');
    EXPECT_EQ(g_tx_callback_count, 0);
    EXPECT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_BUSY);

    stub_set_txc(INSTANCE_0);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(g_tx_callback_count, 1);
    EXPECT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_OK);
}

TEST_F(UartTransferTestFixture, TxWriteGuards)
{
    const uint8_t payload[] = { 'A' };
    EXPECT_EQ(uart_write(INVALID_ID, payload, 1U), UART_ERROR_DEVICE_NOT_FOUND);
    EXPECT_EQ(uart_write(INSTANCE_1, payload, 1U), UART_ERROR_NOT_INITIALISED); /* instance 1 not initialised */

    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    EXPECT_EQ(uart_write(INSTANCE_0, nullptr, 1U), UART_ERROR_NULL_POINTER);
    EXPECT_EQ(uart_write(INSTANCE_0, payload, 0U), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_write(INSTANCE_0, payload, UART_TX_BUFFER_SIZE + 1U), UART_ERROR_INVALID_CONFIG);
    EXPECT_EQ(uart_write(INSTANCE_0, payload, UART_TX_BUFFER_SIZE), UART_ERROR_OK); /* max size accepted */
}

TEST_F(UartTransferTestFixture, ConfigurationChangesDuringTxAreRejected)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    const uint8_t payload[] = { 'A' };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_OK);

    uart_config_t reconfigured = config;
    reconfigured.baudrate = 19200UL;
    EXPECT_EQ(uart_set_handle(INSTANCE_0, &handle), UART_ERROR_BUSY);
    EXPECT_EQ(uart_set_baudrate(INSTANCE_0, 19200UL), UART_ERROR_BUSY);
    EXPECT_EQ(uart_set_character_size(INSTANCE_0, UART_CHAR_SIZE_8_BIT), UART_ERROR_BUSY);
    EXPECT_EQ(uart_set_parity(INSTANCE_0, UART_PARITY_NONE), UART_ERROR_BUSY);
    EXPECT_EQ(uart_set_stop_bits(INSTANCE_0, UART_STOP_BITS_1), UART_ERROR_BUSY);
    EXPECT_EQ(uart_set_double_speed(INSTANCE_0, true), UART_ERROR_BUSY);
    EXPECT_EQ(uart_set_interrupt_mode(INSTANCE_0, true), UART_ERROR_BUSY);
    EXPECT_EQ(uart_reconfigure(INSTANCE_0, &reconfigured), UART_ERROR_BUSY);

    EXPECT_EQ(uart_internal_state[INSTANCE_0].state, UART_STATE_TX_BUSY);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 1U);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].config.baudrate, 9600UL);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ubrrl_reg, 103U);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ucsrb_reg, RXEN_MSK | TXEN_MSK);

    /* Deinit is the explicit cancellation path and leaves no pending callback. */
    ASSERT_EQ(uart_deinit(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].state, UART_STATE_NOT_INITIALISED);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 0U);
    EXPECT_FALSE(uart_internal_state[INSTANCE_0].tx_complete_pending);
}

TEST_F(UartTransferTestFixture, ReconfigureAfterTxCompletionIsAccepted)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    const uint8_t payload[] = { 'A' };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_OK);

    uart_config_t reconfigured = config;
    reconfigured.baudrate = 19200UL;
    EXPECT_EQ(uart_reconfigure(INSTANCE_0, &reconfigured), UART_ERROR_BUSY);

    stub_set_udre(INSTANCE_0);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(uart_reconfigure(INSTANCE_0, &reconfigured), UART_ERROR_BUSY);

    stub_set_txc(INSTANCE_0);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    ASSERT_EQ(uart_reconfigure(INSTANCE_0, &reconfigured), UART_ERROR_OK);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ubrrl_reg, 51U);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].state, UART_STATE_READY);
}

TEST_F(UartTransferTestFixture, InterruptModeChangeDuringTxIsRejected)
{
    config.interrupt_enabled = true;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    stub_set_udre(INSTANCE_0);

    const uint8_t payload[] = { 'A' };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_OK);
    EXPECT_EQ(uart_set_interrupt_mode(INSTANCE_0, false), UART_ERROR_BUSY);
    EXPECT_TRUE(uart_internal_state[INSTANCE_0].config.interrupt_enabled);

    uart_isr_udre_handler(INSTANCE_0);
    EXPECT_EQ(uart_set_interrupt_mode(INSTANCE_0, false), UART_ERROR_BUSY);

    stub_set_txc(INSTANCE_0);
    uart_isr_tx_handler(INSTANCE_0);
    ASSERT_EQ(uart_set_interrupt_mode(INSTANCE_0, false), UART_ERROR_OK);
    EXPECT_FALSE(uart_internal_state[INSTANCE_0].config.interrupt_enabled);
}

TEST_F(UartTransferTestFixture, TxLegacyCompletionDoesNotRequireTxc)
{
    config.wait_for_txc = false;
    config.interrupt_enabled = true;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    stub_set_udre(INSTANCE_0);

    const uint8_t payload[] = { 'A' };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_OK);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ucsrb_reg & TXCIE_MSK, 0U);

    uart_isr_udre_handler(INSTANCE_0);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].state, UART_STATE_READY);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ucsrb_reg & TXCIE_MSK, 0U);
    EXPECT_TRUE(uart_internal_state[INSTANCE_0].tx_complete_pending);
    EXPECT_EQ(g_tx_callback_count, 0);

    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(g_tx_callback_count, 1);
}

TEST_F(UartTransferTestFixture, TxLegacyPollingCompletionDoesNotRequireTxc)
{
    config.wait_for_txc = false;
    config.interrupt_enabled = false;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    stub_set_udre(INSTANCE_0);

    const uint8_t payload[] = { 'A' };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_OK);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].state, UART_STATE_READY);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].ucsrb_reg & TXCIE_MSK, 0U);
    EXPECT_TRUE(uart_internal_state[INSTANCE_0].tx_complete_pending);
    EXPECT_EQ(g_tx_callback_count, 0);

    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(g_tx_callback_count, 1);
}

TEST_F(UartTransferTestFixture, TxUdreInterruptDrainsBuffer)
{
    config.interrupt_enabled = true;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    uart_register_stub_t & regs = uart_register_stub[INSTANCE_0];
    EXPECT_EQ(regs.ucsrb_reg & RXCIE_MSK, RXCIE_MSK);
    EXPECT_EQ(regs.ucsrb_reg & UDRIE_MSK, 0U); /* UDRIE off while idle */

    stub_set_udre(INSTANCE_0);
    const uint8_t payload[] = { 0x01U, 0x02U };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 2U), UART_ERROR_OK);
    EXPECT_EQ(regs.ucsrb_reg & UDRIE_MSK, UDRIE_MSK);   /* enabled while transmitting */
    EXPECT_EQ(regs.udr_reg, 0U);                       /* no main-context kick after re-arm */
    EXPECT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 2U);

    /* UDRE ISR with UDRE cleared : nothing happens */
    regs.ucsra_reg &= (uint8_t)~UDRE_MSK;
    uart_isr_udre_handler(INSTANCE_0);
    EXPECT_EQ(regs.udr_reg, 0U);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 2U);

    /* Each ISR drains exactly one byte : no main-context double advance */
    stub_set_udre(INSTANCE_0);
    uart_isr_udre_handler(INSTANCE_0);
    EXPECT_EQ(regs.udr_reg, 0x01U);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 1U);
    EXPECT_EQ(regs.ucsrb_reg & UDRIE_MSK, UDRIE_MSK);
    EXPECT_EQ(g_tx_callback_count, 0);

    /* A stale mid-transfer TXC must be cleared by the last UDR load. */
    stub_set_txc(INSTANCE_0);
    stub_set_udre(INSTANCE_0);
    uart_isr_udre_handler(INSTANCE_0);
    EXPECT_EQ(regs.udr_reg, 0x02U);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 0U);
    EXPECT_EQ(regs.ucsra_reg & TXC_MSK, 0U);
    EXPECT_EQ(regs.ucsrb_reg & UDRIE_MSK, 0U);
    EXPECT_EQ(regs.ucsrb_reg & TXCIE_MSK, TXCIE_MSK);
    EXPECT_EQ(g_tx_callback_count, 0);
    EXPECT_FALSE(uart_internal_state[INSTANCE_0].tx_complete_pending);

    bool busy = false;
    ASSERT_EQ(uart_is_tx_busy(INSTANCE_0, &busy), UART_ERROR_OK);
    EXPECT_TRUE(busy);

    /* TXC completes the frame, then uart_process pumps the deferred callback */
    stub_set_txc(INSTANCE_0);
    uart_isr_tx_handler(INSTANCE_0);
    EXPECT_EQ(regs.ucsrb_reg & TXCIE_MSK, 0U);
    EXPECT_EQ(regs.ucsra_reg & TXC_MSK, 0U);
    EXPECT_TRUE(uart_internal_state[INSTANCE_0].tx_complete_pending);
    EXPECT_EQ(g_tx_callback_count, 0);
    ASSERT_EQ(uart_is_tx_busy(INSTANCE_0, &busy), UART_ERROR_OK);
    EXPECT_FALSE(busy);

    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(g_tx_callback_count, 1);
    EXPECT_FALSE(uart_internal_state[INSTANCE_0].tx_complete_pending);
}

static uart_error_t g_chained_write_result = UART_ERROR_OK;

static void test_tx_chaining_callback(void)
{
    g_tx_callback_count++;
    if (g_tx_callback_count == 1)
    {
        const uint8_t payload[] = { 'A', 'B' };
        g_chained_write_result = uart_write(0U, payload, 2U);
    }
}

TEST_F(UartTransferTestFixture, TxCallbackCanChainWriteFromProcess)
{
    config.interrupt_enabled = true;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    ASSERT_EQ(uart_set_tx_complete_callback(INSTANCE_0, test_tx_chaining_callback), UART_ERROR_OK);
    g_chained_write_result = UART_ERROR_OK;
    stub_set_udre(INSTANCE_0);

    const uint8_t first_payload[] = { 'X' };
    ASSERT_EQ(uart_write(INSTANCE_0, first_payload, 1U), UART_ERROR_OK);
    uart_isr_udre_handler(INSTANCE_0);
    EXPECT_EQ(g_tx_callback_count, 0);
    stub_set_txc(INSTANCE_0);
    uart_isr_tx_handler(INSTANCE_0);

    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(g_tx_callback_count, 1);
    EXPECT_EQ(g_chained_write_result, UART_ERROR_OK);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].state, UART_STATE_TX_BUSY);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 2U);

    stub_set_udre(INSTANCE_0);
    uart_isr_udre_handler(INSTANCE_0);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].udr_reg, 'A');
    EXPECT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 1U);

    stub_set_udre(INSTANCE_0);
    uart_isr_udre_handler(INSTANCE_0);
    EXPECT_EQ(uart_register_stub[INSTANCE_0].udr_reg, 'B');
    EXPECT_EQ(uart_internal_state[INSTANCE_0].tx_buffer.count, 0U);
    EXPECT_EQ(g_tx_callback_count, 1);
    stub_set_txc(INSTANCE_0);
    uart_isr_tx_handler(INSTANCE_0);

    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(g_tx_callback_count, 2);
    EXPECT_EQ(uart_internal_state[INSTANCE_0].state, UART_STATE_READY);
}

TEST_F(UartTransferTestFixture, TxCompletionNotificationsCoalesceBeforeProcess)
{
    config.interrupt_enabled = true;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    stub_set_udre(INSTANCE_0);

    const uint8_t payload[] = { 'A' };
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_OK);
    uart_isr_udre_handler(INSTANCE_0);
    stub_set_txc(INSTANCE_0);
    uart_isr_tx_handler(INSTANCE_0);
    ASSERT_EQ(uart_write(INSTANCE_0, payload, 1U), UART_ERROR_OK);
    uart_isr_udre_handler(INSTANCE_0);
    stub_set_txc(INSTANCE_0);
    uart_isr_tx_handler(INSTANCE_0);

    EXPECT_TRUE(uart_internal_state[INSTANCE_0].tx_complete_pending);
    EXPECT_EQ(g_tx_callback_count, 0);

    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(g_tx_callback_count, 1);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    EXPECT_EQ(g_tx_callback_count, 1);
}

TEST_F(UartTransferTestFixture, RxIsrHandlerFillsRingAndLatchesErrorFlags)
{
    config.interrupt_enabled = true;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    stub_push_rx_byte(INSTANCE_0, 'x', FE_MSK);
    uart_isr_rx_handler(INSTANCE_0);
    stub_clear_rxc(INSTANCE_0); /* on real hardware, reading UDR clears RXC */

    uint16_t available = 0U;
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, 1U);

    uart_rx_error_flags_t flags = {};
    ASSERT_EQ(uart_get_rx_error_flags(INSTANCE_0, &flags), UART_ERROR_OK);
    EXPECT_TRUE(flags.frame_error);
    EXPECT_FALSE(flags.data_overrun);
    EXPECT_FALSE(flags.parity_error);

    uint8_t byte = 0U;
    ASSERT_EQ(uart_read_byte(INSTANCE_0, &byte), UART_ERROR_OK);
    EXPECT_EQ(byte, 'x');
    EXPECT_EQ(uart_read_byte(INSTANCE_0, &byte), UART_ERROR_NO_DATA);
    EXPECT_EQ(uart_get_rx_error_flags(INSTANCE_0, &flags), UART_ERROR_NO_DATA);
}

TEST_F(UartTransferTestFixture, RxPollingProcessFillsRingInOrder)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK); /* polling mode by default */

    stub_push_rx_byte(INSTANCE_0, 'h', 0U);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    stub_clear_rxc(INSTANCE_0);
    stub_push_rx_byte(INSTANCE_0, 'i', UPE_MSK);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    stub_clear_rxc(INSTANCE_0);

    uint16_t available = 0U;
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, 2U);

    uint8_t buffer[2] = {0U, 0U};
    uint16_t read_count = 0U;
    ASSERT_EQ(uart_read(INSTANCE_0, buffer, 2U, &read_count), UART_ERROR_OK);
    EXPECT_EQ(read_count, 2U);
    EXPECT_EQ(buffer[0], 'h');
    EXPECT_EQ(buffer[1], 'i');

    /* error flags of the oldest remaining byte (none left here) */
    uart_rx_error_flags_t flags = {};
    EXPECT_EQ(uart_get_rx_error_flags(INSTANCE_0, &flags), UART_ERROR_NO_DATA);
}

TEST_F(UartTransferTestFixture, RxRingOverflowDropsByteAndWrapsAround)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    for (uint16_t i = 0U; i < UART_RX_BUFFER_SIZE; i++)
    {
        stub_push_rx_byte(INSTANCE_0, (uint8_t)i, 0U);
        uart_isr_rx_handler(INSTANCE_0);
        stub_clear_rxc(INSTANCE_0);
    }
    uint16_t available = 0U;
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, UART_RX_BUFFER_SIZE);

    /* one more byte : ring full, byte dropped, overflow flagged */
    stub_push_rx_byte(INSTANCE_0, 0xFFU, 0U);
    uart_isr_rx_handler(INSTANCE_0);
    stub_clear_rxc(INSTANCE_0);
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, UART_RX_BUFFER_SIZE);
    bool overflowed = false;
    EXPECT_EQ(uart_get_rx_overflow(INSTANCE_0, &overflowed), UART_ERROR_BUFFER_FULL);
    EXPECT_TRUE(overflowed);

    /* all bytes come out in order despite the head wrap-around */
    for (uint16_t i = 0U; i < UART_RX_BUFFER_SIZE; i++)
    {
        uint8_t byte = 0U;
        ASSERT_EQ(uart_read_byte(INSTANCE_0, &byte), UART_ERROR_OK);
        EXPECT_EQ(byte, (uint8_t)i);
    }

    ASSERT_EQ(uart_flush_rx(INSTANCE_0), UART_ERROR_OK);
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, 0U);
    EXPECT_EQ(uart_get_rx_overflow(INSTANCE_0, &overflowed), UART_ERROR_OK);
    EXPECT_FALSE(overflowed);
}

TEST_F(UartTransferTestFixture, RxReadHonoursMaxLength)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    for (uint8_t i = 0U; i < 3U; i++)
    {
        stub_push_rx_byte(INSTANCE_0, (uint8_t)('a' + i), 0U);
        ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
        stub_clear_rxc(INSTANCE_0);
    }

    uint8_t buffer[4] = {0U};
    uint16_t read_count = 0U;
    ASSERT_EQ(uart_read(INSTANCE_0, buffer, 2U, &read_count), UART_ERROR_OK);
    EXPECT_EQ(read_count, 2U);
    EXPECT_EQ(buffer[0], 'a');
    EXPECT_EQ(buffer[1], 'b');

    uint8_t byte = 0U;
    ASSERT_EQ(uart_read_byte(INSTANCE_0, &byte), UART_ERROR_OK);
    EXPECT_EQ(byte, 'c');
}

TEST_F(UartTransferTestFixture, RxReadZeroMaxLengthReturnsZero)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    stub_push_rx_byte(INSTANCE_0, 'x', 0U);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    stub_clear_rxc(INSTANCE_0);

    uint8_t buffer[1] = { 0xAAU };
    uint16_t read_count = 99U;
    EXPECT_EQ(uart_read(INSTANCE_0, buffer, 0U, &read_count), UART_ERROR_OK);
    EXPECT_EQ(read_count, 0U);
    EXPECT_EQ(buffer[0], 0xAAU);

    uint16_t available = 0U;
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, 1U);

    uint8_t byte = 0U;
    ASSERT_EQ(uart_read_byte(INSTANCE_0, &byte), UART_ERROR_OK);
    EXPECT_EQ(byte, 'x');
}

TEST_F(UartTransferTestFixture, RxFlushResetsWrapStateForNextByte)
{
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    for (uint8_t i = 0U; i < 3U; i++)
    {
        stub_push_rx_byte(INSTANCE_0, (uint8_t)('a' + i), 0U);
        ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
        stub_clear_rxc(INSTANCE_0);
    }

    ASSERT_EQ(uart_flush_rx(INSTANCE_0), UART_ERROR_OK);
    stub_push_rx_byte(INSTANCE_0, 0x42U, 0U);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK);
    stub_clear_rxc(INSTANCE_0);

    uint16_t available = 0U;
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, 1U);

    uint8_t byte = 0U;
    ASSERT_EQ(uart_read_byte(INSTANCE_0, &byte), UART_ERROR_OK);
    EXPECT_EQ(byte, 0x42U);
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, 0U);
}

TEST_F(UartTransferTestFixture, RxOverflowGetterGuards)
{
    bool overflowed = true;
    EXPECT_EQ(uart_get_rx_overflow(INVALID_ID, &overflowed), UART_ERROR_DEVICE_NOT_FOUND);
    EXPECT_EQ(uart_get_rx_overflow(INSTANCE_1, &overflowed), UART_ERROR_NOT_INITIALISED);

    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);
    EXPECT_EQ(uart_get_rx_overflow(INSTANCE_0, nullptr), UART_ERROR_NULL_POINTER);
    EXPECT_EQ(uart_get_rx_overflow(INSTANCE_0, &overflowed), UART_ERROR_OK);
    EXPECT_FALSE(overflowed);
}

TEST_F(UartTransferTestFixture, TransferStatusGuardsRequireInit)
{
    uint16_t count = 0U;
    uart_rx_error_flags_t flags = {};
    bool busy = false;

    EXPECT_EQ(uart_flush_rx(INSTANCE_1), UART_ERROR_NOT_INITIALISED);
    EXPECT_EQ(uart_rx_available(INSTANCE_1, &count), UART_ERROR_NOT_INITIALISED);
    EXPECT_EQ(uart_get_rx_error_flags(INSTANCE_1, &flags), UART_ERROR_NOT_INITIALISED);
    EXPECT_EQ(uart_is_tx_busy(INSTANCE_1, &busy), UART_ERROR_NOT_INITIALISED);
    EXPECT_EQ(uart_is_tx_busy(INSTANCE_0, nullptr), UART_ERROR_NULL_POINTER);
}

TEST_F(UartTransferTestFixture, TxCallbackMayBeRegisteredBeforeInit)
{
    ASSERT_EQ(uart_set_tx_complete_callback(INSTANCE_1, test_tx_complete_callback), UART_ERROR_OK);
    EXPECT_EQ(uart_internal_state[INSTANCE_1].tx_complete_callback, test_tx_complete_callback);
}

TEST_F(UartTransferTestFixture, ProcessAndReadGuards)
{
    const uint8_t payload[] = { 'A' };
    uint8_t byte = 0U;
    uint8_t buffer[1] = {0U};
    uint16_t count = 0U;

    EXPECT_EQ(uart_process(INVALID_ID), UART_ERROR_DEVICE_NOT_FOUND);
    EXPECT_EQ(uart_process(INSTANCE_1), UART_ERROR_NOT_INITIALISED); /* instance 1 not initialised */
    EXPECT_EQ(uart_read(INSTANCE_1, buffer, 1U, &count), UART_ERROR_NOT_INITIALISED);
    EXPECT_EQ(uart_read_byte(INSTANCE_1, &byte), UART_ERROR_NOT_INITIALISED);
    EXPECT_EQ(uart_write(INSTANCE_1, payload, 1U), UART_ERROR_NOT_INITIALISED);
    EXPECT_EQ(uart_is_tx_busy(INSTANCE_0, nullptr), UART_ERROR_NULL_POINTER);
    EXPECT_EQ(uart_rx_available(INVALID_ID, &count), UART_ERROR_DEVICE_NOT_FOUND);
}

TEST_F(UartTransferTestFixture, ProcessDoesNotAdvanceRxInInterruptMode)
{
    config.interrupt_enabled = true;
    ASSERT_EQ(uart_init(INSTANCE_0, &config), UART_ERROR_OK);

    stub_push_rx_byte(INSTANCE_0, 'z', 0U);
    ASSERT_EQ(uart_process(INSTANCE_0), UART_ERROR_OK); /* no-op : RXC left for the ISR */
    uint16_t available = 1U;
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, 0U);

    uart_isr_rx_handler(INSTANCE_0); /* the ISR does the job */
    ASSERT_EQ(uart_rx_available(INSTANCE_0, &available), UART_ERROR_OK);
    EXPECT_EQ(available, 1U);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
