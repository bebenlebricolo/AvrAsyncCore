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

#include <string.h>
#include <limits.h>

#include "config.h"
#include "timebase.h"
#include "timebase_internal.h"
#include "timer_8_bit_stub.h"
#include "timer_8_bit_async_stub.h"
#include "timer_16_bit_stub.h"


class TimebaseModuleBasicConfig : public ::testing::Test
{
public:
    void SetUp(void) override
    {
        timer_8_bit_stub_reset();
        timer_8_bit_async_stub_reset();
        timer_16_bit_stub_reset();
        memset(&timebase_internal_config, 0, sizeof(timebase_internal_config));
        memset(&timebase_static_config, 0, sizeof(timebase_static_config));

        timebase_static_config[0].clock_freq = 16'000'000;
        timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_MILLISECONDS;
        timebase_static_config[0].timer.type = TIMER_ARCH_16_BIT;
        timebase_static_config[0].timer.index = 0U;
    }

    void TearDown(void) override
    {

    }
};

class TimebaseModule8BitInitialised : public TimebaseModuleBasicConfig
{
public:
    void SetUp(void)
    {
        TimebaseModuleBasicConfig::SetUp();
        timer_8_bit_stub_set_initialised(true);

        timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
        timebase_static_config[0].timer.index = 0U;

        timer_8_bit_prescaler_selection_t prescaler = TIMER8BIT_CLK_PRESCALER_64;
        uint32_t accumulator = 5U;
        uint8_t ocra = 0U;

        timer_8_bit_stub_set_next_parameters(prescaler, ocra, accumulator);

        timebase_error_t err = timebase_init(0U);
        ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    }
};

TEST_F(TimebaseModuleBasicConfig, test_compute_timer_parameters)
{
    timebase_static_config[0].clock_freq = 16'000'000;
    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_MILLISECONDS;
    timebase_static_config[0].timer.type = TIMER_ARCH_16_BIT;
    timebase_static_config[0].timer.index = 0U;

    uint16_t prescaler = 0;
    uint16_t ocr_value = 0;
    uint16_t accumulator = 0;

    timer_16_bit_stub_set_next_parameters(TIMER16BIT_CLK_PRESCALER_1, 15999U, 0U);

    timebase_error_t err = timebase_compute_timer_parameters(0U, &prescaler, &ocr_value, &accumulator);
    ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    ASSERT_EQ(0U, accumulator);
    ASSERT_EQ(prescaler, 1U);
    ASSERT_EQ(ocr_value, 15999U);

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    timebase_static_config[0].timer.index = 0U;
    timer_8_bit_stub_set_next_parameters(TIMER8BIT_CLK_PRESCALER_64, 250, 3U);
    err = timebase_compute_timer_parameters(0U, &prescaler, &ocr_value, &accumulator);
    ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    ASSERT_EQ(3U, accumulator);
    ASSERT_EQ(prescaler, 64U);
    ASSERT_EQ(ocr_value, 250U);

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT_ASYNC;
    timebase_static_config[0].timer.index = 0U;
    timer_8_bit_async_stub_set_next_parameters(TIMER8BIT_ASYNC_CLK_PRESCALER_1024, 127, 4U);
    err = timebase_compute_timer_parameters(0U, &prescaler, &ocr_value, &accumulator);
    ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    ASSERT_EQ(4U, accumulator);
    ASSERT_EQ(prescaler, 1024);
    ASSERT_EQ(ocr_value, 127U);
}

TEST_F(TimebaseModuleBasicConfig, test_compute_timer_parameters_rejects_invalid_id_and_null_pointers)
{
    uint16_t prescaler = 0U;
    uint16_t ocr_value = 0U;
    uint16_t accumulator = 0U;

    // Invalid id must be rejected before any access to timebase_static_config[id]
    timebase_error_t ret = timebase_compute_timer_parameters(TIMEBASE_MAX_MODULES, &prescaler, &ocr_value, &accumulator);
    ASSERT_EQ(TIMEBASE_ERROR_INVALID_INDEX, ret);

    // Combined invalid id + NULL output pointers: index validation takes precedence over the NULL checks
    ret = timebase_compute_timer_parameters(TIMEBASE_MAX_MODULES, nullptr, nullptr, nullptr);
    ASSERT_EQ(TIMEBASE_ERROR_INVALID_INDEX, ret);

    ret = timebase_compute_timer_parameters(0U, nullptr, &ocr_value, &accumulator);
    ASSERT_EQ(TIMEBASE_ERROR_NULL_POINTER, ret);

    ret = timebase_compute_timer_parameters(0U, &prescaler, nullptr, &accumulator);
    ASSERT_EQ(TIMEBASE_ERROR_NULL_POINTER, ret);

    ret = timebase_compute_timer_parameters(0U, &prescaler, &ocr_value, nullptr);
    ASSERT_EQ(TIMEBASE_ERROR_NULL_POINTER, ret);
}

TEST_F(TimebaseModuleBasicConfig, test_guard_wrong_parameters)
{
    {
        memset(&timebase_static_config[0], 0, sizeof(timebase_config_t));
        uint16_t * null_prescaler = nullptr;
        uint16_t * null_ocr_value = nullptr;
        uint16_t * null_accumulator = nullptr;
        auto ret = timebase_compute_timer_parameters(0U, null_prescaler, null_ocr_value, null_accumulator);
        ASSERT_EQ(ret, TIMEBASE_ERROR_NULL_POINTER);
        uint16_t prescaler = 0;
        uint16_t accumulator = 0;
        uint16_t ocr_value  = 0;

        // Forcing a wrong timer type
        timebase_static_config[0].timer.type = TIMER_ARCH_UNDEFINED;
        timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_MICROSECONDS;
        ret = timebase_compute_timer_parameters(0U, &prescaler, &ocr_value, &accumulator);
        ASSERT_EQ(ret, TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE);

        timebase_static_config[0].timer.type = TIMER_ARCH_16_BIT;
        timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_UNDEFINED;
        ret = timebase_compute_timer_parameters(0U, &prescaler, &ocr_value, &accumulator);
        ASSERT_EQ(ret, TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE);
    }
    {
        timebase_error_t ret = TIMEBASE_ERROR_OK;
        ret = timebase_init(TIMEBASE_MAX_MODULES);
        ASSERT_EQ(ret, TIMEBASE_ERROR_INVALID_INDEX);
    }
    {
        timebase_internal_config[0U].initialised = false;
        bool * null_initialised = nullptr;
        bool initialised = false;
        auto ret = timebase_is_initialised(0U, null_initialised);
        ASSERT_EQ(ret, TIMEBASE_ERROR_NULL_POINTER);

        ret = timebase_is_initialised(TIMEBASE_MAX_MODULES, &initialised);
        ASSERT_EQ(ret, TIMEBASE_ERROR_INVALID_INDEX);
    }
    {
        timebase_internal_config[0U].initialised = true;
        auto ret = timebase_deinit(TIMEBASE_MAX_MODULES);
        ASSERT_EQ(ret, TIMEBASE_ERROR_INVALID_INDEX);

        timebase_internal_config[0U].initialised = false;
        ret = timebase_deinit(0U);
        ASSERT_EQ(ret, TIMEBASE_ERROR_UNINITIALISED);
    }
    {
        uint16_t ticks = 0;
        auto ret = timebase_get_tick(0U, nullptr);
        ASSERT_EQ(ret, TIMEBASE_ERROR_NULL_POINTER);

        ret = timebase_get_tick(TIMEBASE_MAX_MODULES, &ticks);
        ASSERT_EQ(ret, TIMEBASE_ERROR_INVALID_INDEX);

        timebase_internal_config[0U].initialised = false;
        ret = timebase_get_tick(0U, &ticks);
        ASSERT_EQ(ret, TIMEBASE_ERROR_UNINITIALISED);
    }
    {
        auto ret = timebase_get_duration(nullptr, nullptr, nullptr);
        ASSERT_EQ(ret, TIMEBASE_ERROR_NULL_POINTER);
    }
    {
        uint16_t duration = 0;
        uint16_t reference = 0;

        auto ret = timebase_get_duration_now(0U,nullptr, nullptr);
        ASSERT_EQ(ret, TIMEBASE_ERROR_NULL_POINTER);

        ret = timebase_get_duration_now(TIMEBASE_MAX_MODULES, &reference, &duration);
        ASSERT_EQ(ret, TIMEBASE_ERROR_INVALID_INDEX);

        timebase_internal_config[0U].initialised = false;
        ret = timebase_get_duration_now(0U, &reference, &duration);
        ASSERT_EQ(ret, TIMEBASE_ERROR_UNINITIALISED);
    }
}

TEST_F(TimebaseModuleBasicConfig, test_compute_period_from_frequency_rejects_invalid_id_and_null_pointers)
{
    uint32_t frequency = 1000U;
    uint16_t period = 0U;

    // Invalid id must be rejected before any access to timebase_static_config[id]
    timebase_error_t ret = timebase_compute_period_from_frequency(TIMEBASE_MAX_MODULES, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(TIMEBASE_ERROR_INVALID_INDEX, ret);

    // Combined invalid id + NULL input/output pointers: index validation takes precedence over the NULL checks
    ret = timebase_compute_period_from_frequency(TIMEBASE_MAX_MODULES, nullptr, TIMEBASE_FREQUENCY_HZ, nullptr);
    ASSERT_EQ(TIMEBASE_ERROR_INVALID_INDEX, ret);

    // NULL input/output pointers must be rejected before any dereference
    ret = timebase_compute_period_from_frequency(0U, nullptr, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(TIMEBASE_ERROR_NULL_POINTER, ret);

    ret = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, nullptr);
    ASSERT_EQ(TIMEBASE_ERROR_NULL_POINTER, ret);
}

TEST_F(TimebaseModuleBasicConfig, test_compute_frequency_from_period_rejects_invalid_id_and_null_pointers)
{
    uint16_t period = 1000U;
    uint32_t frequency = 0U;

    // Invalid id must be rejected before any access to timebase_static_config[id]
    timebase_error_t ret = timebase_compute_frequency_from_period(TIMEBASE_MAX_MODULES, &period, TIMEBASE_FREQUENCY_HZ, &frequency);
    ASSERT_EQ(TIMEBASE_ERROR_INVALID_INDEX, ret);

    // Combined invalid id + NULL input/output pointers: index validation takes precedence over the NULL checks
    ret = timebase_compute_frequency_from_period(TIMEBASE_MAX_MODULES, nullptr, TIMEBASE_FREQUENCY_HZ, nullptr);
    ASSERT_EQ(TIMEBASE_ERROR_INVALID_INDEX, ret);

    // NULL input/output pointers must be rejected before any dereference
    ret = timebase_compute_frequency_from_period(0U, nullptr, TIMEBASE_FREQUENCY_HZ, &frequency);
    ASSERT_EQ(TIMEBASE_ERROR_NULL_POINTER, ret);

    ret = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_HZ, nullptr);
    ASSERT_EQ(TIMEBASE_ERROR_NULL_POINTER, ret);
}

TEST_F(TimebaseModuleBasicConfig, test_wrong_index_error_forwarding)
{
    timebase_static_config[0].clock_freq = 16'000'000;
    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_MILLISECONDS;

    // This index should break execution as this timer driver does not exist (only '0' is declared)
    timebase_static_config[0].timer.index = 1U;

    timebase_static_config[0].timer.type = TIMER_ARCH_16_BIT;
    timebase_error_t err = timebase_init(0U);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, err);

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    err = timebase_init(0U);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, err);

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT_ASYNC;
    err = timebase_init(0U);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, err);

    // Repeat this with a wrong index for timebase module this time
    timebase_static_config[0].timer.index = 0U;
    err = timebase_init(TIMEBASE_MAX_MODULES);
    ASSERT_EQ(TIMEBASE_ERROR_INVALID_INDEX, err);
}

TEST_F(TimebaseModuleBasicConfig, test_uninitialised_timer_error)
{
    timebase_static_config[0].clock_freq = 16'000'000;
    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_MILLISECONDS;
    timebase_static_config[0].timer.type = TIMER_ARCH_16_BIT;
    timebase_static_config[0].timer.index = 0U;

    timebase_error_t err = timebase_init(0U);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_UNINITIALISED, err);

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    err = timebase_init(0U);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_UNINITIALISED, err);

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT_ASYNC;
    err = timebase_init(0U);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_UNINITIALISED, err);
}

TEST_F(TimebaseModuleBasicConfig, test_init_failure_leaves_timebase_uninitialised)
{
    const timer_arch_t timer_types[] =
    {
        TIMER_ARCH_8_BIT,
        TIMER_ARCH_8_BIT_ASYNC,
        TIMER_ARCH_16_BIT,
    };
    timebase_static_config[0].timer.index = 1U;

    for (const auto timer_type : timer_types)
    {
        timebase_static_config[0].timer.type = timer_type;
        ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_init(0U));

        bool initialised = true;
        ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_is_initialised(0U, &initialised));
        ASSERT_FALSE(initialised);
    }
}

TEST_F(TimebaseModuleBasicConfig, test_setup_compute_errors_are_forwarded)
{
    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    timer_8_bit_stub_set_initialised(true);
    timer_8_bit_stub_set_compute_error(TIMER_ERROR_CONFIG);
    timebase_internal_config[0].accumulator.programmed = 5U;
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_init(0U));
    ASSERT_EQ(0U, timebase_internal_config[0].accumulator.programmed);

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT_ASYNC;
    timer_8_bit_async_stub_set_initialised(true);
    timer_8_bit_async_stub_set_compute_error(TIMER_ERROR_CONFIG);
    timebase_internal_config[0].accumulator.programmed = 5U;
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_init(0U));
    ASSERT_EQ(0U, timebase_internal_config[0].accumulator.programmed);

    timebase_static_config[0].timer.type = TIMER_ARCH_16_BIT;
    timer_16_bit_stub_set_initialised(true);
    timer_16_bit_stub_set_compute_error(TIMER_ERROR_CONFIG);
    timebase_internal_config[0].accumulator.programmed = 5U;
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_init(0U));
    ASSERT_EQ(0U, timebase_internal_config[0].accumulator.programmed);
}

TEST_F(TimebaseModuleBasicConfig, test_setup_stop_errors_are_forwarded)
{
    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    timer_8_bit_stub_set_initialised(true);
    timer_8_bit_stub_set_stop_error(TIMER_ERROR_CONFIG);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_init(0U));

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT_ASYNC;
    timer_8_bit_async_stub_set_initialised(true);
    timer_8_bit_async_stub_set_stop_error(TIMER_ERROR_CONFIG);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_init(0U));

    timebase_static_config[0].timer.type = TIMER_ARCH_16_BIT;
    timer_16_bit_stub_set_initialised(true);
    timer_16_bit_stub_set_stop_error(TIMER_ERROR_CONFIG);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_init(0U));
}

TEST_F(TimebaseModuleBasicConfig, test_compute_timer_parameters_forwards_timer_errors)
{
    uint16_t prescaler = 11U;
    uint16_t ocr_value = 22U;
    uint16_t accumulator = 33U;

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    timer_8_bit_stub_set_compute_error(TIMER_ERROR_CONFIG);
    timebase_error_t ret = timebase_compute_timer_parameters(0U, &prescaler, &ocr_value, &accumulator);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, ret);
    ASSERT_EQ(11U, prescaler);
    ASSERT_EQ(22U, ocr_value);
    ASSERT_EQ(33U, accumulator);

    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT_ASYNC;
    timer_8_bit_async_stub_set_compute_error(TIMER_ERROR_CONFIG);
    ret = timebase_compute_timer_parameters(0U, &prescaler, &ocr_value, &accumulator);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, ret);
    ASSERT_EQ(11U, prescaler);
    ASSERT_EQ(22U, ocr_value);
    ASSERT_EQ(33U, accumulator);

    timebase_static_config[0].timer.type = TIMER_ARCH_16_BIT;
    timer_16_bit_stub_set_compute_error(TIMER_ERROR_CONFIG);
    ret = timebase_compute_timer_parameters(0U, &prescaler, &ocr_value, &accumulator);
    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, ret);
    ASSERT_EQ(11U, prescaler);
    ASSERT_EQ(22U, ocr_value);
    ASSERT_EQ(33U, accumulator);
}

TEST_F(TimebaseModuleBasicConfig, test_deinit_stops_timer_and_disables_compare_interrupt)
{
    {
        timebase_internal_config[0].initialised = true;
        timebase_internal_config[0].arch = TIMER_ARCH_8_BIT;
        timebase_internal_config[0].timer_id = 0U;
        timebase_internal_config[0].tick = 9U;
        timer_8_bit_stub_set_initialised(true);
        timer_8_bit_interrupt_config_t config = {0};
        config.it_comp_match_a = true;
        config.it_comp_match_b = true;
        config.it_timer_overflow = true;
        ASSERT_EQ(TIMER_ERROR_OK, timer_8_bit_set_interrupt_config(0U, &config));

        ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_deinit(0U));
        ASSERT_EQ(1U, timer_8_bit_stub_get_stop_count());
        ASSERT_EQ(TIMER_ERROR_OK, timer_8_bit_get_interrupt_config(0U, &config));
        ASSERT_FALSE(config.it_comp_match_a);
        ASSERT_TRUE(config.it_comp_match_b);
        ASSERT_TRUE(config.it_timer_overflow);
        ASSERT_FALSE(timebase_internal_config[0].initialised);
        ASSERT_EQ(0U, timebase_internal_config[0].tick);
        timebase_interrupt_callback(0U);
        ASSERT_EQ(0U, timebase_internal_config[0].tick);
    }

    {
        timebase_internal_config[0].initialised = true;
        timebase_internal_config[0].arch = TIMER_ARCH_8_BIT_ASYNC;
        timebase_internal_config[0].timer_id = 0U;
        timebase_internal_config[0].tick = 9U;
        timer_8_bit_async_stub_set_initialised(true);
        timer_8_bit_async_interrupt_config_t config = {0};
        config.it_comp_match_a = true;
        config.it_comp_match_b = true;
        config.it_timer_overflow = true;
        ASSERT_EQ(TIMER_ERROR_OK, timer_8_bit_async_set_interrupt_config(0U, &config));

        ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_deinit(0U));
        ASSERT_EQ(1U, timer_8_bit_async_stub_get_stop_count());
        ASSERT_EQ(TIMER_ERROR_OK, timer_8_bit_async_get_interrupt_config(0U, &config));
        ASSERT_FALSE(config.it_comp_match_a);
        ASSERT_TRUE(config.it_comp_match_b);
        ASSERT_TRUE(config.it_timer_overflow);
        ASSERT_FALSE(timebase_internal_config[0].initialised);
        ASSERT_EQ(0U, timebase_internal_config[0].tick);
        timebase_interrupt_callback(0U);
        ASSERT_EQ(0U, timebase_internal_config[0].tick);
    }

    {
        timebase_internal_config[0].initialised = true;
        timebase_internal_config[0].arch = TIMER_ARCH_16_BIT;
        timebase_internal_config[0].timer_id = 0U;
        timebase_internal_config[0].tick = 9U;
        timer_16_bit_stub_set_initialised(true);
        timer_16_bit_interrupt_config_t config = {0};
        config.it_comp_match_a = true;
        config.it_comp_match_b = true;
        config.it_timer_overflow = true;
        config.it_input_capture = true;
        ASSERT_EQ(TIMER_ERROR_OK, timer_16_bit_set_interrupt_config(0U, &config));

        ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_deinit(0U));
        ASSERT_EQ(1U, timer_16_bit_stub_get_stop_count());
        ASSERT_EQ(TIMER_ERROR_OK, timer_16_bit_get_interrupt_config(0U, &config));
        ASSERT_FALSE(config.it_comp_match_a);
        ASSERT_TRUE(config.it_comp_match_b);
        ASSERT_TRUE(config.it_timer_overflow);
        ASSERT_TRUE(config.it_input_capture);
        ASSERT_FALSE(timebase_internal_config[0].initialised);
        ASSERT_EQ(0U, timebase_internal_config[0].tick);
        timebase_interrupt_callback(0U);
        ASSERT_EQ(0U, timebase_internal_config[0].tick);
    }
}

TEST_F(TimebaseModuleBasicConfig, test_deinit_errors_preserve_initialised_state)
{
    {
        timebase_internal_config[0].initialised = true;
        timebase_internal_config[0].arch = TIMER_ARCH_8_BIT;
        timebase_internal_config[0].timer_id = 0U;
        timebase_internal_config[0].tick = 7U;
        timer_8_bit_stub_set_initialised(true);
        timer_8_bit_stub_set_stop_error(TIMER_ERROR_CONFIG);

        ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_deinit(0U));
        ASSERT_TRUE(timebase_internal_config[0].initialised);
        ASSERT_EQ(7U, timebase_internal_config[0].tick);
        ASSERT_EQ(1U, timer_8_bit_stub_get_stop_count());
    }

    {
        timebase_internal_config[0].initialised = true;
        timebase_internal_config[0].arch = TIMER_ARCH_8_BIT_ASYNC;
        timebase_internal_config[0].timer_id = 0U;
        timebase_internal_config[0].tick = 7U;
        timer_8_bit_async_stub_set_initialised(true);
        timer_8_bit_async_stub_set_stop_error(TIMER_ERROR_CONFIG);

        ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_deinit(0U));
        ASSERT_TRUE(timebase_internal_config[0].initialised);
        ASSERT_EQ(7U, timebase_internal_config[0].tick);
        ASSERT_EQ(1U, timer_8_bit_async_stub_get_stop_count());
    }

    {
        timebase_internal_config[0].initialised = true;
        timebase_internal_config[0].arch = TIMER_ARCH_16_BIT;
        timebase_internal_config[0].timer_id = 0U;
        timebase_internal_config[0].tick = 7U;
        timer_16_bit_stub_set_initialised(true);
        timer_16_bit_stub_set_stop_error(TIMER_ERROR_CONFIG);

        ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_deinit(0U));
        ASSERT_TRUE(timebase_internal_config[0].initialised);
        ASSERT_EQ(7U, timebase_internal_config[0].tick);
        ASSERT_EQ(1U, timer_16_bit_stub_get_stop_count());
    }

    timebase_internal_config[0].initialised = true;
    timebase_internal_config[0].arch = TIMER_ARCH_UNDEFINED;
    timebase_internal_config[0].tick = 7U;
    ASSERT_EQ(TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE, timebase_deinit(0U));
    ASSERT_TRUE(timebase_internal_config[0].initialised);
    ASSERT_EQ(7U, timebase_internal_config[0].tick);
}

TEST_F(TimebaseModuleBasicConfig, test_reinit_validation_errors_preserve_previous_instance)
{
    timer_8_bit_stub_set_initialised(true);
    timer_8_bit_stub_set_next_parameters(TIMER8BIT_CLK_PRESCALER_64, 25U, 3U);
    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_init(0U));
    timebase_internal_config[0].tick = 42U;

    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_UNDEFINED;
    timebase_static_config[0].timer.type = TIMER_ARCH_16_BIT;
    timebase_static_config[0].timer.index = 1U;
    ASSERT_EQ(TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE, timebase_init(0U));

    bool initialised = false;
    ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_is_initialised(0U, &initialised));
    ASSERT_TRUE(initialised);
    ASSERT_EQ(42U, timebase_internal_config[0].tick);
    ASSERT_EQ(TIMER_ARCH_8_BIT, timebase_internal_config[0].arch);
    ASSERT_EQ(0U, timebase_internal_config[0].timer_id);
    ASSERT_EQ(3U, timebase_internal_config[0].accumulator.programmed);

    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_MILLISECONDS;
    timebase_static_config[0].timer.type = TIMER_ARCH_UNDEFINED;
    ASSERT_EQ(TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE, timebase_init(0U));
    ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_is_initialised(0U, &initialised));
    ASSERT_TRUE(initialised);
    ASSERT_EQ(42U, timebase_internal_config[0].tick);
    ASSERT_EQ(TIMER_ARCH_8_BIT, timebase_internal_config[0].arch);
    ASSERT_EQ(0U, timebase_internal_config[0].timer_id);

    ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_deinit(0U));
    ASSERT_EQ(2U, timer_8_bit_stub_get_stop_count());
}

TEST_F(TimebaseModuleBasicConfig, test_deinit_rejects_uninitialised_underlying_timer)
{
    timebase_internal_config[0].initialised = true;
    timebase_internal_config[0].arch = TIMER_ARCH_8_BIT;
    timebase_internal_config[0].timer_id = 0U;
    timebase_internal_config[0].tick = 7U;

    ASSERT_EQ(TIMEBASE_ERROR_TIMER_ERROR, timebase_deinit(0U));
    ASSERT_TRUE(timebase_internal_config[0].initialised);
    ASSERT_EQ(7U, timebase_internal_config[0].tick);
    ASSERT_EQ(1U, timer_8_bit_stub_get_stop_count());
}

TEST_F(TimebaseModuleBasicConfig, test_timer_initialisation)
{
    timer_8_bit_stub_set_initialised(true);
    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    timebase_static_config[0].timer.index = 0U;

    timer_8_bit_prescaler_selection_t prescaler = TIMER8BIT_CLK_PRESCALER_64;
    uint32_t accumulator = 5U;
    uint8_t ocra = 0U;

    timer_8_bit_stub_set_next_parameters(prescaler, ocra, accumulator);

    timebase_error_t err = timebase_init(0U);
    ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    timer_8_bit_config_t driver_config;
    memset(&driver_config, 0, sizeof(timer_8_bit_config_t));

    timer_8_bit_stub_get_driver_configuration(&driver_config);
    ASSERT_EQ(driver_config.timing_config.ocra_val, ocra);
    ASSERT_EQ(driver_config.timing_config.prescaler, prescaler);
    ASSERT_EQ(accumulator, timebase_internal_config[0].accumulator.programmed);
    ASSERT_EQ(0U, timebase_internal_config[0].accumulator.running);
}

TEST_F(TimebaseModuleBasicConfig, test_tick_wrap_from_interrupt_callback)
{
    timebase_internal_config[0].initialised = true;
    timebase_internal_config[0].accumulator.programmed = 0U;
    timebase_internal_config[0].accumulator.running = 0U;
    timebase_internal_config[0].tick = USHRT_MAX;

    timebase_interrupt_callback(0U);

    uint16_t tick = 1U;
    ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_get_tick(0U, &tick));
    ASSERT_EQ(0U, tick);

    // Host tests check functional behavior only, not AVR interrupt exclusion
}

TEST_F(TimebaseModuleBasicConfig, test_interrupt_callback_uses_programmed_accumulator)
{
    timebase_internal_config[0].initialised = true;
    timebase_internal_config[0].accumulator.programmed = 2U;
    timebase_internal_config[0].accumulator.running = 0U;
    timebase_internal_config[0].tick = 0U;

    // A programmed value of 2 produces one tick every three compare interrupts
    for (uint8_t interrupt = 1U; interrupt <= 6U; interrupt++)
    {
        timebase_interrupt_callback(0U);
        ASSERT_EQ(interrupt % 3U, timebase_internal_config[0].accumulator.running);
        ASSERT_EQ(interrupt / 3U, timebase_internal_config[0].tick);
    }
}

TEST_F(TimebaseModuleBasicConfig, test_interrupt_callback_uses_timebase_id_and_rejects_invalid_id)
{
    timebase_internal_config[0].initialised = true;
    timebase_internal_config[0].accumulator.programmed = 0U;
    timebase_internal_config[0].tick = 10U;
    timebase_internal_config[1].initialised = true;
    timebase_internal_config[1].accumulator.programmed = 0U;
    timebase_internal_config[1].tick = 20U;

    timebase_interrupt_callback(1U);
    ASSERT_EQ(10U, timebase_internal_config[0].tick);
    ASSERT_EQ(21U, timebase_internal_config[1].tick);

    timebase_interrupt_callback(TIMEBASE_MAX_MODULES);
    ASSERT_EQ(10U, timebase_internal_config[0].tick);
    ASSERT_EQ(21U, timebase_internal_config[1].tick);

    timebase_internal_config[1].initialised = false;
    timebase_interrupt_callback(1U);
    ASSERT_EQ(21U, timebase_internal_config[1].tick);
}

TEST_F(TimebaseModule8BitInitialised, test_ticks_and_durations)
{
    uint16_t tick = 0;
    uint16_t duration = 0;
    uint16_t reference = 153U;
    timebase_internal_config[0U].tick = 1652U;

    timebase_error_t err = timebase_get_tick(0U, &tick);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(tick, timebase_internal_config[0U].tick);

    err = timebase_get_duration(&reference, &tick, &duration);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(duration, timebase_internal_config[0U].tick - reference);

    err = timebase_get_duration_now(0U, &reference, &duration);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(duration, timebase_internal_config[0U].tick - reference);

    // Overflowing case
    timebase_internal_config[0U].tick = 356;
    reference = 12563;
    err = timebase_get_duration_now(0U, &reference, &duration);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(53329U, duration);
}

TEST_F(TimebaseModuleBasicConfig, test_duration_wrap_uses_full_counter_range)
{
    uint16_t reference = USHRT_MAX;
    uint16_t new_tick = 0U;
    uint16_t duration = 0U;

    timebase_error_t err = timebase_get_duration(&reference, &new_tick, &duration);
    ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    ASSERT_EQ(1U, duration);

    reference = 2U;
    new_tick = 1U;
    err = timebase_get_duration(&reference, &new_tick, &duration);
    ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    ASSERT_EQ(USHRT_MAX, duration);
}

TEST_F(TimebaseModule8BitInitialised, test_period_from_frequency_calculations)
{
    uint32_t frequency = 1000;
    uint16_t period = 0;
    timebase_error_t err = TIMEBASE_ERROR_OK;
    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(err, TIMEBASE_ERROR_FREQUENCY_TOO_HIGH);
    ASSERT_EQ(period, 0);

    timebase_static_config[0].clock_freq = 16'000'000;
    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_MICROSECONDS;
    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    timebase_static_config[0].timer.index = 0U;

    err = timebase_init(0U);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(period, 1000U);

    // What about singing a song ?
    frequency = 440;
    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(period, 2272);

    frequency = 880;
    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(period, 1136);

    // Trying with custom frequencies as well
    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_CUSTOM;
    timebase_static_config[0].custom_target_freq = 44'000UL;
    err = timebase_init(0U);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);

    frequency = 880;
    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(period, 50);

    // Highest pitched 'E' hearable by humans
    frequency = 21'098;
    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(period, 2);
}

TEST_F(TimebaseModuleBasicConfig, test_period_from_frequency_rejects_zero)
{
    uint32_t frequency = 0U;
    uint16_t period = 123U;

    timebase_error_t err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(TIMEBASE_ERROR_FREQUENCY_TOO_LOW, err);
    ASSERT_EQ(123U, period);

    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_MILLI_HZ, &period);
    ASSERT_EQ(TIMEBASE_ERROR_FREQUENCY_TOO_LOW, err);
    ASSERT_EQ(123U, period);

    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_UNDEFINED;
    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE, err);
    ASSERT_EQ(123U, period);
}

TEST_F(TimebaseModuleBasicConfig, test_period_from_frequency_checks_output_range)
{
    uint32_t frequency = 1U;
    uint16_t period = 0U;
    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_CUSTOM;

    timebase_static_config[0].custom_target_freq = USHRT_MAX;
    timebase_error_t err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    ASSERT_EQ(USHRT_MAX, period);

    timebase_static_config[0].custom_target_freq = (uint32_t) USHRT_MAX + 1UL;
    period = 123U;
    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_HZ, &period);
    ASSERT_EQ(TIMEBASE_ERROR_FREQUENCY_TOO_LOW, err);
    ASSERT_EQ(123U, period);

    // The intermediate product overflows 32 bits, but the final period is representable
    timebase_static_config[0].custom_target_freq = UINT32_MAX;
    frequency = UINT32_MAX;
    err = timebase_compute_period_from_frequency(0U, &frequency, TIMEBASE_FREQUENCY_MILLI_HZ, &period);
    ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    ASSERT_EQ(1000U, period);
}

TEST_F(TimebaseModule8BitInitialised, test_frequency_from_period_calculations)
{
    uint32_t frequency = 0;
    uint16_t period = 0;
    timebase_error_t err = TIMEBASE_ERROR_OK;

    // A null period shall be rejected, this is not a valid frequency
    err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_HZ, &frequency);
    ASSERT_EQ(err, TIMEBASE_ERROR_FREQUENCY_TOO_HIGH);

    timebase_static_config[0].clock_freq = 16'000'000;
    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_MICROSECONDS;
    timebase_static_config[0].timer.type = TIMER_ARCH_8_BIT;
    timebase_static_config[0].timer.index = 0U;

    err = timebase_init(0U);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);

    // A single microsecond tick period gives a 1 MHz frequency
    period = 1U;
    err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_HZ, &frequency);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(frequency, 1000000U);

    // 1000 ticks of a microsecond based timebase is a 1 kHz frequency
    period = 1000U;
    err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_HZ, &frequency);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(frequency, 1000U);

    // Sub-Hz frequencies need the milli-Hz unit to be resolved without floating point arithmetic
    // Note : 2272 microsecond ticks is the truncated period of a 440 Hz frequency, so the round-trip
    // conversion resolves a slightly higher frequency (440.14 Hz)
    period = 2272U;
    err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_MILLI_HZ, &frequency);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(frequency, 440140U);

    // Trying with custom frequencies as well
    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_CUSTOM;
    timebase_static_config[0].custom_target_freq = 44'000UL;
    err = timebase_init(0U);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);

    period = 50U;
    err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_HZ, &frequency);
    ASSERT_EQ(err, TIMEBASE_ERROR_OK);
    ASSERT_EQ(frequency, 880U);
}

TEST_F(TimebaseModuleBasicConfig, test_frequency_from_period_checks_output_range)
{
    uint32_t frequency = 123U;
    uint16_t period = 1000U;
    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_CUSTOM;
    timebase_static_config[0].custom_target_freq = 5'000'000UL;

    // The intermediate product overflows 32 bits, but the final frequency is representable
    timebase_error_t err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_MILLI_HZ, &frequency);
    ASSERT_EQ(TIMEBASE_ERROR_OK, err);
    ASSERT_EQ(5'000'000U, frequency);

    period = 1U;
    timebase_static_config[0].custom_target_freq = UINT32_MAX;
    frequency = 123U;
    err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_MILLI_HZ, &frequency);
    ASSERT_EQ(TIMEBASE_ERROR_FREQUENCY_TOO_HIGH, err);
    ASSERT_EQ(123U, frequency);

    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_SECONDS;
    period = USHRT_MAX;
    err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_HZ, &frequency);
    ASSERT_EQ(TIMEBASE_ERROR_FREQUENCY_TOO_LOW, err);
    ASSERT_EQ(123U, frequency);

    timebase_static_config[0].timescale = TIMEBASE_TIMESCALE_UNDEFINED;
    period = 0U;
    err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_HZ, &frequency);
    ASSERT_EQ(TIMEBASE_ERROR_FREQUENCY_TOO_HIGH, err);
    ASSERT_EQ(123U, frequency);

    period = 1U;
    err = timebase_compute_frequency_from_period(0U, &period, TIMEBASE_FREQUENCY_HZ, &frequency);
    ASSERT_EQ(TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE, err);
    ASSERT_EQ(123U, frequency);
}


int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}