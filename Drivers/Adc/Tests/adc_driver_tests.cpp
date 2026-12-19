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
#include "adc.h"
#include "adc_reg.h"
#include "test_isr_wrapper.h"
#include "adc_register_stub.h"

static adc_mux_t mux_lookup_table[ADC_MUX_COUNT] =
{
    ADC_MUX_ADC0,
    ADC_MUX_ADC1,
    ADC_MUX_ADC2,
    ADC_MUX_ADC3,
    ADC_MUX_ADC4,
    ADC_MUX_ADC5,
    ADC_MUX_ADC6,
    ADC_MUX_ADC7,
    ADC_MUX_GND,
    ADC_MUX_INTERNAL_TEMPERATURE,
    ADC_MUX_1v1_REF
};

class AdcTestFixture : public ::testing::Test
{
public:
    adc_config_hal_t config;
protected:
    void SetUp() override
    {
        adc_register_stub_erase(&adc_register_stub);
        config.alignment = ADC_LEFT_ALIGNED_RESULT;
        config.prescaler = ADC_PRESCALER_4;
        config.ref = ADC_VOLTAGE_REF_AREF_PIN;
        config.running_mode = ADC_RUNNING_MODE_SINGLE_SHOT;
        config.supply_voltage_mv = 5000;
        config.trigger_sources = ADC_TRIGGER_EXT_INT_REQUEST_0;
        config.using_interrupt = true;
        adc_register_stub_init_adc_handle(&config.handle, &adc_register_stub);
    }
    void TearDown() override
    {
        adc_base_deinit();
    }

    void set_conversion_result(const uint16_t value)
    {
        if (ADC_LEFT_ALIGNED_RESULT == config.alignment)
        {
            adc_register_stub.readings.adchigh_reg = (uint8_t)((value >> 2U) & 0xFFU);
            adc_register_stub.readings.adclow_reg = (uint8_t)((value & 0x03U) << 6U);
        }
        else
        {
            adc_register_stub.readings.adclow_reg = (uint8_t)(value & 0xFFU);
            adc_register_stub.readings.adchigh_reg = (uint8_t)((value >> 8U) & 0x03U);
        }
    }
};

TEST(adc_driver_tests, guard_null)
{
    adc_config_hal_t * config_default = NULL;
    adc_register_stub_erase(&adc_register_stub);
    {
        const auto& result = adc_base_init(config_default);
        ASSERT_EQ(ADC_ERROR_NULL_POINTER, result);
    }
    {
        const auto& result = adc_config_hal_copy(config_default, config_default);
        ASSERT_EQ(ADC_ERROR_NULL_POINTER, result);
    }
    {
        const auto& result = adc_config_hal_reset(config_default);
        ASSERT_EQ(ADC_ERROR_NULL_POINTER, result);
    }
    {
        adc_handle_t * null_handle = NULL;
        const auto& result = adc_handle_copy(null_handle, null_handle);
        ASSERT_EQ(ADC_ERROR_NULL_POINTER, result);
    }
    {
        adc_handle_t * null_handle = NULL;
        const auto& result = adc_handle_reset(null_handle);
        ASSERT_EQ(ADC_ERROR_NULL_POINTER, result);
    }
    {
        adc_result_t * null_result = NULL;
        const auto& result = adc_read_raw(ADC_MUX_GND, null_result);
        ASSERT_EQ(ADC_ERROR_NULL_POINTER, result);
    }
    {
        adc_millivolts_t * null_result = NULL;
        const auto& result = adc_read_millivolt(ADC_MUX_GND, null_result);
        ASSERT_EQ(ADC_ERROR_NULL_POINTER, result);
    }
}

TEST(adc_driver_tests, default_config_resets_handle)
{
    adc_config_hal_t config;
    adc_register_stub_init_adc_handle(&config.handle, &adc_register_stub);

    ASSERT_EQ(ADC_ERROR_OK, adc_config_hal_get_default(&config));
    EXPECT_EQ(NULL, config.handle.mux_reg);
    EXPECT_EQ(NULL, config.handle.adcsra_reg);
    EXPECT_EQ(NULL, config.handle.adcsrb_reg);
    EXPECT_EQ(NULL, config.handle.readings.adclow_reg);
    EXPECT_EQ(NULL, config.handle.readings.adchigh_reg);
}

TEST_F(AdcTestFixture, guard_null_handle)
{
    adc_register_stub.mux_reg = 0x5A;
    adc_register_stub.adcsra_reg = 0xA5;
    adc_register_stub.adcsrb_reg = 0x3C;
    adc_register_stub.readings.adclow_reg = 0x12;
    adc_register_stub.readings.adchigh_reg = 0x34;

    for (uint8_t field = 0U; field < 5U; field++)
    {
        const adc_handle_t saved_handle = config.handle;
        switch (field)
        {
            case 0U:
                config.handle.mux_reg = NULL;
                break;
            case 1U:
                config.handle.adcsra_reg = NULL;
                break;
            case 2U:
                config.handle.adcsrb_reg = NULL;
                break;
            case 3U:
                config.handle.readings.adclow_reg = NULL;
                break;
            default:
                config.handle.readings.adchigh_reg = NULL;
                break;
        }

        EXPECT_EQ(ADC_ERROR_NULL_HANDLE, adc_base_init(&config)) << "handle field " << field;
        EXPECT_EQ(0x5A, adc_register_stub.mux_reg);
        EXPECT_EQ(0xA5, adc_register_stub.adcsra_reg);
        EXPECT_EQ(0x3C, adc_register_stub.adcsrb_reg);
        EXPECT_EQ(0x12, adc_register_stub.readings.adclow_reg);
        EXPECT_EQ(0x34, adc_register_stub.readings.adchigh_reg);
        config.handle = saved_handle;
    }

    EXPECT_EQ(ADC_ERROR_OK, adc_base_init(&config));
}

TEST_F(AdcTestFixture, check_config_copy_ok)
{
    adc_config_hal_t config_copy;
    {
        const auto& ret2 = adc_handle_reset(&config_copy.handle);
        ASSERT_EQ(ADC_ERROR_OK, ret2);
    }
    adc_register_stub_erase(&adc_register_stub);
    const adc_config_hal_t * const config_src = &config;
    const auto& copy_result = adc_config_hal_copy(&config_copy, config_src);
    ASSERT_EQ(ADC_ERROR_OK, copy_result);
    ASSERT_EQ(0,memcmp(&config_copy, &config, sizeof(adc_config_hal_t)));
}

TEST_F(AdcTestFixture, adc_base_init_check)
{
    /* test initialisation of registers */
    const auto& init_result = adc_base_init(&config);
    ASSERT_EQ(init_result, ADC_ERROR_OK);

    // No channels should be set at this moment
    ASSERT_EQ(0, adc_register_stub.mux_reg & MUX_MSK);
    ASSERT_EQ(config.alignment       , (adc_register_stub.mux_reg & ADLAR_MSK) >> ADLAR);
    ASSERT_EQ(config.ref             , (adc_register_stub.mux_reg & REF_MSK) >> REFS0);
    ASSERT_EQ(config.prescaler       , (adc_register_stub.adcsra_reg & ADPS_MSK) >> ADPS0);
    ASSERT_EQ(config.trigger_sources , (adc_register_stub.adcsrb_reg & ADTS_MSK) >> ADTS0);
}

TEST_F(AdcTestFixture, adc_base_init_reconfigures_every_prescaler)
{
    ASSERT_EQ(0x07, ADPS_MSK);
    config.prescaler = ADC_PRESCALER_128;
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));

    for (uint8_t prescaler = 0U; prescaler <= ADC_PRESCALER_128; prescaler++)
    {
        config.prescaler = (adc_prescaler_t) prescaler;
        ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
        EXPECT_EQ(prescaler, adc_register_stub.adcsra_reg & 0x07);
    }
}

TEST_F(AdcTestFixture, adc_base_init_reconfigures_every_trigger_source)
{
    ASSERT_EQ(0x07, ADTS_MSK);
    adc_register_stub.adcsrb_reg = ACME_MSK;
    config.trigger_sources = ADC_TRIGGER_TIMER1_CAPTURE_EVT;
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));

    for (uint8_t trigger = 0U; trigger <= ADC_TRIGGER_TIMER1_CAPTURE_EVT; trigger++)
    {
        config.trigger_sources = (adc_autotrigger_sources_t) trigger;
        ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
        EXPECT_EQ(trigger, adc_register_stub.adcsrb_reg & 0x07);
        EXPECT_EQ(ACME_MSK, adc_register_stub.adcsrb_reg & ACME_MSK);
    }
}

TEST_F(AdcTestFixture, adc_base_init_selects_datasheet_voltage_reference)
{
    const struct
    {
        adc_voltage_ref_t ref;
        uint8_t register_value;
    } test_cases[] =
    {
        {ADC_VOLTAGE_REF_AREF_PIN,     0x00},
        {ADC_VOLTAGE_REF_AVCC,         0x40},
        {ADC_VOLTAGE_REF_INTERNAL_1V1, 0xC0},
    };

    for (uint8_t i = 0U; i < 3U; i++)
    {
        config.ref = test_cases[i].ref;
        ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
        EXPECT_EQ(test_cases[i].register_value, adc_register_stub.mux_reg & 0xC0);
    }
}

TEST_F(AdcTestFixture, adc_start_rejects_empty_stack)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));

    EXPECT_EQ(ADC_ERROR_CONFIG, adc_start());
    EXPECT_EQ(0, adc_register_stub.adcsra_reg & (ADEN_MSK | ADSC_MSK));

    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    EXPECT_EQ(ADC_ERROR_OK, adc_start());
    EXPECT_NE(0, adc_register_stub.adcsra_reg & (ADEN_MSK | ADSC_MSK));
}

TEST_F(AdcTestFixture, adc_start_selects_channel_before_conversion)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC3));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC1));
    adc_register_stub.mux_reg = (adc_register_stub.mux_reg & ~MUX_MSK) | 0x0F;

    ASSERT_EQ(ADC_ERROR_OK, adc_start());
    EXPECT_EQ(ADC_MUX_ADC3, adc_register_stub.mux_reg & MUX_MSK);

    set_conversion_result(100U);
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;
    ASSERT_EQ(ADC_ERROR_OK, adc_process());
    EXPECT_EQ(ADC_MUX_ADC1, adc_register_stub.mux_reg & MUX_MSK);

    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC2));
    ASSERT_EQ(ADC_ERROR_OK, adc_start());
    EXPECT_EQ(ADC_MUX_ADC2, adc_register_stub.mux_reg & MUX_MSK);
}

TEST_F(AdcTestFixture, adc_process_selects_channel_when_idle)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC2));
    adc_register_stub.mux_reg = (adc_register_stub.mux_reg & ~MUX_MSK) | 0x0F;
    adc_register_stub.adcsra_reg &= ~(ADSC_MSK | ADIF_MSK);

    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    EXPECT_EQ(ADC_MUX_ADC2, adc_register_stub.mux_reg & MUX_MSK);
    EXPECT_NE(0, adc_register_stub.adcsra_reg & ADSC_MSK);
}

TEST_F(AdcTestFixture, adc_base_init_clears_pending_interrupt_flag)
{
    adc_register_stub.adcsra_reg = ADIF_MSK | ADIE_MSK | ADEN_MSK | ADSC_MSK;

    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    EXPECT_EQ(0, adc_register_stub.adcsra_reg & (ADIF_MSK | ADEN_MSK | ADSC_MSK));
    EXPECT_NE(0, adc_register_stub.adcsra_reg & ADIE_MSK);

    adc_register_stub.adcsra_reg |= ADIF_MSK;
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    EXPECT_EQ(0, adc_register_stub.adcsra_reg & ADIF_MSK);
}

TEST_F(AdcTestFixture, adc_stop_clears_pending_interrupt_flag)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    ASSERT_EQ(ADC_ERROR_OK, adc_start());
    adc_register_stub.adcsra_reg |= ADIF_MSK;

    ASSERT_EQ(ADC_ERROR_OK, adc_stop());

    EXPECT_EQ(0, adc_register_stub.adcsra_reg & (ADIF_MSK | ADIE_MSK | ADEN_MSK | ADSC_MSK));
}

TEST_F(AdcTestFixture, adc_base_deinit_disables_peripheral)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    ASSERT_EQ(ADC_ERROR_OK, adc_start());
    EXPECT_NE(0, adc_register_stub.adcsra_reg & (ADEN_MSK | ADSC_MSK));
    adc_register_stub.adcsra_reg |= ADIF_MSK;

    ASSERT_EQ(ADC_ERROR_OK, adc_base_deinit());

    EXPECT_EQ(0, adc_register_stub.adcsra_reg & (ADIF_MSK | ADIE_MSK | ADEN_MSK | ADSC_MSK));
    EXPECT_EQ(0, adc_register_stub.mux_reg);
    EXPECT_EQ(0, adc_register_stub.adcsrb_reg);
    EXPECT_EQ(ADC_ERROR_NOT_INITIALISED, adc_process());
    EXPECT_EQ(ADC_ERROR_NOT_INITIALISED, adc_base_deinit());
}

TEST_F(AdcTestFixture, adc_base_init_check_2)
{
    const auto& unitialised_result = adc_process();
    ASSERT_EQ(unitialised_result, ADC_ERROR_NOT_INITIALISED);
    /* test initialisation of registers */
    const auto& init_result = adc_base_init(&config);
    ASSERT_EQ(init_result, ADC_ERROR_OK);

    const auto& empty_result = adc_process();
    ASSERT_EQ(empty_result, ADC_ERROR_CONFIG);
    EXPECT_EQ(0, adc_register_stub.adcsra_reg & ADSC_MSK);

    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    const auto& process_result = adc_process();
    ASSERT_EQ(process_result, ADC_ERROR_OK);
}

TEST_F(AdcTestFixture, adc_read_millivolt_uses_selected_reference)
{
    config.ref = ADC_VOLTAGE_REF_INTERNAL_1V1;
    config.supply_voltage_mv = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    set_conversion_result(512U);
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;
    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    adc_result_t raw_result = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC0, &raw_result));
    ASSERT_EQ(512U, raw_result);
    adc_millivolts_t reading = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_millivolt(ADC_MUX_ADC0, &reading));
    EXPECT_EQ(550U, reading);

    config.ref = ADC_VOLTAGE_REF_AVCC;
    config.supply_voltage_mv = 5000U;
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    set_conversion_result(512U);
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;
    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC0, &raw_result));
    ASSERT_EQ(512U, raw_result);
    ASSERT_EQ(ADC_ERROR_OK, adc_read_millivolt(ADC_MUX_ADC0, &reading));
    EXPECT_EQ(2500U, reading);
}

TEST_F(AdcTestFixture, adc_read_millivolt_rejects_zero_supply_voltage)
{
    const adc_voltage_ref_t references[] =
    {
        ADC_VOLTAGE_REF_AVCC,
        ADC_VOLTAGE_REF_AREF_PIN,
    };

    for (uint8_t i = 0U; i < 2U; i++)
    {
        config.ref = references[i];
        config.supply_voltage_mv = 0U;
        ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
        ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
        set_conversion_result(512U);
        adc_register_stub.adcsra_reg |= ADIF_MSK;
        adc_register_stub.adcsra_reg &= ~ADSC_MSK;
        ASSERT_EQ(ADC_ERROR_OK, adc_process());

        adc_result_t raw_result = 0U;
        ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC0, &raw_result));
        ASSERT_EQ(512U, raw_result);
        adc_millivolts_t reading = 123U;
        EXPECT_EQ(ADC_ERROR_CONFIG, adc_read_millivolt(ADC_MUX_ADC0, &reading));
        EXPECT_EQ(0U, reading);
    }
}

TEST_F(AdcTestFixture, adc_process_reads_left_aligned_result)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    adc_register_stub.readings.adchigh_reg = 0xA5;
    adc_register_stub.readings.adclow_reg = 0x80;
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;

    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    adc_result_t result = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC0, &result));
    EXPECT_EQ(0x0296, result);
}

TEST_F(AdcTestFixture, adc_process_reads_right_aligned_result)
{
    config.alignment = ADC_RIGT_ALIGNED_RESULT;
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    adc_register_stub.readings.adchigh_reg = 0x02;
    adc_register_stub.readings.adclow_reg = 0xA5;
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;

    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    adc_result_t result = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC0, &result));
    EXPECT_EQ(0x02A5, result);
}

TEST_F(AdcTestFixture, adc_unregister_protects_active_channel)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC1));
    ASSERT_EQ(ADC_ERROR_OK, adc_start());

    EXPECT_EQ(ADC_ERROR_CONFIG, adc_unregister_channel(ADC_MUX_ADC0));
    adc_result_t result = 0U;
    EXPECT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC0, &result));
    EXPECT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC1, &result));
    EXPECT_EQ(ADC_MUX_ADC0, adc_register_stub.mux_reg & MUX_MSK);

    ASSERT_EQ(ADC_ERROR_OK, adc_stop());
    ASSERT_EQ(ADC_ERROR_OK, adc_unregister_channel(ADC_MUX_ADC0));
    EXPECT_EQ(ADC_MUX_ADC1, adc_register_stub.mux_reg & MUX_MSK);
    EXPECT_EQ(ADC_ERROR_CHANNEL_NOT_FOUND, adc_read_raw(ADC_MUX_ADC0, &result));
    EXPECT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC1, &result));

    EXPECT_EQ(ADC_ERROR_OK, adc_start());
    EXPECT_EQ(ADC_MUX_ADC1, adc_register_stub.mux_reg & MUX_MSK);
}

TEST_F(AdcTestFixture, adc_process_tracks_stack_after_unregister)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC1));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC2));
    set_conversion_result(100U);
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;
    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    ASSERT_EQ(ADC_ERROR_OK, adc_unregister_channel(ADC_MUX_ADC2));
    set_conversion_result(200U);
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;
    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    adc_result_t result = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC1, &result));
    EXPECT_EQ(200U, result);
    EXPECT_EQ(ADC_ERROR_CHANNEL_NOT_FOUND, adc_read_raw(ADC_MUX_ADC2, &result));
}

TEST_F(AdcTestFixture, adc_process_tracks_stack_when_removing_before_current)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC1));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC2));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC3));
    for (uint8_t i = 0U; i < 3U; i++)
    {
        set_conversion_result((i + 1U) * 10U);
        adc_register_stub.adcsra_reg |= ADIF_MSK;
        adc_register_stub.adcsra_reg &= ~ADSC_MSK;
        ASSERT_EQ(ADC_ERROR_OK, adc_process());
    }

    ASSERT_EQ(ADC_ERROR_OK, adc_unregister_channel(ADC_MUX_ADC1));
    set_conversion_result(40U);
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;
    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    adc_result_t result = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC3, &result));
    EXPECT_EQ(40U, result);
    EXPECT_EQ(ADC_ERROR_CHANNEL_NOT_FOUND, adc_read_raw(ADC_MUX_ADC1, &result));
}

TEST_F(AdcTestFixture, adc_process_uses_current_stack_after_reinit)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC1));
    set_conversion_result(100U);
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;
    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC2));
    set_conversion_result(200U);
    adc_register_stub.adcsra_reg |= ADIF_MSK;
    adc_register_stub.adcsra_reg &= ~ADSC_MSK;
    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    adc_result_t result = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC2, &result));
    EXPECT_EQ(200U, result);
    EXPECT_EQ(ADC_ERROR_CHANNEL_NOT_FOUND, adc_read_raw(ADC_MUX_ADC1, &result));
}

TEST_F(AdcTestFixture, adc_process_harvests_free_running_result)
{
    config.running_mode = ADC_RUNNING_MODE_AUTOTRIGGERED;
    config.trigger_sources = ADC_TRIGGER_FREE_RUNNING;
    config.using_interrupt = false;
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    set_conversion_result(373U);
    adc_register_stub.adcsra_reg |= ADSC_MSK | ADIF_MSK;

    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    adc_result_t result = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC0, &result));
    EXPECT_EQ(373U, result);
    EXPECT_EQ(0, adc_register_stub.adcsra_reg & ADIF_MSK);
    EXPECT_NE(0, adc_register_stub.adcsra_reg & ADSC_MSK);
}

TEST_F(AdcTestFixture, adc_process_waits_for_conversion_complete_flag)
{
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    set_conversion_result(456U);
    adc_register_stub.adcsra_reg &= ~(ADSC_MSK | ADIF_MSK);

    ASSERT_EQ(ADC_ERROR_OK, adc_process());

    adc_result_t result = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC0, &result));
    EXPECT_EQ(0U, result);
    EXPECT_NE(0, adc_register_stub.adcsra_reg & ADSC_MSK);
}

TEST_F(AdcTestFixture, adc_isr_ignores_empty_stack)
{
    config.using_interrupt = true;
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    adc_register_stub.adcsra_reg |= ADIF_MSK;

    adc_isr_handler();

    EXPECT_EQ(0, adc_register_stub.adcsra_reg & ADIF_MSK);
    EXPECT_EQ(0, adc_register_stub.adcsra_reg & ADSC_MSK);
}

TEST_F(AdcTestFixture, adc_isr_harvests_free_running_result)
{
    config.running_mode = ADC_RUNNING_MODE_AUTOTRIGGERED;
    config.trigger_sources = ADC_TRIGGER_FREE_RUNNING;
    config.using_interrupt = true;
    ASSERT_EQ(ADC_ERROR_OK, adc_base_init(&config));
    ASSERT_EQ(ADC_ERROR_OK, adc_register_channel(ADC_MUX_ADC0));
    set_conversion_result(789U);
    adc_register_stub.adcsra_reg |= ADSC_MSK | ADIF_MSK;

    adc_isr_handler();

    adc_result_t result = 0U;
    ASSERT_EQ(ADC_ERROR_OK, adc_read_raw(ADC_MUX_ADC0, &result));
    EXPECT_EQ(789U, result);
    EXPECT_EQ(0, adc_register_stub.adcsra_reg & ADIF_MSK);
    EXPECT_NE(0, adc_register_stub.adcsra_reg & ADSC_MSK);
}

TEST_F(AdcTestFixture, adc_process_test)
{
    const uint8_t channels = 3U;
    const uint8_t max_readings = 4U;
    const uint8_t max_values = channels * max_readings;
    const uint16_t values[max_values] = {856, 412, 12,
                                         547, 985, 11,
                                         25 , 14 , 54,
                                         412, 23 , 18};
    /* test initialisation of registers */
    const auto& init_result = adc_base_init(&config);
    ASSERT_EQ(init_result, ADC_ERROR_OK);

    /* Will fail because no channels has been registered yet */
    {
        adc_result_t adcresult;
        const auto& result = adc_read_raw(ADC_MUX_ADC0, &adcresult);
        ASSERT_EQ(result, ADC_ERROR_CHANNEL_NOT_FOUND);
    }

    // Register 3 channels
    ASSERT_EQ(adc_register_channel(ADC_MUX_ADC0), ADC_ERROR_OK);
    ASSERT_EQ(adc_register_channel(ADC_MUX_ADC1), ADC_ERROR_OK);
    ASSERT_EQ(adc_register_channel(ADC_MUX_ADC2), ADC_ERROR_OK);

    /* This read shall not fail */
    {
        adc_result_t adcresult;
        const auto& result = adc_read_raw(ADC_MUX_ADC0, &adcresult);
        ASSERT_EQ(result, ADC_ERROR_OK);
        ASSERT_EQ(0, adcresult);
    }

    /* Simulate the adc's internal register thanks to the stub object */
    for (uint8_t i = 0; i < max_values ; i++)
    {
        set_conversion_result(values[i]);

        /* set the conversion finished flag and "stop" the adc manually */
        adc_register_stub.adcsra_reg |= (1 << ADIF);
        adc_register_stub.adcsra_reg &= ~(1 << ADSC);

        // Shall be ok now
        const auto& process_result = adc_process();
        EXPECT_EQ(process_result, ADC_ERROR_OK);

        adc_result_t result;
        const auto& read_result = adc_read_raw(mux_lookup_table[i % channels], &result);
        EXPECT_EQ(read_result, ADC_ERROR_OK);
        EXPECT_EQ(values[i], result);
    }
}

TEST_F(AdcTestFixture, adc_isr_test)
{
    const uint8_t channels = 3U;
    const uint8_t max_readings = 4U;
    const uint8_t max_values = channels * max_readings;
    const uint16_t values[max_values] = {856, 412, 12,
                                         547, 985, 11,
                                         25 , 14 , 54,
                                         412, 23 , 18};
    /* test initialisation of registers */
    config.using_interrupt = true;
    const auto& init_result = adc_base_init(&config);
    ASSERT_EQ(init_result, ADC_ERROR_OK);

    /* Will fail because no channels has been registered yet */
    {
        adc_result_t adcresult;
        const auto& result = adc_read_raw(ADC_MUX_ADC0, &adcresult);
        ASSERT_EQ(result, ADC_ERROR_CHANNEL_NOT_FOUND);
    }

    // Register 3 channels
    ASSERT_EQ(adc_register_channel(ADC_MUX_ADC0), ADC_ERROR_OK);
    ASSERT_EQ(adc_register_channel(ADC_MUX_ADC1), ADC_ERROR_OK);
    ASSERT_EQ(adc_register_channel(ADC_MUX_ADC2), ADC_ERROR_OK);

    /* This read shall not fail */
    {
        adc_result_t adcresult;
        const auto& result = adc_read_raw(ADC_MUX_ADC0, &adcresult);
        ASSERT_EQ(result, ADC_ERROR_OK);
        ASSERT_EQ(0, adcresult);
    }

    /* Simulate the adc's internal register thanks to the stub object */
    for (uint8_t i = 0; i < max_values * 10; i++)
    {
        set_conversion_result(values[i % (max_values - 1)]);

        /* reset ADSC flag as if conversion was finished and set interrupt flag */
        adc_register_stub.adcsra_reg &= ~(ADSC_MSK);
        adc_register_stub.adcsra_reg |= (ADIF_MSK);
        adc_isr_handler();

        adc_result_t result;
        const auto& read_result = adc_read_raw(mux_lookup_table[i % channels], &result);
        EXPECT_EQ(read_result, ADC_ERROR_OK);
        EXPECT_EQ(values[i % (max_values - 1)] , result);
    }
}


int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}