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
#include "config.h"
#include "timer_8_bit_async.h"
#include "timer_8_bit_async_registers_stub.h"

/* Default timer id */
#define DT_ID 0

class Timer8BitAsyncFixture : public ::testing::Test
{
public:
    timer_8_bit_async_config_t config;
protected:
    void SetUp() override
    {
        timer_8_bit_async_registers_stub_erase();
        (void) timer_8_bit_async_get_default_config(&config);
        timer_8_bit_async_clear_init_states();
    }
    void TearDown() override
    {
    }
};

TEST(timer_8_bit_async_driver_tests, guard_null_handle)
{
    timer_8_bit_async_config_t config;
    timer_error_t ret = timer_8_bit_async_get_default_config(&config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    ret = timer_8_bit_async_init(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_reconfigure(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test compare match mode A get/set api */
    ret = timer_8_bit_async_set_compare_match_A(DT_ID, config.timing_config.comp_match_a);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_compare_match_A(DT_ID, &config.timing_config.comp_match_a);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test compare match mode B get/set api */
    ret = timer_8_bit_async_set_compare_match_B(DT_ID, config.timing_config.comp_match_b);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_compare_match_B(DT_ID, &config.timing_config.comp_match_b);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test interrupt config get/set api */
    ret = timer_8_bit_async_set_interrupt_config(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_interrupt_config(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test OCRA get/set api */
    ret = timer_8_bit_async_set_ocra_register_value(DT_ID, config.timing_config.ocra_val);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_ocra_register_value(DT_ID, &config.timing_config.ocra_val);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test OCRB get/set api */
    ret = timer_8_bit_async_set_ocrb_register_value(DT_ID, config.timing_config.ocrb_val);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_ocrb_register_value(DT_ID, &config.timing_config.ocrb_val);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test counter get/set api */
    ret = timer_8_bit_async_set_counter_value(DT_ID, config.timing_config.counter);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_counter_value(DT_ID, &config.timing_config.counter);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test force compare flags get/set api */
    ret = timer_8_bit_async_set_force_compare_config(DT_ID, &config.force_compare);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_force_compare_config(DT_ID, &config.force_compare);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test prescaler get/set api */
    ret = timer_8_bit_async_set_prescaler(DT_ID, config.timing_config.prescaler);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_prescaler(DT_ID, &config.timing_config.prescaler);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test waveforme generation get/set api */
    ret = timer_8_bit_async_set_waveform_generation(DT_ID, config.timing_config.waveform_mode);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_waveform_generation(DT_ID, &config.timing_config.waveform_mode);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
}

TEST_F(Timer8BitAsyncFixture,  guard_reg_busy)
{
    timer_error_t ret = TIMER_ERROR_OK;

    /* Test compare match mode A get/set api */
    timer_8_bit_async_registers_stub.ASSR_REG |= TCRAUB_MSK;
    ret = timer_8_bit_async_set_compare_match_A(DT_ID, config.timing_config.comp_match_a);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);
    ret = timer_8_bit_async_get_compare_match_A(DT_ID, &config.timing_config.comp_match_a);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);

    /* Test compare match mode B get/set api */
    timer_8_bit_async_registers_stub.ASSR_REG |= TCRBUB_MSK;
    ret = timer_8_bit_async_set_compare_match_B(DT_ID, config.timing_config.comp_match_b);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);
    ret = timer_8_bit_async_get_compare_match_B(DT_ID, &config.timing_config.comp_match_b);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);

    /* Test interrupt config get/set api */
    ret = timer_8_bit_async_set_interrupt_config(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ret = timer_8_bit_async_get_interrupt_config(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    /* Test OCRA get/set api */
    timer_8_bit_async_registers_stub.ASSR_REG |= OCRAUB_MSK;
    ret = timer_8_bit_async_set_ocra_register_value(DT_ID, config.timing_config.ocra_val);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);
    ret = timer_8_bit_async_get_ocra_register_value(DT_ID, &config.timing_config.ocra_val);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);

    /* Test OCRB get/set api */
    timer_8_bit_async_registers_stub.ASSR_REG |= OCRBUB_MSK;
    ret = timer_8_bit_async_set_ocrb_register_value(DT_ID, config.timing_config.ocrb_val);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);
    ret = timer_8_bit_async_get_ocrb_register_value(DT_ID, &config.timing_config.ocrb_val);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);

    /* Test counter get/set api */
    timer_8_bit_async_registers_stub.ASSR_REG |= TCNUB_MSK;
    ret = timer_8_bit_async_set_counter_value(DT_ID, config.timing_config.counter);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);
    ret = timer_8_bit_async_get_counter_value(DT_ID, &config.timing_config.counter);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);

    /* Test force compare flags get/set api */
    timer_8_bit_async_registers_stub.ASSR_REG |= TCRBUB_MSK;
    ret = timer_8_bit_async_set_force_compare_config(DT_ID, &config.force_compare);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);
    ret = timer_8_bit_async_get_force_compare_config(DT_ID, &config.force_compare);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);

    /* Test prescaler get/set api */
    timer_8_bit_async_registers_stub.ASSR_REG |= TCRBUB_MSK;
    ret = timer_8_bit_async_set_prescaler(DT_ID, config.timing_config.prescaler);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);
    ret = timer_8_bit_async_get_prescaler(DT_ID, &config.timing_config.prescaler);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);

    /* Test waveforme generation get/set api */
    timer_8_bit_async_registers_stub.ASSR_REG |= TCRAUB_MSK;
    timer_8_bit_async_registers_stub.ASSR_REG |= TCRBUB_MSK;
    ret = timer_8_bit_async_set_waveform_generation(DT_ID, config.timing_config.waveform_mode);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);
    ret = timer_8_bit_async_get_waveform_generation(DT_ID, &config.timing_config.waveform_mode);
    ASSERT_EQ(TIMER_ERROR_REGISTER_IS_BUSY, ret);
}


TEST(timer_8_bit_async_driver_tests, guard_null_pointer)
{
    timer_8_bit_async_config_t * nullptr_config = NULL;

    /* Make sure the timer is not initialised so init() reports the NULL config, not ALREADY_INITIALISED */
    timer_8_bit_async_clear_init_states();

    timer_error_t ret = timer_8_bit_async_get_default_config(nullptr_config);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);

    ret = timer_8_bit_async_reconfigure(DT_ID, nullptr_config);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_init(DT_ID, nullptr_config);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);

    /* Test compare match mode A get/set api */
    timer_8_bit_async_compare_output_mode_t * nullptr_compare_output_mode = NULL;
    ret = timer_8_bit_async_get_compare_match_A(DT_ID, nullptr_compare_output_mode);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_get_compare_match_B(DT_ID, nullptr_compare_output_mode);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);

    /* Test interrupt config get/set api */
    timer_8_bit_async_interrupt_config_t * nullptr_interrupt_config = NULL;
    ret = timer_8_bit_async_set_interrupt_config(DT_ID, nullptr_interrupt_config);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_get_interrupt_config(DT_ID, nullptr_interrupt_config);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);

    /* Test OCRA get/set api */
    uint8_t * nullptr_ocrx_val = NULL;
    ret = timer_8_bit_async_get_ocra_register_value(DT_ID, nullptr_ocrx_val);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    /* Test OCRB get/set api */
    ret = timer_8_bit_async_get_ocrb_register_value(DT_ID, nullptr_ocrx_val);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    /* Test counter get/set api */
    ret = timer_8_bit_async_get_counter_value(DT_ID, nullptr_ocrx_val);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);

    /* Test force compare flags get/set api */
    timer_8_bit_async_force_compare_config_t * nullptr_force_compare = NULL;
    ret = timer_8_bit_async_set_force_compare_config(DT_ID, nullptr_force_compare);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_get_force_compare_config(DT_ID, nullptr_force_compare);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);

    /* Test prescaler get/set api */
    timer_8_bit_async_prescaler_selection_t * nullptr_prescaler = NULL;
    ret = timer_8_bit_async_get_prescaler(DT_ID, nullptr_prescaler);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);

    timer_8_bit_async_waveform_generation_t * nullptr_waveform_mode = NULL;
    ret = timer_8_bit_async_get_waveform_generation(DT_ID, nullptr_waveform_mode);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
}

TEST(timer_8_bit_async_driver_tests, guard_null_handle_fields)
{
    timer_8_bit_async_config_t config;
    timer_error_t ret = timer_8_bit_async_get_default_config(&config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    timer_8_bit_async_registers_stub_erase();
    timer_8_bit_async_clear_init_states();

    /* Save the handle and NULL out every field, as a misconfigured app config.c could do */
    timer_8_bit_async_handle_t saved_handle = timer_8_bit_async_static_handle[DT_ID];
    timer_8_bit_async_static_handle[DT_ID].TCCRA = NULL;
    timer_8_bit_async_static_handle[DT_ID].TCCRB = NULL;
    timer_8_bit_async_static_handle[DT_ID].TCNT = NULL;
    timer_8_bit_async_static_handle[DT_ID].OCRA = NULL;
    timer_8_bit_async_static_handle[DT_ID].OCRB = NULL;
    timer_8_bit_async_static_handle[DT_ID].TIMSK = NULL;
    timer_8_bit_async_static_handle[DT_ID].TIFR = NULL;
    timer_8_bit_async_static_handle[DT_ID].ASSR_REG = NULL;

    ret = timer_8_bit_async_init(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_reconfigure(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_deinit(DT_ID);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_start(DT_ID);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_stop(DT_ID);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);

    /* check_reg_busy dereferences ASSR_REG : it must be guarded by the handle check too */
    ret = timer_8_bit_async_set_prescaler(DT_ID, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_set_waveform_generation(DT_ID, TIMER8BIT_ASYNC_WG_CTC);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_set_compare_match_A(DT_ID, TIMER8BIT_ASYNC_CMOD_SET_OCnX);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_set_compare_match_B(DT_ID, TIMER8BIT_ASYNC_CMOD_SET_OCnX);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_set_interrupt_config(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_set_force_compare_config(DT_ID, &config.force_compare);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_set_counter_value(DT_ID, 0U);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_set_ocra_register_value(DT_ID, 0U);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_set_ocrb_register_value(DT_ID, 0U);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);

    timer_8_bit_async_prescaler_selection_t prescaler;
    timer_8_bit_async_waveform_generation_t waveform;
    timer_8_bit_async_compare_output_mode_t comp_mode;
    uint8_t value;
    ret = timer_8_bit_async_get_prescaler(DT_ID, &prescaler);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_get_waveform_generation(DT_ID, &waveform);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_get_compare_match_A(DT_ID, &comp_mode);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_get_compare_match_B(DT_ID, &comp_mode);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_get_interrupt_config(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_get_interrupt_flags(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_get_force_compare_config(DT_ID, &config.force_compare);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_get_counter_value(DT_ID, &value);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_get_ocra_register_value(DT_ID, &value);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);
    ret = timer_8_bit_async_get_ocrb_register_value(DT_ID, &value);
    ASSERT_EQ(TIMER_ERROR_NULL_HANDLE, ret);

    /* Restore the handle for other tests */
    timer_8_bit_async_static_handle[DT_ID] = saved_handle;
}

TEST(timer_8_bit_async_driver_tests, test_parameters_computation_guards)
{
    uint32_t clock_freq = 16'000'000;
    uint32_t target_freq = 1'000;
    uint32_t zero_freq = 0;
    uint8_t ocra = 0;
    uint16_t accumulator = 0;
    timer_8_bit_async_prescaler_selection_t prescaler = TIMER8BIT_ASYNC_CLK_PRESCALER_1;

    /* NULL pointer arguments must be rejected */
    timer_error_t ret = timer_8_bit_async_compute_matching_parameters(NULL, &target_freq, &prescaler, &ocra, &accumulator);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_compute_matching_parameters(&clock_freq, NULL, &prescaler, &ocra, &accumulator);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_compute_matching_parameters(&clock_freq, &target_freq, NULL, &ocra, &accumulator);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_compute_matching_parameters(&clock_freq, &target_freq, &prescaler, NULL, &accumulator);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_compute_matching_parameters(&clock_freq, &target_freq, &prescaler, &ocra, NULL);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);

    ret = timer_8_bit_async_compute_closest_prescaler(NULL, &target_freq, &prescaler);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_compute_closest_prescaler(&clock_freq, NULL, &prescaler);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);
    ret = timer_8_bit_async_compute_closest_prescaler(&clock_freq, &target_freq, NULL);
    ASSERT_EQ(TIMER_ERROR_NULL_POINTER, ret);

    /* Zero frequencies would divide by zero : must be rejected as a config error */
    ret = timer_8_bit_async_compute_matching_parameters(&zero_freq, &target_freq, &prescaler, &ocra, &accumulator);
    ASSERT_EQ(TIMER_ERROR_CONFIG, ret);
    ret = timer_8_bit_async_compute_matching_parameters(&clock_freq, &zero_freq, &prescaler, &ocra, &accumulator);
    ASSERT_EQ(TIMER_ERROR_CONFIG, ret);
    ret = timer_8_bit_async_compute_closest_prescaler(&zero_freq, &target_freq, &prescaler);
    ASSERT_EQ(TIMER_ERROR_CONFIG, ret);
    ret = timer_8_bit_async_compute_closest_prescaler(&clock_freq, &zero_freq, &prescaler);
    ASSERT_EQ(TIMER_ERROR_CONFIG, ret);
}

TEST(timer_8_bit_async_driver_tests, prescaler_from_value_null_guard)
{
    /* T8A-C3 regression : NULL input must not be dereferenced and returns the documented NO_CLOCK sentinel */
    ASSERT_EQ(TIMER8BIT_ASYNC_CLK_NO_CLOCK, timer_8_bit_async_prescaler_from_value(NULL));

    /* Valid lookup : a table value is translated back to its enum counterpart */
    uint16_t value = 32U;
    ASSERT_EQ(TIMER8BIT_ASYNC_CLK_PRESCALER_32, timer_8_bit_async_prescaler_from_value(&value));

    /* Unknown value : no equivalent in the table, returns the NO_CLOCK sentinel */
    value = 3U;
    ASSERT_EQ(TIMER8BIT_ASYNC_CLK_NO_CLOCK, timer_8_bit_async_prescaler_from_value(&value));
}

TEST(timer_8_bit_async_driver_tests, guard_wrong_id)
{
    timer_8_bit_async_config_t config;
    uint8_t targeted_id = DT_ID + 1;

    timer_error_t ret = timer_8_bit_async_get_default_config(&config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    ret = timer_8_bit_async_init(targeted_id, &config);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);
    ret = timer_8_bit_async_deinit(targeted_id);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);
    ret = timer_8_bit_async_reconfigure(targeted_id, &config);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);

    /* Test compare match mode A get/set api */
    ret = timer_8_bit_async_get_compare_match_A(targeted_id,  &config.timing_config.comp_match_a);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);
    ret = timer_8_bit_async_get_compare_match_B(targeted_id, &config.timing_config.comp_match_b);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);

    /* Test interrupt config get/set api */
    ret = timer_8_bit_async_set_interrupt_config(targeted_id, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);
    ret = timer_8_bit_async_get_interrupt_config(targeted_id, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);

    /* Test OCRA get/set api */
    ret = timer_8_bit_async_get_ocra_register_value(targeted_id, &config.timing_config.ocra_val);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);
    /* Test OCRB get/set api */
    ret = timer_8_bit_async_get_ocrb_register_value(targeted_id, &config.timing_config.ocrb_val);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);

    /* Test counter get/set api */
    {
        uint8_t ticks = 0;
        ret = timer_8_bit_async_get_counter_value(targeted_id, &ticks);
        ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);
        ret = timer_8_bit_async_set_counter_value(targeted_id, ticks);
        ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);
    }

    /* Test force compare flags get/set api */
    ret = timer_8_bit_async_set_force_compare_config(targeted_id, &config.force_compare);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);
    ret = timer_8_bit_async_get_force_compare_config(targeted_id, &config.force_compare);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);

    /* Test prescaler get/set api */
    ret = timer_8_bit_async_get_prescaler(targeted_id, &config.timing_config.prescaler);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);

    ret = timer_8_bit_async_get_waveform_generation(targeted_id, &config.timing_config.waveform_mode);
    ASSERT_EQ(TIMER_ERROR_UNKNOWN_TIMER, ret);
}

TEST_F(Timer8BitAsyncFixture, test_handle_is_set_correctly)
{
    // Test a subset of setters to see if values are set correctly within targeted stub registers
    timer_error_t ret = TIMER_ERROR_OK;
    // Data should be reset to its default state when we begin

    // Testing TCCRA register
    config.timing_config.comp_match_a = TIMER8BIT_ASYNC_CMOD_SET_OCnX; // 11
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRA & COMA_MSK, 0U);
    ret = timer_8_bit_async_set_compare_match_A(DT_ID, config.timing_config.comp_match_a);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRA & COMA_MSK, 0x3 << COMA_BIT);

    // Testing TCCRB register
    config.timing_config.prescaler = TIMER8BIT_ASYNC_CLK_PRESCALER_256;
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & CS_MSK, (uint8_t)TIMER8BIT_ASYNC_CLK_NO_CLOCK);
    ret = timer_8_bit_async_set_prescaler(DT_ID, config.timing_config.prescaler);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & CS_MSK, (uint8_t) config.timing_config.prescaler);

    // Testing TCNT register
    uint8_t tcnt_value = 144U;
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCNT , 0U);
    ret = timer_8_bit_async_set_counter_value(DT_ID, tcnt_value);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCNT , tcnt_value);

    // Testing OCRA register
    uint8_t ocra_value = 100U;
    ASSERT_EQ(timer_8_bit_async_registers_stub.OCRA , 0U);
    ret = timer_8_bit_async_set_ocra_register_value(DT_ID, ocra_value);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.OCRA , ocra_value);

    // Testing OCRB register
    uint8_t ocrb_value = 60U;
    ASSERT_EQ(timer_8_bit_async_registers_stub.OCRB , 0U);
    ret = timer_8_bit_async_set_ocrb_register_value(DT_ID, ocrb_value);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.OCRB , ocrb_value);

    // Testing TIMSK register
    config.interrupt_config.it_comp_match_a = true;
    config.interrupt_config.it_comp_match_b = true;
    config.interrupt_config.it_timer_overflow = true;

    ASSERT_EQ(timer_8_bit_async_registers_stub.TIMSK, 0U);
    ret = timer_8_bit_async_set_interrupt_config(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TIMSK & OCIEA_MSK, (uint8_t) 1U << OCIEA_BIT);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TIMSK & OCIEB_MSK, (uint8_t) 1U << OCIEB_BIT);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TIMSK & TOIE_MSK, (uint8_t) 1U);

    // Testing TIFR register
    config.interrupt_config.it_comp_match_a = false;
    config.interrupt_config.it_comp_match_b = false;
    config.interrupt_config.it_timer_overflow = false;
    ASSERT_EQ(timer_8_bit_async_registers_stub.TIFR , 0U);
    timer_8_bit_async_registers_stub.TIFR |= 0x7; // set 3 first bits to 1
    ret = timer_8_bit_async_get_interrupt_flags(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TIFR & OCIEA_MSK, 1U << OCIEA_BIT);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TIFR & OCIEB_MSK, 1U << OCIEB_BIT);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TIFR & TOIE_MSK, 1U );
}


TEST_F(Timer8BitAsyncFixture, test_timing_configuration_unitary_functions)
{
    auto ret = TIMER_ERROR_OK;
    // Random configuration, with bits set everywhere
    timer_8_bit_async_compare_output_mode_t received_compare_mode_a;
    timer_8_bit_async_compare_output_mode_t received_compare_mode_b;
    uint8_t received_ocra_val;
    uint8_t received_ocrb_val;
    uint8_t received_counter_val;
    timer_8_bit_async_prescaler_selection_t received_prescaler;
    timer_8_bit_async_waveform_generation_t received_waveform;
    memcpy(&received_compare_mode_a, &config.timing_config.comp_match_a, sizeof(timer_8_bit_async_compare_output_mode_t));
    memcpy(&received_compare_mode_b, &config.timing_config.comp_match_b, sizeof(timer_8_bit_async_compare_output_mode_t));
    memcpy(&received_ocra_val, &config.timing_config.ocra_val, sizeof(uint8_t));
    memcpy(&received_ocrb_val, &config.timing_config.ocrb_val, sizeof(uint8_t));
    memcpy(&received_counter_val, &config.timing_config.counter, sizeof(uint8_t));
    memcpy(&received_prescaler, &config.timing_config.prescaler, sizeof(timer_8_bit_async_prescaler_selection_t));
    memcpy(&received_waveform, &config.timing_config.waveform_mode, sizeof(timer_8_bit_async_waveform_generation_t));

    config.timing_config.comp_match_a = TIMER8BIT_ASYNC_CMOD_TOGGLE_OCnX;
    config.timing_config.comp_match_b = TIMER8BIT_ASYNC_CMOD_SET_OCnX;
    config.timing_config.ocra_val = 33U;
    config.timing_config.ocrb_val = 156U;
    config.timing_config.prescaler = TIMER8BIT_ASYNC_CLK_PRESCALER_64;
    config.timing_config.waveform_mode = TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE;

    // Compare match A mode
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRA & COMA_MSK, 0U);
    ret = timer_8_bit_async_set_compare_match_A(DT_ID, config.timing_config.comp_match_a);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRA & COMA_MSK, config.timing_config.comp_match_a << COMA_BIT);
    // Counter check value can also be read back from registers ...
    ret = timer_8_bit_async_get_compare_match_A(DT_ID,&received_compare_mode_a);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&received_compare_mode_a, &config.timing_config.comp_match_a, sizeof(timer_8_bit_async_compare_output_mode_t)));

    // Compare match B mode
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRA & COMB_MSK, 0U);
    ret = timer_8_bit_async_set_compare_match_B(DT_ID, config.timing_config.comp_match_b);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRA & COMB_MSK, config.timing_config.comp_match_b << COMB_BIT);
    // Counter check value can also be read back from registers ...
    ret = timer_8_bit_async_get_compare_match_B(DT_ID,&received_compare_mode_b);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&received_compare_mode_b, &config.timing_config.comp_match_b, sizeof(timer_8_bit_async_compare_output_mode_t)));

    // Waveform modes
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRA & (WGM0_MSK | WGM1_MSK), 0U);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & (WGM2_MSK), 0U);
    ret = timer_8_bit_async_set_waveform_generation(DT_ID, config.timing_config.waveform_mode);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRA & (WGM0_MSK | WGM1_MSK), config.timing_config.waveform_mode);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & WGM2_MSK, (config.timing_config.waveform_mode & (1 << 2U)) << 1U);
    // Counter check value can also be read back from registers ...
    ret = timer_8_bit_async_get_waveform_generation(DT_ID, &received_waveform);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&received_waveform, &config.timing_config.waveform_mode, sizeof(timer_8_bit_async_waveform_generation_t)));


    // Prescaler settings
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & CS_MSK, 0U);
    ret = timer_8_bit_async_set_prescaler(DT_ID, config.timing_config.prescaler);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & CS_MSK, config.timing_config.prescaler);
    ret = timer_8_bit_async_get_prescaler(DT_ID, &received_prescaler);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&received_prescaler, &config.timing_config.prescaler, sizeof(timer_8_bit_async_prescaler_selection_t)));


    // Timer counter main register value
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCNT, 0U);
    ret = timer_8_bit_async_set_counter_value(DT_ID, config.timing_config.counter);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCNT, config.timing_config.counter);
    ret = timer_8_bit_async_get_counter_value(DT_ID, &received_counter_val);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&received_counter_val, &config.timing_config.counter, sizeof(uint8_t)));


    // OCRA register value
    ASSERT_EQ(timer_8_bit_async_registers_stub.OCRA, 0U);
    ret = timer_8_bit_async_set_ocra_register_value(DT_ID, config.timing_config.ocra_val);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.OCRA, config.timing_config.ocra_val);
    ret = timer_8_bit_async_get_ocra_register_value(DT_ID, &received_ocra_val);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&received_ocra_val, &config.timing_config.ocra_val, sizeof(uint8_t)));


    // OCRB register value
    ASSERT_EQ(timer_8_bit_async_registers_stub.OCRB, 0U);
    ret = timer_8_bit_async_set_ocrb_register_value(DT_ID, config.timing_config.ocrb_val);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.OCRB, config.timing_config.ocrb_val);
    ret = timer_8_bit_async_get_ocrb_register_value(DT_ID, &received_ocrb_val);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&received_ocrb_val, &config.timing_config.ocrb_val, sizeof(uint8_t)));

}

TEST_F(Timer8BitAsyncFixture, test_waveform_generation_wgm2_bit)
{
    // Modes with bit 2 set (WGM2) must set the WGM2 bit of TCCRB through the unitary setter
    const timer_8_bit_async_waveform_generation_t modes[] =
    {
        TIMER8BIT_ASYNC_WG_NORMAL,
        TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE,
        TIMER8BIT_ASYNC_WG_CTC,
        TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE,
        TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX,
        TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX,
    };

    for (uint8_t i = 0 ; i < (sizeof(modes) / sizeof(modes[0])) ; i++)
    {
        timer_8_bit_async_waveform_generation_t received_waveform = TIMER8BIT_ASYNC_WG_NORMAL;
        timer_error_t ret = timer_8_bit_async_set_waveform_generation(DT_ID, modes[i]);
        ASSERT_EQ(TIMER_ERROR_OK, ret);
        ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRA & (WGM0_MSK | WGM1_MSK), modes[i] & (WGM0_MSK | WGM1_MSK));
        ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & WGM2_MSK, (modes[i] & (1U << 2U)) << 1U);

        ret = timer_8_bit_async_get_waveform_generation(DT_ID, &received_waveform);
        ASSERT_EQ(TIMER_ERROR_OK, ret);
        ASSERT_EQ(received_waveform, modes[i]);
    }
}

TEST_F(Timer8BitAsyncFixture, test_force_compare_flags)
{
    auto ret = TIMER_ERROR_OK;
    timer_8_bit_async_force_compare_config_t received_config;
    memcpy(&received_config, &config.force_compare, sizeof(timer_8_bit_async_force_compare_config_t));

    config.force_compare.force_comp_match_a = true;
    config.force_compare.force_comp_match_b = true;

    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB, 0);
    ret = timer_8_bit_async_set_force_compare_config(DT_ID, &config.force_compare);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & (FOCA_MSK | FOCB_MSK), FOCA_MSK | FOCB_MSK);

    ret = timer_8_bit_async_get_force_compare_config(DT_ID, &received_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&config.force_compare, &received_config, sizeof(timer_8_bit_async_force_compare_config_t)));
}

TEST_F(Timer8BitAsyncFixture, test_interrupt_enable_flags)
{
    auto ret = TIMER_ERROR_OK;
    timer_8_bit_async_interrupt_config_t received_interrupt_config;
    // Copy default state of interrupt config
    memcpy(&received_interrupt_config, &config.interrupt_config, sizeof(timer_8_bit_async_interrupt_config_t));

    config.interrupt_config.it_comp_match_a = true;
    config.interrupt_config.it_comp_match_b = true;
    config.interrupt_config.it_timer_overflow = true;

    ASSERT_EQ(timer_8_bit_async_registers_stub.TIMSK, 0);
    ret = timer_8_bit_async_set_interrupt_config(DT_ID, &config.interrupt_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TIMSK, OCIEA_MSK | OCIEB_MSK | TOIE_MSK);

    // Compare output to input : shall be exactly matching
    ret = timer_8_bit_async_get_interrupt_config(DT_ID, &received_interrupt_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&config.interrupt_config, &received_interrupt_config, sizeof(timer_8_bit_async_interrupt_config_t)));

    // set all interrupt flags to true
    received_interrupt_config.it_comp_match_a = false;
    received_interrupt_config.it_comp_match_b = false;
    received_interrupt_config.it_timer_overflow = false;
    timer_8_bit_async_registers_stub.TIFR = 0x07;
    ret = timer_8_bit_async_get_interrupt_flags(DT_ID, &received_interrupt_config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(0, memcmp(&config.interrupt_config, &received_interrupt_config, sizeof(timer_8_bit_async_interrupt_config_t)));
}

TEST_F(Timer8BitAsyncFixture, test_init_clears_interrupt_flags)
{
    // TIFR flags are write-1-to-clear on hardware : init must write the flag masks,
    // not 0. The flat-memory stub records the written value, so we can assert on it.
    timer_8_bit_async_registers_stub.TIFR = 0x00U;
    timer_error_t ret = timer_8_bit_async_init(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TIFR, TOV_MSK | OCFA_MSK | OCFB_MSK);
}

TEST_F(Timer8BitAsyncFixture, test_double_init_guard)
{
    timer_error_t ret = timer_8_bit_async_init(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    // A second init on the same timer must be rejected, not silently reconfigured
    ret = timer_8_bit_async_init(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_ALREADY_INITIALISED, ret);

    // reconfigure remains the intended way to change the configuration afterwards
    ret = timer_8_bit_async_reconfigure(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
}

TEST_F(Timer8BitAsyncFixture, test_init_leaves_timer_stopped)
{
    // Simulate a timer already clocked before init (e.g. left running by a bootloader)
    timer_8_bit_async_registers_stub.TCCRB = (uint8_t) TIMER8BIT_ASYNC_CLK_PRESCALER_8;
    config.timing_config.prescaler = TIMER8BIT_ASYNC_CLK_PRESCALER_64;

    timer_error_t ret = timer_8_bit_async_init(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);

    // init must clear the clock select bits : the timer does not start yet
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & CS_MSK, (uint8_t) TIMER8BIT_ASYNC_CLK_NO_CLOCK);

    // start() then applies the configured prescaler
    ret = timer_8_bit_async_start(DT_ID);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.TCCRB & CS_MSK, (uint8_t) TIMER8BIT_ASYNC_CLK_PRESCALER_64);
}

TEST_F(Timer8BitAsyncFixture, test_clock_source_selection)
{
    // Default config uses the internal clock : AS2/EXCLK must stay clear
    timer_error_t ret = timer_8_bit_async_init(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.ASSR_REG & (AS2_MSK | EXCLK_MSK), 0U);

    // External clock on TOSC1 : EXCLK and AS2 must be set, and reconfigure must
    // reset the asynchronous prescaler through GTCCR/PSRASY
    config.timing_config.clock_source = TIMER8BIT_ASYNC_CLK_SOURCE_EXTERNAL;
    ret = timer_8_bit_async_reconfigure(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.ASSR_REG & (AS2_MSK | EXCLK_MSK), AS2_MSK | EXCLK_MSK);
    ASSERT_EQ(timer_8_bit_async_registers_stub.GTCCR_REG & PSRASY_MSK, PSRASY_MSK);

    // Switching back to the internal clock must clear EXCLK and AS2
    config.timing_config.clock_source = TIMER8BIT_ASYNC_CLK_SOURCE_INTERNAL;
    ret = timer_8_bit_async_reconfigure(DT_ID, &config);
    ASSERT_EQ(TIMER_ERROR_OK, ret);
    ASSERT_EQ(timer_8_bit_async_registers_stub.ASSR_REG & (AS2_MSK | EXCLK_MSK), 0U);
}

TEST_F(Timer8BitAsyncFixture, test_initialisation_deinitialisation)
{
    timer_error_t ret = TIMER_ERROR_OK;

    // We should not be able to start/stop the timer as it hasn't been configured yet
    ret = timer_8_bit_async_start(DT_ID);
    ASSERT_EQ(ret, TIMER_ERROR_NOT_INITIALISED);

    ret = timer_8_bit_async_stop(DT_ID);
    ASSERT_EQ(ret, TIMER_ERROR_NOT_INITIALISED);

    ret = timer_8_bit_async_init(DT_ID, &config);
    ASSERT_EQ(ret, TIMER_ERROR_OK);

    // Now we should be able to start/stop the timer
    ret = timer_8_bit_async_start(DT_ID);
    ASSERT_EQ(ret, TIMER_ERROR_OK);

    ret = timer_8_bit_async_stop(DT_ID);
    ASSERT_EQ(ret, TIMER_ERROR_OK);

    ret = timer_8_bit_async_deinit(DT_ID);
    ASSERT_EQ(ret, TIMER_ERROR_OK);

    // We should not be able to start/stop the timer as it hasn't been configured yet
    ret = timer_8_bit_async_start(DT_ID);
    ASSERT_EQ(ret, TIMER_ERROR_NOT_INITIALISED);

    ret = timer_8_bit_async_stop(DT_ID);
    ASSERT_EQ(ret, TIMER_ERROR_NOT_INITIALISED);

}

TEST(timer_8_bit_async_driver_tests, test_parameters_computation_prescaler)
{
    uint32_t clock_freq = 16'000'000;
    uint32_t target_freq = 1'000;
    uint8_t ocra = 0;
    uint16_t accumulator = 0;

    timer_8_bit_async_prescaler_selection_t prescaler = TIMER8BIT_ASYNC_CLK_PRESCALER_1;
    timer_8_bit_async_compute_matching_parameters(&clock_freq, &target_freq, &prescaler, &ocra, &accumulator);

    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_64);
    ASSERT_EQ(ocra, 249U);
    ASSERT_EQ(accumulator, 0U);

    target_freq = 3'000;
    timer_8_bit_async_compute_matching_parameters(&clock_freq, &target_freq, &prescaler, &ocra, &accumulator);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_32);
    ASSERT_EQ(ocra, 165U);
    ASSERT_EQ(accumulator, 0U);

    target_freq = 5'000;
    timer_8_bit_async_compute_matching_parameters(&clock_freq, &target_freq, &prescaler, &ocra, &accumulator);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_32);
    ASSERT_EQ(ocra, 99U);
    ASSERT_EQ(accumulator, 0U);

    target_freq = 1'000'000;
    timer_8_bit_async_compute_matching_parameters(&clock_freq, &target_freq, &prescaler, &ocra, &accumulator);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
    ASSERT_EQ(ocra, 15U);
    ASSERT_EQ(accumulator, 0U);

    clock_freq = 8'000'000;
    target_freq = 440;
    timer_8_bit_async_compute_matching_parameters(&clock_freq, &target_freq, &prescaler, &ocra, &accumulator);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_128);
    ASSERT_EQ(ocra, 141U);
    ASSERT_EQ(accumulator, 0U);

    clock_freq = 16'000'000;
    target_freq = 1;
    timer_8_bit_async_compute_matching_parameters(&clock_freq, &target_freq, &prescaler, &ocra, &accumulator);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1024);
    ASSERT_EQ(ocra, 124U);
    ASSERT_EQ(accumulator, 124U);
}

TEST(timer_8_bit_async_async_driver_tests, test_find_closest_prescaler_function)
{
    timer_error_t err = TIMER_ERROR_OK;
    uint32_t clock_freq = 16'000'000;
    uint32_t target_freq = 1'000'000;

    timer_8_bit_async_prescaler_selection_t prescaler = TIMER8BIT_ASYNC_CLK_PRESCALER_1;
    err = timer_8_bit_async_compute_closest_prescaler(&clock_freq, &target_freq, &prescaler);
    ASSERT_EQ(err, TIMER_ERROR_OK);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);

    target_freq = 1'000;
    err = timer_8_bit_async_compute_closest_prescaler(&clock_freq, &target_freq, &prescaler);
    ASSERT_EQ(err, TIMER_ERROR_OK);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_64);


    target_freq = 3'000;
    err = timer_8_bit_async_compute_closest_prescaler(&clock_freq, &target_freq, &prescaler);
    ASSERT_EQ(err, TIMER_ERROR_OK);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_32);

    target_freq = 5'000;
    err = timer_8_bit_async_compute_closest_prescaler(&clock_freq, &target_freq, &prescaler);
    ASSERT_EQ(err, TIMER_ERROR_OK);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_32);

    clock_freq = 8'000'000;
    target_freq = 440;
    err = timer_8_bit_async_compute_closest_prescaler(&clock_freq, &target_freq, &prescaler);
    ASSERT_EQ(err, TIMER_ERROR_OK);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_128);

    clock_freq = 16'000'000;
    target_freq = 1;
    err = timer_8_bit_async_compute_closest_prescaler(&clock_freq, &target_freq, &prescaler);
    ASSERT_EQ(err, TIMER_ERROR_OK);
    ASSERT_EQ(prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1024);
}


int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}