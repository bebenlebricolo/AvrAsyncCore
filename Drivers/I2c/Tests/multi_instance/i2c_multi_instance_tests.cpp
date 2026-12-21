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
#include "i2c.h"
#include "i2c_private.h"
#include "i2c_register_stub.h"

static uint8_t handler_calls[2] = {0U, 0U};

static i2c_slave_handler_error_t slave_handler_0(uint8_t * const byte, const i2c_request_t request)
{
    (void) request;
    handler_calls[0]++;
    *byte = 0xA0U;
    return I2C_SLAVE_HANDLER_ERROR_OK;
}

static i2c_slave_handler_error_t slave_handler_1(uint8_t * const byte, const i2c_request_t request)
{
    (void) request;
    handler_calls[1]++;
    *byte = 0xA1U;
    return I2C_SLAVE_HANDLER_ERROR_OK;
}

class I2cMultiInstanceFixture : public ::testing::Test
{
public:
    i2c_config_t configs[2];

protected:
    void SetUp() override
    {
        i2c_driver_reset_memory();
        handler_calls[0] = 0U;
        handler_calls[1] = 0U;

        for (uint8_t i = 0U; i < I2C_DEVICES_COUNT; i++)
        {
            i2c_register_stub_erase(i);
            i2c_register_stub[i].twsr_reg = I2C_MISC_NO_RELEVANT_STATE;
            ASSERT_EQ(I2C_ERROR_OK, i2c_get_default_config(&configs[i]));
            configs[i].baudrate = 100U;
            configs[i].interrupt_enabled = false;
            configs[i].slave.address = 0x30U + i;
            i2c_register_stub_init_handle(i, &configs[i].handle);
            ASSERT_EQ(I2C_ERROR_OK, i2c_init(i, &configs[i]));
        }
    }

    void TearDown() override
    {
        for (uint8_t i = 0U; i < I2C_DEVICES_COUNT; i++)
        {
            EXPECT_EQ(I2C_ERROR_OK, i2c_deinit(i));
        }
    }
};

TEST_F(I2cMultiInstanceFixture, independent_state_buffers_and_invalid_id)
{
    uint8_t buffers[2][2] = {{1U, 2U}, {3U, 4U}};
    i2c_state_t state = I2C_STATE_DISABLED;

    ASSERT_EQ(I2C_ERROR_OK, i2c_write(0U, 0x23U, buffers[0], 2U, 0U));
    ASSERT_EQ(I2C_ERROR_OK, i2c_write(1U, 0x23U, buffers[1], 2U, 0U));
    ASSERT_TRUE(i2c_is_master_buffer_locked(0U));
    ASSERT_TRUE(i2c_is_master_buffer_locked(1U));

    i2c_register_stub[1].twsr_reg = (i2c_register_stub[1].twsr_reg & ~TWS_MSK) | MAS_TX_ARBITRATION_LOST;
    i2c_register_stub[1].twcr_reg |= TWINT_MSK;
    EXPECT_EQ(I2C_ERROR_ARBITRATION_LOST, i2c_process(1U));

    ASSERT_EQ(I2C_ERROR_OK, i2c_get_state(0U, &state));
    EXPECT_EQ(I2C_STATE_MASTER_TRANSMITTING, state);
    EXPECT_TRUE(i2c_is_master_buffer_locked(0U));
    ASSERT_EQ(I2C_ERROR_OK, i2c_get_state(1U, &state));
    EXPECT_EQ(I2C_STATE_READY, state);
    EXPECT_FALSE(i2c_is_master_buffer_locked(1U));

    EXPECT_EQ(I2C_ERROR_DEVICE_NOT_FOUND, i2c_get_state(I2C_DEVICES_COUNT, &state));
    EXPECT_EQ(I2C_ERROR_DEVICE_NOT_FOUND, i2c_process(I2C_DEVICES_COUNT));
    EXPECT_TRUE(i2c_is_master_buffer_locked(I2C_DEVICES_COUNT));

    ASSERT_EQ(I2C_ERROR_OK, i2c_disable(0U));
}

TEST_F(I2cMultiInstanceFixture, isr_uses_the_handler_of_the_addressed_instance)
{
    ASSERT_EQ(I2C_ERROR_OK, i2c_slave_set_data_handler(0U, slave_handler_0));
    ASSERT_EQ(I2C_ERROR_OK, i2c_slave_set_data_handler(1U, slave_handler_1));
    ASSERT_EQ(I2C_ERROR_OK, i2c_set_interrupt_mode(0U, true));
    ASSERT_EQ(I2C_ERROR_OK, i2c_set_interrupt_mode(1U, true));

    i2c_register_stub[1].twsr_reg = (i2c_register_stub[1].twsr_reg & ~TWS_MSK) | SLA_TX_OWN_ADDR_SLAVE_READ_ACK;
    i2c_register_stub[1].twcr_reg |= TWINT_MSK;
    i2c_twi_isr_handler();

    /* The application handler runs inline in ISR context on the addressed
       instance only; a later main-context process call must not repeat it. */
    EXPECT_EQ(handler_calls[0], 0U);
    EXPECT_EQ(handler_calls[1], 1U);
    EXPECT_EQ(i2c_register_stub[1].twdr_reg, 0xA1U);
    EXPECT_EQ(i2c_register_stub[1].twcr_reg & TWINT_MSK, 0U);
    EXPECT_EQ(i2c_register_stub[1].twcr_reg & TWIE_MSK, TWIE_MSK);
    EXPECT_EQ(i2c_register_stub[0].twcr_reg & TWIE_MSK, TWIE_MSK);

    EXPECT_EQ(I2C_ERROR_OK, i2c_process(1U));
    EXPECT_EQ(handler_calls[0], 0U);
    EXPECT_EQ(handler_calls[1], 1U);
}

TEST_F(I2cMultiInstanceFixture, retry_counters_are_independent)
{
    uint8_t buffers[2][2] = {{1U, 2U}, {3U, 4U}};
    ASSERT_EQ(I2C_ERROR_OK, i2c_write(0U, 0x23U, buffers[0], 2U, 1U));
    ASSERT_EQ(I2C_ERROR_OK, i2c_write(1U, 0x23U, buffers[1], 2U, 1U));

    i2c_register_stub[0].twsr_reg = (i2c_register_stub[0].twsr_reg & ~TWS_MSK) | MAS_TX_SLAVE_WRITE_NACK;
    i2c_register_stub[0].twcr_reg |= TWINT_MSK;
    ASSERT_EQ(I2C_ERROR_OK, i2c_process(0U));
    i2c_register_stub[0].twsr_reg = (i2c_register_stub[0].twsr_reg & ~TWS_MSK) | MAS_TX_REPEATED_START;
    i2c_register_stub[0].twcr_reg |= TWINT_MSK;
    ASSERT_EQ(I2C_ERROR_OK, i2c_process(0U));
    i2c_register_stub[0].twsr_reg = (i2c_register_stub[0].twsr_reg & ~TWS_MSK) | MAS_TX_SLAVE_WRITE_NACK;
    i2c_register_stub[0].twcr_reg |= TWINT_MSK;
    EXPECT_EQ(I2C_ERROR_MAX_RETRIES_HIT, i2c_process(0U));

    /* Instance 1 shall not inherit instance 0's two NACKs. */
    i2c_register_stub[1].twsr_reg = (i2c_register_stub[1].twsr_reg & ~TWS_MSK) | MAS_TX_SLAVE_WRITE_NACK;
    i2c_register_stub[1].twcr_reg |= TWINT_MSK;
    EXPECT_EQ(I2C_ERROR_OK, i2c_process(1U));
    EXPECT_TRUE(i2c_is_master_buffer_locked(1U));

    ASSERT_EQ(I2C_ERROR_OK, i2c_disable(0U));
    ASSERT_EQ(I2C_ERROR_OK, i2c_disable(1U));
}

TEST_F(I2cMultiInstanceFixture, isr_latches_errors_per_instance)
{
    uint8_t buffers[2][2] = {{1U, 2U}, {3U, 4U}};
    ASSERT_EQ(I2C_ERROR_OK, i2c_write(0U, 0x23U, buffers[0], 2U, 0U));
    ASSERT_EQ(I2C_ERROR_OK, i2c_write(1U, 0x23U, buffers[1], 2U, 0U));
    ASSERT_EQ(I2C_ERROR_OK, i2c_set_interrupt_mode(0U, true));
    ASSERT_EQ(I2C_ERROR_OK, i2c_set_interrupt_mode(1U, true));

    i2c_register_stub[0].twsr_reg = (i2c_register_stub[0].twsr_reg & ~TWS_MSK) | I2C_MISC_BUS_ERROR_ILLEGAL_START_STOP;
    i2c_register_stub[0].twcr_reg |= TWINT_MSK;
    i2c_register_stub[1].twsr_reg = (i2c_register_stub[1].twsr_reg & ~TWS_MSK) | MAS_TX_ARBITRATION_LOST;
    i2c_register_stub[1].twcr_reg |= TWINT_MSK;
    i2c_twi_isr_handler();

    EXPECT_EQ(I2C_ERROR_BUS_ERROR_HARDWARE, i2c_process(0U));
    EXPECT_EQ(I2C_ERROR_ARBITRATION_LOST, i2c_process(1U));
    EXPECT_EQ(I2C_ERROR_OK, i2c_process(0U));
    EXPECT_EQ(I2C_ERROR_OK, i2c_process(1U));
    EXPECT_FALSE(i2c_is_master_buffer_locked(0U));
    EXPECT_FALSE(i2c_is_master_buffer_locked(1U));
}

TEST(i2c_multi_instance_tests, reset_memory_clears_all_instances)
{
    i2c_driver_reset_memory();
    i2c_config_t configs[2];
    uint8_t buffers[2][2] = {{1U, 2U}, {3U, 4U}};

    for (uint8_t i = 0U; i < I2C_DEVICES_COUNT; i++)
    {
        i2c_register_stub_erase(i);
        i2c_register_stub[i].twsr_reg = I2C_MISC_NO_RELEVANT_STATE;
        ASSERT_EQ(I2C_ERROR_OK, i2c_get_default_config(&configs[i]));
        i2c_register_stub_init_handle(i, &configs[i].handle);
        ASSERT_EQ(I2C_ERROR_OK, i2c_init(i, &configs[i]));
        ASSERT_EQ(I2C_ERROR_OK, i2c_write(i, 0x23U, buffers[i], 2U, 0U));
        ASSERT_TRUE(i2c_is_master_buffer_locked(i));
    }

    i2c_driver_reset_memory();
    for (uint8_t i = 0U; i < I2C_DEVICES_COUNT; i++)
    {
        i2c_state_t state = I2C_STATE_READY;
        EXPECT_FALSE(i2c_is_master_buffer_locked(i));
        EXPECT_EQ(I2C_ERROR_OK, i2c_get_state(i, &state));
        EXPECT_EQ(I2C_STATE_DISABLED, state);
    }
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
