#include <gtest/gtest.h>

#include "pwm.h"
#include "timebase.h"
#include "timebase_stub.h"

#include "io_stub.h"

#include "timer_8_bit.h"
#include "timer_8_bit_stub.h"

#include "timer_16_bit.h"
#include "timer_16_bit_stub.h"

#include "timer_8_bit_async.h"
#include "timer_8_bit_async_stub.h"


/**
 * @brief Global PWM test suite class
 * It will be used to test mixed configurations
 */
class PwmModuleTestSuite : public ::testing::Test
{
public:
    void SetUp(void) override
    {
        pwm_soft_reset_state_for_tests();
    }

    void TearDown(void) override
    {
        timer_8_bit_stub_reset();
        timer_16_bit_stub_reset();
        timer_8_bit_async_stub_reset();
    }
};

/**
 * @brief Test suite dedicated to test 8 bit timers wrapping by PWM module specifically
 */
class PwmModule8BitTimerTestSuite : public ::testing::Test
{
public:
    void SetUp(void) override
    {
    }

    void TearDown(void) override
    {
        timer_8_bit_stub_reset();
    }
};

/**
 * @brief Test suite dedicated to test 8 bit timers wrapping by PWM module specifically
 */
class PwmModule8BitAsyncTimerTestSuite : public ::testing::Test
{
public:
    void SetUp(void) override
    {
    }

    void TearDown(void) override
    {
        timer_8_bit_async_stub_reset();
    }
};

/**
 * @brief Test suite dedicated to test 8 bit timers wrapping by PWM module specifically
 */
class PwmModule16BitTimerTestSuite : public ::testing::Test
{
public:
    void SetUp(void) override
    {
    }

    void TearDown(void) override
    {
        timer_16_bit_stub_reset();
    }
};

TEST_F(PwmModuleTestSuite, test_single_hard_config)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    pwm_error_t error = PWM_ERROR_OK;

    //Should return a PWM_ERR_CONFIG as underlying timers are not initialised yet
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_CONFIG, error);

    // Init the timer_8_bit beforehand
    timer_8_bit_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);

}

TEST_F(PwmModuleTestSuite, test_single_soft_init)
{
    // Rewriting parts of pwm_config
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;

    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    pwm_error_t error = PWM_ERROR_OK;

    // Should not return an error config, as the
    // pwm_config does not contain hardware configuration anymore
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_CONFIG, error);

    timer_8_bit_stub_set_initialised(true);

    // Forcing this timer to started state
    timer_8_bit_stub_get_config()->started = true;

    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);
    // Timer should be forcibly stopped at this point
    ASSERT_FALSE(timer_8_bit_stub_get_config()->started);

}

TEST_F(PwmModuleTestSuite, test_init_maps_hard_failures_to_config)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    timer_8_bit_stub_set_initialised(true);
    ASSERT_EQ(PWM_ERROR_OK, pwm_init());

    pwm_config.hard[0].arch = (timer_arch_t) 0xFFU;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_init());

    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    ASSERT_EQ(PWM_ERROR_OK, pwm_init());
}

TEST_F(PwmModuleTestSuite, config_single_null_pointers_rejected)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    pwm_props_t properties =
    {
        .frequency = 1 MHz,
        .duty_cycle = 50U,
        .pol = PWM_POLARITY_NORMAL
    };
    const uint32_t cpu_freq = 16 MHz;

    // NULL pointers are rejected before any dispatch, so no timer or
    // timebase initialisation is required to reach the check
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_config_single(0U, PWM_TYPE_HARDWARE, nullptr, &cpu_freq));
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, nullptr));
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_config_single(0U, PWM_TYPE_SOFTWARE, nullptr, &cpu_freq));
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, nullptr));

    // Index validation takes precedence over NULL pointer rejection
    EXPECT_EQ(PWM_ERROR_INDEX_OUT_OF_RANGE, pwm_config_single(PWM_MAX_HARD_INSTANCES, PWM_TYPE_HARDWARE, nullptr, nullptr));
    EXPECT_EQ(PWM_ERROR_INDEX_OUT_OF_RANGE, pwm_config_single(PWM_MAX_SOFT_INSTANCES, PWM_TYPE_SOFTWARE, nullptr, nullptr));

    // NULL pointers take precedence over invalid configuration values
    const uint32_t null_clock = 0U;
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_config_single(0U, PWM_TYPE_HARDWARE, nullptr, &null_clock));
}

TEST_F(PwmModuleTestSuite, probe_config_null_pointers_rejected)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    pwm_props_t properties =
    {
        .frequency = 1 MHz,
        .duty_cycle = 50U,
        .pol = PWM_POLARITY_NORMAL
    };
    const uint32_t cpu_freq = 16 MHz;

    // NULL pointers are rejected before any dispatch, so no timer or
    // timebase initialisation is required to reach the check
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_probe_config(0U, PWM_TYPE_HARDWARE, nullptr, &cpu_freq));
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &properties, nullptr));
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_probe_config(0U, PWM_TYPE_SOFTWARE, nullptr, &cpu_freq));
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_probe_config(0U, PWM_TYPE_SOFTWARE, &properties, nullptr));

    // Index validation takes precedence over NULL pointer rejection
    EXPECT_EQ(PWM_ERROR_INDEX_OUT_OF_RANGE, pwm_probe_config(PWM_MAX_HARD_INSTANCES, PWM_TYPE_HARDWARE, nullptr, nullptr));
    EXPECT_EQ(PWM_ERROR_INDEX_OUT_OF_RANGE, pwm_probe_config(PWM_MAX_SOFT_INSTANCES, PWM_TYPE_SOFTWARE, nullptr, nullptr));

    // NULL pointers take precedence over invalid configuration values
    const uint32_t null_clock = 0U;
    EXPECT_EQ(PWM_ERROR_NULL_POINTER, pwm_probe_config(0U, PWM_TYPE_HARDWARE, nullptr, &null_clock));
}

TEST_F(PwmModuleTestSuite, single_8_bit_pwm_hard_configuration_waveforms)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    // Setting up a software PWM
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;

    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_8_bit beforehand
    timer_8_bit_stub_set_initialised(true);

    // Init the timer_8_bit beforehand
    timer_8_bit_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);

    pwm_props_t properties =
    {
        .frequency = 1 MHz,
        .duty_cycle = 50U,
        .pol = PWM_POLARITY_INVERTED
    };
    const uint32_t cpu_freq = 1 MHz;

    // Normal Waveform generation should return an error, this pwm module does not want
    // to interfere with other components using Timers, such as a timebase for instance.
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_NORMAL);
    error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);

    // Same goes for CTC mode
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_CTC);
    error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);


    // Check that all 4 waveform modes are correct
    const timer_8_bit_waveform_generation_t valid_modes[] =
    {
        TIMER8BIT_WG_PWM_FAST_FULL_RANGE,
        TIMER8BIT_WG_PWM_FAST_OCRA_MAX,
        TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE,
        TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX,
    };

    // Select a valid waveform generation mode
    for (const auto mode : valid_modes)
    {
        (void) timer_8_bit_set_waveform_generation(0U, mode);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        EXPECT_EQ(PWM_ERROR_OK, error);
    }

    // Start the timer
    ASSERT_FALSE(timer_8_bit_stub_get_config()->started);
    error = pwm_start(0U, PWM_TYPE_HARDWARE);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_TRUE(timer_8_bit_stub_get_config()->started);

    // Check that timer is indeed stopped
    error = pwm_stop(0U, PWM_TYPE_HARDWARE);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_FALSE(timer_8_bit_stub_get_config()->started);
}

TEST_F(PwmModuleTestSuite, single_8_bit_async_pwm_hard_configuration)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    // Setting up a software PWM
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;

    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_8_bit beforehand
    timer_8_bit_async_stub_set_initialised(true);

    // Init the timer_8_bit beforehand
    timer_8_bit_async_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);

    pwm_props_t properties =
    {
        .frequency = 1 MHz,
        .duty_cycle = 50U,
        .pol = PWM_POLARITY_INVERTED
    };
    const uint32_t cpu_freq = 1 MHz;

    // Normal Waveform generation should return an error, this pwm module does not want
    // to interfere with other components using Timers, such as a timebase for instance.
    (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_NORMAL);
    error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);

    // Same goes for CTC mode
    (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_CTC);
    error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);


    // Check that all 4 waveform modes are correct
    const timer_8_bit_async_waveform_generation_t valid_modes[] =
    {
        TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE,
        TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX,
        TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE,
        TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX,
    };

    // Select a valid waveform generation mode
    for (const auto mode : valid_modes)
    {
        (void) timer_8_bit_async_set_waveform_generation(0U, mode);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        EXPECT_EQ(PWM_ERROR_OK, error);
    }

    // Start the timer
    ASSERT_FALSE(timer_8_bit_async_stub_get_config()->started);
    error = pwm_start(0U, PWM_TYPE_HARDWARE);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_TRUE(timer_8_bit_async_stub_get_config()->started);

    // Check that timer is indeed stopped
    error = pwm_stop(0U, PWM_TYPE_HARDWARE);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_FALSE(timer_8_bit_async_stub_get_config()->started);
}

TEST_F(PwmModuleTestSuite, single_16_bit_pwm_hard_configuration)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    // Setting up a software PWM
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;

    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_16_bit beforehand
    timer_16_bit_stub_set_initialised(true);

    // Init the timer_16_bit beforehand
    timer_16_bit_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);

    pwm_props_t properties =
    {
        .frequency = 1 MHz,
        .duty_cycle = 50U,
        .pol = PWM_POLARITY_INVERTED
    };
    const uint32_t cpu_freq = 16 MHz;

    // Normal Waveform generation should return an error, this pwm module does not want
    // to interfere with other components using Timers, such as a timebase for instance.
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_NORMAL);
    error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);

    // Same goes for CTC mode
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_CTC_ICR_MAX);
    error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);

    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_CTC_OCRA_MAX);
    error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);


    // Check that all 4 waveform modes are correct
    const timer_16_bit_waveform_generation_t valid_modes[] =
    {
        TIMER16BIT_WG_PWM_FAST_10_bit_FULL_RANGE,
        TIMER16BIT_WG_PWM_FAST_9_bit_FULL_RANGE,
        TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE,
        TIMER16BIT_WG_PWM_FAST_ICR_MAX,
        TIMER16BIT_WG_PWM_FAST_OCRA_MAX, // Error

        TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX,
        TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX, //Error

        TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE,
        TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE,
        TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE,
        TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX,
        TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX, // Error
    };

    // Select a valid waveform generation mode
    for (const auto mode : valid_modes)
    {
        (void) timer_16_bit_set_waveform_generation(0U, mode);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        EXPECT_EQ(PWM_ERROR_OK, error);
    }

    // Start the timer
    ASSERT_FALSE(timer_16_bit_stub_get_config()->started);
    error = pwm_start(0U, PWM_TYPE_HARDWARE);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_TRUE(timer_16_bit_stub_get_config()->started);

    // Check that timer is indeed stopped
    error = pwm_stop(0U, PWM_TYPE_HARDWARE);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_FALSE(timer_16_bit_stub_get_config()->started);
}

// #################################################################
// ######## Hardware timers behavioral testing starts here #########
// #################################################################

TEST_F(PwmModule8BitTimerTestSuite, unit_a_behavioral_testing)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_8_bit beforehand
    timer_8_bit_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);


    // Checking Pwm Fast Full Range behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_FULL_RANGE);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_NORMAL);     // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, (cpu_freq / (timer_8_bit_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_8_BIT + 1)))); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_NORMAL);   // unchanged
        timer_8_bit_stub_reset();
        timer_8_bit_stub_set_initialised(true);
    }

    // Checking Pwm Phase Correct Full Range behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_NORMAL);     // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
        ASSERT_EQ(properties.frequency, (cpu_freq / (timer_8_bit_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_8_BIT))); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_NORMAL);   // unchanged

        timer_8_bit_stub_reset();
        timer_8_bit_stub_set_initialised(true);
    }

    // Checking Pwm Fast Mode OCRA Max behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_OCRA_MAX);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_TOGGLE_OCnX); // Switched to toggling pin, frequency halved (or compensated)
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_NORMAL);      // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 7U); // 1MHz frequency with 50% duty cycle (pin toggled, so ocra halved)

        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

        timer_8_bit_stub_reset();
        timer_8_bit_stub_set_initialised(true);
    }

    // Checking Pwm Phase Correct OCRA Max behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_TOGGLE_OCnX); // Switched to toggling pin, frequency halved (or compensated)
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_NORMAL);      // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_1);
        // In Phase correct PWM mode, the counter reaches the OCRA register once per period,
        // so the toggling output pin needs two full periods to complete a single cycle
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 4U); // 16 MHz / (2 * 2 * 1 * 1 MHz)

        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

        timer_8_bit_stub_reset();
        timer_8_bit_stub_set_initialised(true);
    }
}

TEST_F(PwmModule8BitTimerTestSuite, unit_b_behavioral_testing)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_8_bit beforehand
    timer_8_bit_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);


    // Checking Pwm Fast Full Range behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_FULL_RANGE);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_NORMAL);     // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocrb, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
        ASSERT_EQ(properties.duty_cycle, 25U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, (cpu_freq / (timer_8_bit_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_8_BIT + 1)))); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        timer_8_bit_stub_reset();
        timer_8_bit_stub_set_initialised(true);
    }

    // Checking Pwm Phase Correct Full Range behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_NORMAL);     // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocrb, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
        ASSERT_EQ(properties.frequency, (cpu_freq / (timer_8_bit_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_8_BIT))); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value

        timer_8_bit_stub_reset();
        timer_8_bit_stub_set_initialised(true);
    }

    // Checking Pwm Fast Mode OCRA Max behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_OCRA_MAX);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 15U);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocrb, (properties.duty_cycle * timer_8_bit_stub_get_config()->ocra) / 100U);

        ASSERT_EQ(properties.duty_cycle, 25U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value

        timer_8_bit_stub_reset();
        timer_8_bit_stub_set_initialised(true);
    }

    // Checking Pwm Phase Correct OCRA Max behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 8U); // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocrb, (properties.duty_cycle * timer_8_bit_stub_get_config()->ocra) / 100U);

        ASSERT_EQ(properties.duty_cycle, 25U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value

        timer_8_bit_stub_reset();
        timer_8_bit_stub_set_initialised(true);
    }
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, unit_a_behavioral_testing)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_8_bit beforehand
    timer_8_bit_async_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);


    // Checking Pwm Fast Full Range behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_NORMAL);     // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, (cpu_freq / (timer_8_bit_async_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_8_BIT + 1)))); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_NORMAL);   // unchanged
        timer_8_bit_async_stub_reset();
        timer_8_bit_async_stub_set_initialised(true);
    }

    // Checking Pwm Phase Correct Full Range behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_NORMAL);     // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
        ASSERT_EQ(properties.frequency, (cpu_freq / (timer_8_bit_async_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_8_BIT))); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_NORMAL);   // unchanged

        timer_8_bit_async_stub_reset();
        timer_8_bit_async_stub_set_initialised(true);
    }

    // Checking Pwm Fast Mode OCRA Max behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_TOGGLE_OCnX); // Switched to toggling pin, frequency halved (or compensated)
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_NORMAL);      // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, 7U); // 1MHz frequency with 50% duty cycle (pin toggled, so ocra halved)

        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

        timer_8_bit_async_stub_reset();
        timer_8_bit_async_stub_set_initialised(true);
    }

    // Checking Pwm Phase Correct OCRA Max behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_TOGGLE_OCnX); // Switched to toggling pin, frequency halved (or compensated)
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_NORMAL);      // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
        // In Phase correct PWM mode, the counter reaches the OCRA register once per period,
        // so the toggling output pin needs two full periods to complete a single cycle
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, 4U); // 16 MHz / (2 * 2 * 1 * 1 MHz)

        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

        timer_8_bit_async_stub_reset();
        timer_8_bit_async_stub_set_initialised(true);
    }
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, unit_b_behavioral_testing)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_8_bit beforehand
    timer_8_bit_async_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);


    // Checking Pwm Fast Full Range behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_NORMAL);     // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocrb, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
        ASSERT_EQ(properties.duty_cycle, 25U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, (cpu_freq / (timer_8_bit_async_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_8_BIT + 1)))); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        timer_8_bit_async_stub_reset();
        timer_8_bit_async_stub_set_initialised(true);
    }

    // Checking Pwm Phase Correct Full Range behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_NORMAL);     // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocrb, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
        ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
        // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
        ASSERT_EQ(properties.frequency, (cpu_freq / (timer_8_bit_async_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_8_BIT))); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value

        timer_8_bit_async_stub_reset();
        timer_8_bit_async_stub_set_initialised(true);
    }

    // Checking Pwm Fast Mode OCRA Max behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, 15U);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocrb, (properties.duty_cycle * timer_8_bit_async_stub_get_config()->ocra) / 100U);

        ASSERT_EQ(properties.duty_cycle, 25U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value

        timer_8_bit_async_stub_reset();
        timer_8_bit_async_stub_set_initialised(true);
    }

    // Checking Pwm Phase Correct OCRA Max behavior
    {
        pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        const uint32_t cpu_freq = 16 MHz;

        (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX);
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, 8U); // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocrb, (properties.duty_cycle * timer_8_bit_async_stub_get_config()->ocra) / 100U);

        ASSERT_EQ(properties.duty_cycle, 25U);  // Duty cycle is preserved
        ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

        properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_NORMAL);   // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value

        timer_8_bit_async_stub_reset();
        timer_8_bit_async_stub_set_initialised(true);
    }
}

TEST_F(PwmModule16BitTimerTestSuite, unit_a_behavioral_testing)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_16_bit beforehand
    timer_16_bit_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);


    // Checking Pwm 8 bit Full Range behavior
    {
        const uint32_t cpu_freq = 16 MHz;

        timer_16_bit_waveform_generation_t configs[2U] =
        {
            TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_NORMAL);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 0U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 0U);
            ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
            // As per datasheet, Fast PWM mode uses a single slope counter, whereas Phase correct PWM mode counts up to TOP then down to BOTTOM
            if (TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE == config)
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_8_BIT)));  // f_OCnx = f_clk_I/O / (2 * N * TOP)
            }
            else
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_8_BIT + 1)))); // Actual output frequency is updated accordingly
            }

            properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_NORMAL);   // unchanged
            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Checking Pwm 9 bit Full Range behavior
    {
        const uint32_t cpu_freq = 16 MHz;

        timer_16_bit_waveform_generation_t configs[2U] =
        {
            TIMER16BIT_WG_PWM_FAST_9_bit_FULL_RANGE,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_NORMAL);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, (properties.duty_cycle * COUNTER_MAX_VALUE_9_BIT) / 100U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 0U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 0U);
            ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
            // As per datasheet, Fast PWM mode uses a single slope counter, whereas Phase correct PWM mode counts up to TOP then down to BOTTOM
            if (TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE == config)
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_9_BIT)));   // f_OCnx = f_clk_I/O / (2 * N * TOP)
            }
            else
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_9_BIT + 1)))); // Actual output frequency is updated accordingly
            }

            properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_NORMAL);   // unchanged
            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Checking Pwm 10 bit Full Range behavior
    {
        const uint32_t cpu_freq = 16 MHz;


        timer_16_bit_waveform_generation_t configs[2U] =
        {
            TIMER16BIT_WG_PWM_FAST_10_bit_FULL_RANGE,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_NORMAL);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, (properties.duty_cycle * COUNTER_MAX_VALUE_10_BIT) / 100U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 0U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 0U);
            ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
            // As per datasheet, Fast PWM mode uses a single slope counter, whereas Phase correct PWM mode counts up to TOP then down to BOTTOM
            if (TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE == config)
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_10_BIT)));  // f_OCnx = f_clk_I/O / (2 * N * TOP)
            }
            else
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_10_BIT + 1)))); // Actual output frequency is updated accordingly
            }

            properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_NORMAL);   // unchanged
            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Checking Pwm Phase Correct Full Range behavior
    {
        const uint32_t cpu_freq = 16 MHz;


        timer_16_bit_waveform_generation_t configs[3U] =
        {
            TIMER16BIT_WG_PWM_FAST_ICR_MAX,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX,
            TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };

            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_NORMAL);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            if (TIMER16BIT_WG_PWM_FAST_ICR_MAX == config)
            {
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 7U);   // 50% * 15
                ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 15U);   // 16 MHz / (1 * 1 MHz) - 1
            }
            else
            {
                // Phase correct PWM modes are based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 4U);   // 50% * 8
                ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 8U);     // 16 MHz / (2 * 1 * 1 MHz)
            }
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 0U);

            ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
            ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

            properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_NORMAL);   // unchanged

            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Checking Pwm Fast Mode OCRA Max behavior
    {
        const uint32_t cpu_freq = 16 MHz;


        timer_16_bit_waveform_generation_t configs[3U] =
        {
            TIMER16BIT_WG_PWM_FAST_OCRA_MAX,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX,
            TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };

            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_TOGGLE_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_NORMAL);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            if (TIMER16BIT_WG_PWM_FAST_OCRA_MAX == config)
            {
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 7U);  // (16 MHz / (1 * 1 MHz) - 1) / 2
            }
            else
            {
                // In Phase correct PWM modes, the counter reaches the OCRA register once per period,
                // so the toggling output pin needs two full periods to complete a single cycle
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 4U); // 16 MHz / (2 * 2 * 1 * 1 MHz)
            }
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 0U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 0U);

            ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
            ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }
}

TEST_F(PwmModule16BitTimerTestSuite, unit_b_behavioral_testing)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_16_bit beforehand
    timer_16_bit_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);


    // Checking Pwm 8 bit Full Range behavior
    {
        const uint32_t cpu_freq = 16 MHz;

        timer_16_bit_waveform_generation_t configs[2U] =
        {
            TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, (properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 0U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 0U);
            ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
            // As per datasheet, Fast PWM mode uses a single slope counter, whereas Phase correct PWM mode counts up to TOP then down to BOTTOM
            if (TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE == config)
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_8_BIT)));  // f_OCnx = f_clk_I/O / (2 * N * TOP)
            }
            else
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_8_BIT + 1)))); // Actual output frequency is updated accordingly
            }

            properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL);   // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Checking Pwm 9 bit Full Range behavior
    {
        const uint32_t cpu_freq = 16 MHz;

        timer_16_bit_waveform_generation_t configs[2U] =
        {
            TIMER16BIT_WG_PWM_FAST_9_bit_FULL_RANGE,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 0U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, (properties.duty_cycle * COUNTER_MAX_VALUE_9_BIT) / 100U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 0U);
            ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
            // As per datasheet, Fast PWM mode uses a single slope counter, whereas Phase correct PWM mode counts up to TOP then down to BOTTOM
            if (TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE == config)
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_9_BIT)));   // f_OCnx = f_clk_I/O / (2 * N * TOP)
            }
            else
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_9_BIT + 1)))); // Actual output frequency is updated accordingly
            }

            properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL);   // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Checking Pwm 10 bit Full Range behavior
    {
        const uint32_t cpu_freq = 16 MHz;


        timer_16_bit_waveform_generation_t configs[2U] =
        {
            TIMER16BIT_WG_PWM_FAST_10_bit_FULL_RANGE,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 0U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, (properties.duty_cycle * COUNTER_MAX_VALUE_10_BIT) / 100U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 0U);
            ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
            // As per datasheet, Fast PWM mode uses a single slope counter, whereas Phase correct PWM mode counts up to TOP then down to BOTTOM
            if (TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE == config)
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * 2U * COUNTER_MAX_VALUE_10_BIT)));  // f_OCnx = f_clk_I/O / (2 * N * TOP)
            }
            else
            {
                ASSERT_EQ(properties.frequency, (cpu_freq / (timer_16_bit_stub_get_config()->prescaler * (COUNTER_MAX_VALUE_10_BIT + 1)))); // Actual output frequency is updated accordingly
            }

            properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL);   // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Checking Pwm ICR mode
    {
        const uint32_t cpu_freq = 16 MHz;


        timer_16_bit_waveform_generation_t configs[3U] =
        {
            TIMER16BIT_WG_PWM_FAST_ICR_MAX,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX,
            TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };

            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_CLEAR_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            if (TIMER16BIT_WG_PWM_FAST_ICR_MAX == config)
            {
                ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 15U);   // 16 MHz / (1 * 1 MHz) - 1
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 7U);  // 50% * 15
            }
            else
            {
                // Phase correct PWM modes are based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 8U);    // 16 MHz / (2 * 1 * 1 MHz)
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 4U);   // 50% * 8
            }
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 0U);

            ASSERT_EQ(properties.duty_cycle, 50U);  // Duty cycle is preserved
            ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

            properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL);   // unchanged

            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Checking Pwm Fast Mode OCRA Max behavior
    {
        const uint32_t cpu_freq = 16 MHz;


        timer_16_bit_waveform_generation_t configs[3U] =
        {
            TIMER16BIT_WG_PWM_FAST_OCRA_MAX,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX,
            TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX
        };

        for(const auto config : configs)
        {
            pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };

            (void) timer_16_bit_set_waveform_generation(0U, config);
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL); // Normal polarity means we want to clear pin when reaching OCR value
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_CLEAR_OCnX);     // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            if (TIMER16BIT_WG_PWM_FAST_OCRA_MAX == config)
            {
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 15U); // 16 MHz / (1 * 1 MHz) - 1
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 3U);  // 25% * 15
            }
            else
            {
                // Phase correct PWM modes are based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 8U);  // 16 MHz / (2 * 1 * 1 MHz)
                ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 2U); // 25% * 8
            }
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 0U);

            ASSERT_EQ(properties.duty_cycle, 25U);  // Duty cycle is preserved
            ASSERT_EQ(properties.frequency, 1 MHz); // Actual output frequency is updated accordingly

            properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_NORMAL);   // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_SET_OCnX); // Normal polarity means we want to clear pin when reaching OCR value

            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }
}


TEST_F(PwmModule16BitTimerTestSuite, complementary_behavioral_testing)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_16_bit beforehand
    timer_16_bit_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);

    const uint32_t cpu_freq = 16 MHz;

    // NULL pointers and out of range indexes shall be rejected
    {
        error = pwm_hard_config_complementary(nullptr, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_CONFIG, error);

        pwm_hard_compl_config_t config = { .properties = { .frequency = 1 MHz, .duty_cycle = 40U, .pol = PWM_POLARITY_NORMAL }, .timer_index = 0U, .dead_time = 10 };
        error = pwm_hard_config_complementary(&config, nullptr);
        ASSERT_EQ(PWM_ERROR_CONFIG, error);

        config.timer_index = 1U;    // Out of range : only a single hardware pwm instance is registered
        error = pwm_hard_config_complementary(&config, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_INDEX_OUT_OF_RANGE, error);
    }

    // Checking complementary behavior with ICR driven TOP values
    {
        timer_16_bit_waveform_generation_t configs[2U] =
        {
            TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX,
            TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX
        };

        for(const auto config : configs)
        {
            (void) timer_16_bit_set_waveform_generation(0U, config);
            pwm_hard_compl_config_t compl_config = { .properties = { .frequency = 1 MHz, .duty_cycle = 40U, .pol = PWM_POLARITY_NORMAL }, .timer_index = 0U, .dead_time = 10 };
            error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            // Unit A is driven using the requested polarity, unit B outputs the opposite pattern
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_CLEAR_OCnX);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_SET_OCnX);
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 8U);    // 16 MHz / (2 * 1 * 1 MHz), dual slope operation
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 3U);   // 40% * 8
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 4U);   // (40% + 10%) * 8, dead time shifts OCRnB

            // A negative dead time makes both signals overlap instead of leaving both pins low
            compl_config.dead_time = -30;
            error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 3U);   // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, 0U);   // (40% - 30%) * 8

            // Dead time shall fit within [ -duty_cycle, (100 - duty_cycle) ]
            compl_config.dead_time = 61;
            error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_CONFIG, error);

            compl_config.dead_time = -41;
            error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_CONFIG, error);

            // Inverting the polarity swaps the compare output modes of both units
            compl_config.dead_time = 10;
            compl_config.properties.pol = PWM_POLARITY_INVERTED;
            error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_SET_OCnX);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_CLEAR_OCnX);

            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Checking complementary behavior with fixed TOP values
    {
        struct
        {
            timer_16_bit_waveform_generation_t waveform;
            uint16_t top_value;
        } configs[3U] =
        {
            { TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE,   COUNTER_MAX_VALUE_8_BIT  },
            { TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE,   COUNTER_MAX_VALUE_9_BIT  },
            { TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE,  COUNTER_MAX_VALUE_10_BIT },
        };

        for(const auto config : configs)
        {
            (void) timer_16_bit_set_waveform_generation(0U, config.waveform);
            pwm_hard_compl_config_t compl_config = { .properties = { .frequency = 1 MHz, .duty_cycle = 40U, .pol = PWM_POLARITY_NORMAL }, .timer_index = 0U, .dead_time = 10 };
            error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_OK, error);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compA, TIMER16BIT_CMOD_CLEAR_OCnX);
            ASSERT_EQ(timer_16_bit_stub_get_config()->compB, TIMER16BIT_CMOD_SET_OCnX);
            ASSERT_EQ(timer_16_bit_stub_get_config()->prescaler, TIMER16BIT_CLK_PRESCALER_1);
            ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 0U);    // unchanged
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, (compl_config.properties.duty_cycle * config.top_value) / 100U);
            ASSERT_EQ(timer_16_bit_stub_get_config()->ocrb, ((compl_config.properties.duty_cycle + compl_config.dead_time) * config.top_value) / 100U);

            timer_16_bit_stub_reset();
            timer_16_bit_stub_set_initialised(true);
        }
    }

    // Complementary PWM only works with double slope configurations, all the other modes shall be rejected
    {
        timer_16_bit_waveform_generation_t configs[6U] =
        {
            TIMER16BIT_WG_NORMAL,
            TIMER16BIT_WG_CTC_ICR_MAX,
            TIMER16BIT_WG_CTC_OCRA_MAX,
            TIMER16BIT_WG_PWM_FAST_ICR_MAX,
            TIMER16BIT_WG_PWM_FAST_OCRA_MAX,
            TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX
        };

        for(const auto config : configs)
        {
            (void) timer_16_bit_set_waveform_generation(0U, config);
            pwm_hard_compl_config_t compl_config = { .properties = { .frequency = 1 MHz, .duty_cycle = 40U, .pol = PWM_POLARITY_NORMAL }, .timer_index = 0U, .dead_time = 10 };
            error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_CONFIG, error);
        }
    }
}

TEST_F(PwmModule8BitTimerTestSuite, complementary_behavioral_testing)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_8_bit beforehand
    timer_8_bit_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);

    const uint32_t cpu_freq = 16 MHz;

    // Checking complementary behavior with the fixed TOP value of the counter
    {
        (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE);
        pwm_hard_compl_config_t compl_config = { .properties = { .frequency = 1 MHz, .duty_cycle = 40U, .pol = PWM_POLARITY_NORMAL }, .timer_index = 0U, .dead_time = 10 };
        error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        // Unit A is driven using the requested polarity, unit B outputs the opposite pattern
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_CLEAR_OCnX);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_SET_OCnX);
        ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 102U);     // 40% * 255
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocrb, 127U);    // (40% + 10%) * 255, dead time shifts OCRnB

        // A negative dead time makes both signals overlap instead of leaving both pins low
        compl_config.dead_time = -30;
        error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 102U);    // unchanged
        ASSERT_EQ(timer_8_bit_stub_get_config()->ocrb, 25U);     // (40% - 30%) * 255

        // Dead time shall fit within [ -duty_cycle, (100 - duty_cycle) ]
        compl_config.dead_time = 61;
        error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_CONFIG, error);

        // Inverting the polarity swaps the compare output modes of both units
        compl_config.dead_time = 10;
        compl_config.properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compA, TIMER8BIT_CMOD_SET_OCnX);
        ASSERT_EQ(timer_8_bit_stub_get_config()->compB, TIMER8BIT_CMOD_CLEAR_OCnX);
    }

    // Complementary PWM only works with double slope configurations, all the other modes shall be rejected
    {
        timer_8_bit_waveform_generation_t configs[4U] =
        {
            TIMER8BIT_WG_NORMAL,
            TIMER8BIT_WG_CTC,
            TIMER8BIT_WG_PWM_FAST_FULL_RANGE,
            TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX
        };

        for(const auto config : configs)
        {
            (void) timer_8_bit_set_waveform_generation(0U, config);
            pwm_hard_compl_config_t compl_config = { .properties = { .frequency = 1 MHz, .duty_cycle = 40U, .pol = PWM_POLARITY_NORMAL }, .timer_index = 0U, .dead_time = 10 };
            error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_CONFIG, error);
        }
    }
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, complementary_behavioral_testing)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    pwm_error_t error = PWM_ERROR_OK;

    // Init the timer_8_bit_async beforehand
    timer_8_bit_async_stub_set_initialised(true);
    error = pwm_init();
    ASSERT_EQ(PWM_ERROR_OK, error);

    const uint32_t cpu_freq = 16 MHz;

    // Checking complementary behavior with the fixed TOP value of the counter
    {
        (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE);
        pwm_hard_compl_config_t compl_config = { .properties = { .frequency = 1 MHz, .duty_cycle = 40U, .pol = PWM_POLARITY_NORMAL }, .timer_index = 0U, .dead_time = 10 };
        error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        // Unit A is driven using the requested polarity, unit B outputs the opposite pattern
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_SET_OCnX);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, 102U);   // 40% * 255
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocrb, 127U);  // (40% + 10%) * 255, dead time shifts OCRnB

        // A negative dead time makes both signals overlap instead of leaving both pins low
        compl_config.dead_time = -30;
        error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, 102U);  // unchanged
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocrb, 25U);   // (40% - 30%) * 255

        // Dead time shall fit within [ -duty_cycle, (100 - duty_cycle) ]
        compl_config.dead_time = 61;
        error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_CONFIG, error);

        // Inverting the polarity swaps the compare output modes of both units
        compl_config.dead_time = 10;
        compl_config.properties.pol = PWM_POLARITY_INVERTED;
        error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
        ASSERT_EQ(PWM_ERROR_OK, error);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compA, TIMER8BIT_ASYNC_CMOD_SET_OCnX);
        ASSERT_EQ(timer_8_bit_async_stub_get_config()->compB, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX);
    }

    // Complementary PWM only works with double slope configurations, all the other modes shall be rejected
    {
        timer_8_bit_async_waveform_generation_t configs[4U] =
        {
            TIMER8BIT_ASYNC_WG_NORMAL,
            TIMER8BIT_ASYNC_WG_CTC,
            TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE,
            TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX
        };

        for(const auto config : configs)
        {
            (void) timer_8_bit_async_set_waveform_generation(0U, config);
            pwm_hard_compl_config_t compl_config = { .properties = { .frequency = 1 MHz, .duty_cycle = 40U, .pol = PWM_POLARITY_NORMAL }, .timer_index = 0U, .dead_time = 10 };
            error = pwm_hard_config_complementary(&compl_config, &cpu_freq);
            ASSERT_EQ(PWM_ERROR_CONFIG, error);
        }
    }
}


/**
 * @brief Software PWM event counters, used to check that callbacks are fired when expected
*/
static uint8_t rising_edge_count = 0U;
static uint8_t falling_edge_count = 0U;
static uint8_t toggled_count = 0U;
static uint8_t reset_count = 0U;

static void reset_event_counters(void)
{
    rising_edge_count = 0U;
    falling_edge_count = 0U;
    toggled_count = 0U;
    reset_count = 0U;
}

static void on_rising_edge(void)  { rising_edge_count++; }
static void on_falling_edge(void) { falling_edge_count++; }
static void on_toggled(void)      { toggled_count++; }
static void on_reset(void)        { reset_count++; }

/**
 * @brief Test suite dedicated to the software based PWM generation
*/
class PwmModuleSoftTestSuite : public ::testing::Test
{
public:
    void SetUp(void) override
    {
        reset_event_counters();
        pwm_soft_reset_state_for_tests();
    }

    void TearDown(void) override
    {
        // Clean up registered events so that they don't interfere with other test suites
        for (uint8_t i = 0U ; i < PWM_MAX_SOFT_INSTANCES ; i++)
        {
            (void) pwm_soft_clear_all_events(i);
        }
        timebase_stub_reset();
        io_stub_reset();
    }
};

TEST_F(PwmModuleSoftTestSuite, test_soft_start_requires_configuration)
{
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;
    timebase_stub_initialised = true;
    io_stub_reset();

    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_start(0U, PWM_TYPE_SOFTWARE));
    EXPECT_EQ(io_stub_get_config()->write_count, 0U);
    ASSERT_EQ(PWM_ERROR_OK, pwm_process());
    EXPECT_EQ(io_stub_get_config()->write_count, 0U);
}

TEST_F(PwmModuleSoftTestSuite, test_soft_config_rejects_zero_period)
{
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;
    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(0U);
    io_stub_reset();

    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq));
    EXPECT_EQ(io_stub_get_config()->write_count, 1U);

    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_start(0U, PWM_TYPE_SOFTWARE));
    EXPECT_EQ(io_stub_get_config()->write_count, 1U);
    ASSERT_EQ(PWM_ERROR_OK, pwm_process());
    EXPECT_EQ(io_stub_get_config()->write_count, 1U);
}

TEST_F(PwmModuleSoftTestSuite, test_soft_configuration)
{
    // Rewriting parts of pwm_config
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;

    pwm_error_t error = PWM_ERROR_OK;
    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    // Out of range indexes shall be rejected
    error = pwm_config_single(PWM_MAX_SOFT_INSTANCES, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_INDEX_OUT_OF_RANGE, error);

    // Timebase module shall be initialised before configuring a software PWM
    error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);

    timebase_stub_initialised = true;

    // Targeted io index shall be a valid one
    pwm_config.soft[0].io_index = IO_MAX_PINS;
    error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);
    pwm_config.soft[0].io_index = 0U;

    // Everything is in place, configuration shall now succeed
    timebase_stub_set_next_duration(100U);   // Software PWM period, in timebase ticks
    error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);
}

TEST_F(PwmModuleSoftTestSuite, test_soft_waveform_and_start_stop)
{
    // Rewriting parts of pwm_config
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;

    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(100U);   // Software PWM period, in timebase ticks

    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    pwm_error_t error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);

    // Each pwm_start / pwm_process call pops a single tick from the stubbed timebase
    uint16_t ticks[] = { 0U, 10U, 25U, 35U, 40U, 99U, 100U, 105U, 135U, 200U };
    timebase_stub_set_times(ticks, sizeof(ticks) / sizeof(ticks[0]));

    // pwm_config_single already validated the io transaction by writing the safe state once
    ASSERT_EQ(io_stub_get_config()->write_count, 1U);

    // Start : pin is pulled to its safe state
    error = pwm_start(0U, PWM_TYPE_SOFTWARE);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_LOW);
    ASSERT_EQ(io_stub_get_config()->write_count, 2U);

    // First part of the period : pin stays low, nothing is written
    error = pwm_process();   // tick = 10
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_LOW);
    error = pwm_process();   // tick = 25
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_LOW);
    ASSERT_EQ(io_stub_get_config()->write_count, 2U);

    // Duty cycle (30%) is reached : pin toggles, a single time
    error = pwm_process();   // tick = 35
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_HIGH);
    ASSERT_EQ(io_stub_get_config()->write_count, 3U);

    // Toggle shall not be repeated within the same period
    error = pwm_process();   // tick = 40
    ASSERT_EQ(PWM_ERROR_OK, error);
    error = pwm_process();   // tick = 99
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_HIGH);
    ASSERT_EQ(io_stub_get_config()->write_count, 3U);

    // End of the period : pin is pulled back to its safe state
    error = pwm_process();   // tick = 100
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_LOW);
    ASSERT_EQ(io_stub_get_config()->write_count, 4U);

    // A new period starts over, with the same behavior
    error = pwm_process();   // tick = 105
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_LOW);
    error = pwm_process();   // tick = 135
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_HIGH);
    error = pwm_process();   // tick = 200
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_LOW);
    ASSERT_EQ(io_stub_get_config()->write_count, 6U);

    // Stopping the software pwm pulls the pin back to its safe state ...
    error = pwm_stop(0U, PWM_TYPE_SOFTWARE);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->states[0], IO_STATE_LOW);
    ASSERT_EQ(io_stub_get_config()->write_count, 7U);

    // ... and process does not drive the pin anymore
    error = pwm_process();   // tick FIFO loops back
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(io_stub_get_config()->write_count, 7U);

    // Start / stop out of range checks
    ASSERT_EQ(pwm_start(PWM_MAX_SOFT_INSTANCES, PWM_TYPE_SOFTWARE), PWM_ERROR_INDEX_OUT_OF_RANGE);
    ASSERT_EQ(pwm_stop(PWM_MAX_SOFT_INSTANCES, PWM_TYPE_SOFTWARE), PWM_ERROR_INDEX_OUT_OF_RANGE);
}

TEST_F(PwmModuleSoftTestSuite, test_soft_events)
{
    // Rewriting parts of pwm_config
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;

    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(100U);   // Software PWM period, in timebase ticks

    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    pwm_error_t error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);

    uint16_t ticks[] = { 0U, 35U, 100U, 135U, 200U };
    timebase_stub_set_times(ticks, sizeof(ticks) / sizeof(ticks[0]));

    // Registering events with out of range indexes or unknown events shall be rejected
    ASSERT_EQ(pwm_soft_register_event(PWM_MAX_SOFT_INSTANCES, on_rising_edge, PWM_SOFT_EVENT_RISING_EDGE), PWM_ERROR_INDEX_OUT_OF_RANGE);
    ASSERT_EQ(pwm_soft_remove_event(PWM_MAX_SOFT_INSTANCES, PWM_SOFT_EVENT_RISING_EDGE), PWM_ERROR_INDEX_OUT_OF_RANGE);
    ASSERT_EQ(pwm_soft_register_event(0U, on_rising_edge, (pwm_soft_event_t) 0xFFU), PWM_ERROR_CONFIG);
    ASSERT_EQ(pwm_soft_clear_all_events(PWM_MAX_SOFT_INSTANCES), PWM_ERROR_INDEX_OUT_OF_RANGE);

    ASSERT_EQ(pwm_soft_register_event(0U, on_rising_edge, PWM_SOFT_EVENT_RISING_EDGE), PWM_ERROR_OK);
    ASSERT_EQ(pwm_soft_register_event(0U, on_falling_edge, PWM_SOFT_EVENT_FALLING_EDGE), PWM_ERROR_OK);
    ASSERT_EQ(pwm_soft_register_event(0U, on_toggled, PWM_SOFT_EVENT_TOGGLED), PWM_ERROR_OK);
    ASSERT_EQ(pwm_soft_register_event(0U, on_reset, PWM_SOFT_EVENT_RESET), PWM_ERROR_OK);

    (void) pwm_start(0U, PWM_TYPE_SOFTWARE);

    // Rising edge + toggled events are generated when the pin switches to the opposite of its safe state
    (void) pwm_process();    // tick = 35 : duty cycle reached, pin goes low -> high
    ASSERT_EQ(rising_edge_count, 1U);
    ASSERT_EQ(falling_edge_count, 0U);
    ASSERT_EQ(toggled_count, 1U);
    ASSERT_EQ(reset_count, 0U);

    // Reset + toggled events are generated when a period is achieved,
    // and the matching edge event is generated as well (high -> low transition here)
    (void) pwm_process();    // tick = 100 : end of period, pin goes high -> low
    ASSERT_EQ(rising_edge_count, 1U);
    ASSERT_EQ(falling_edge_count, 1U);
    ASSERT_EQ(toggled_count, 2U);
    ASSERT_EQ(reset_count, 1U);

    // Removing a single event stops its generation
    ASSERT_EQ(pwm_soft_remove_event(0U, PWM_SOFT_EVENT_RISING_EDGE), PWM_ERROR_OK);
    (void) pwm_process();    // tick = 135 : new period, pin goes low -> high
    ASSERT_EQ(rising_edge_count, 1U);
    ASSERT_EQ(falling_edge_count, 1U);
    ASSERT_EQ(toggled_count, 3U);

    // Clearing all events stops every generation
    ASSERT_EQ(pwm_soft_clear_all_events(0U), PWM_ERROR_OK);
    (void) pwm_process();    // tick = 200 : end of period
    ASSERT_EQ(rising_edge_count, 1U);
    ASSERT_EQ(falling_edge_count, 1U);
    ASSERT_EQ(toggled_count, 3U);
    ASSERT_EQ(reset_count, 1U);

    (void) pwm_stop(0U, PWM_TYPE_SOFTWARE);
}

TEST_F(PwmModuleSoftTestSuite, test_soft_events_inverted_safe_state)
{
    // Rewriting parts of pwm_config
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_HIGH;

    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(100U);   // Software PWM period, in timebase ticks

    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    pwm_error_t error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);

    uint16_t ticks[] = { 0U, 35U, 100U };
    timebase_stub_set_times(ticks, sizeof(ticks) / sizeof(ticks[0]));

    ASSERT_EQ(pwm_soft_register_event(0U, on_rising_edge, PWM_SOFT_EVENT_RISING_EDGE), PWM_ERROR_OK);
    ASSERT_EQ(pwm_soft_register_event(0U, on_falling_edge, PWM_SOFT_EVENT_FALLING_EDGE), PWM_ERROR_OK);

    (void) pwm_start(0U, PWM_TYPE_SOFTWARE);

    // Safe state being high, toggling generates a falling edge instead
    (void) pwm_process();    // tick = 35 : pin goes high -> low
    ASSERT_EQ(falling_edge_count, 1U);
    ASSERT_EQ(rising_edge_count, 0U);

    // Going back to the safe state generates the matching edge event (low -> high transition here)
    (void) pwm_process();    // tick = 100 : end of period, pin goes low -> high
    ASSERT_EQ(falling_edge_count, 1U);
    ASSERT_EQ(rising_edge_count, 1U);

    (void) pwm_stop(0U, PWM_TYPE_SOFTWARE);
}

TEST_F(PwmModuleSoftTestSuite, test_soft_events_no_spurious_edge_at_reset)
{
    // Rewriting parts of pwm_config
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;

    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(100U);   // Software PWM period, in timebase ticks

    // A duty cycle of 100% never toggles the pin, so end of period shall not generate edge events
    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 100U, .pol = PWM_POLARITY_NORMAL };
    pwm_error_t error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);

    uint16_t ticks[] = { 0U, 100U, 200U };
    timebase_stub_set_times(ticks, sizeof(ticks) / sizeof(ticks[0]));

    ASSERT_EQ(pwm_soft_register_event(0U, on_rising_edge, PWM_SOFT_EVENT_RISING_EDGE), PWM_ERROR_OK);
    ASSERT_EQ(pwm_soft_register_event(0U, on_falling_edge, PWM_SOFT_EVENT_FALLING_EDGE), PWM_ERROR_OK);
    ASSERT_EQ(pwm_soft_register_event(0U, on_toggled, PWM_SOFT_EVENT_TOGGLED), PWM_ERROR_OK);
    ASSERT_EQ(pwm_soft_register_event(0U, on_reset, PWM_SOFT_EVENT_RESET), PWM_ERROR_OK);

    (void) pwm_start(0U, PWM_TYPE_SOFTWARE);

    (void) pwm_process();    // tick = 100 : end of period, pin never toggled
    ASSERT_EQ(rising_edge_count, 0U);
    ASSERT_EQ(falling_edge_count, 0U);
    ASSERT_EQ(toggled_count, 1U);    // Toggling event still fires, as it covers the reset event as well
    ASSERT_EQ(reset_count, 1U);

    (void) pwm_process();    // tick = 200 : end of period, pin still never toggled
    ASSERT_EQ(rising_edge_count, 0U);
    ASSERT_EQ(falling_edge_count, 0U);
    ASSERT_EQ(toggled_count, 2U);
    ASSERT_EQ(reset_count, 2U);

    (void) pwm_stop(0U, PWM_TYPE_SOFTWARE);
}


TEST_F(PwmModuleSoftTestSuite, test_soft_probe)
{
    // Rewriting parts of pwm_config
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;

    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    // Probing an out of range index shall be rejected
    ASSERT_EQ(pwm_probe_config(PWM_MAX_SOFT_INSTANCES, PWM_TYPE_SOFTWARE, &properties, &clock_freq), PWM_ERROR_INDEX_OUT_OF_RANGE);

    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(100U);   // Software PWM period, in timebase ticks
    timebase_stub_set_tick_frequency(10000U);    // Software PWM actual frequency shall be 10000 / 100 = 100 Hz

    pwm_error_t error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);

    // Probing the configuration shall give back the actual software pwm characteristics
    // Safe state being low, the period starts with the inverted polarity
    properties.frequency = 0U;
    properties.duty_cycle = 0U;
    properties.pol = PWM_POLARITY_NORMAL;
    error = pwm_probe_config(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(properties.frequency, 100U);
    ASSERT_EQ(properties.duty_cycle, 30U);
    ASSERT_EQ(properties.pol, PWM_POLARITY_INVERTED);

    // Same goes with a high safe state, which encodes the normal polarity instead
    pwm_config.soft[0].safe_state = IO_STATE_HIGH;
    properties.pol = PWM_POLARITY_INVERTED;
    error = pwm_probe_config(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(properties.pol, PWM_POLARITY_NORMAL);
}

TEST_F(PwmModuleSoftTestSuite, test_soft_rejects_zero_frequency)
{
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;

    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 0U, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(100U);

    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq));
}

TEST_F(PwmModuleSoftTestSuite, test_soft_invalid_timebase_index)
{
    // Rewriting parts of pwm_config
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;

    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };

    // Configure a valid software PWM first, so that probing has a nonzero period to work with
    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(100U);   // Software PWM period, in timebase ticks
    pwm_error_t error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_SOFTWARE, &probed, &clock_freq), PWM_ERROR_OK);

    // Invalidate only the timebase index : configuration maps timebase failures to PWM_ERROR_CONFIG ...
    pwm_config.soft[0].timebase_index = TIMEBASE_MAX_MODULES;
    error = pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq);
    ASSERT_EQ(PWM_ERROR_CONFIG, error);

    // ... whereas probing maps them to PWM_ERROR_TIMEBASE_ISSUE
    error = pwm_probe_config(0U, PWM_TYPE_SOFTWARE, &probed, &clock_freq);
    ASSERT_EQ(PWM_ERROR_TIMEBASE_ISSUE, error);

    // Restore a valid timebase index for following tests
    pwm_config.soft[0].timebase_index = 0U;
}

TEST_F(PwmModule8BitTimerTestSuite, test_single_8_bit_probe_config)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };

    // Probing an out of range index shall be rejected
    ASSERT_EQ(pwm_probe_config(1U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_INDEX_OUT_OF_RANGE);

    // Normal and CTC waveform generation modes are not valid PWM configurations
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_NORMAL);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_CONFIG);

    // Timer shall be started for the probe to make sense : a stopped timer cannot output any pwm
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_CONFIG);
    (void) timer_8_bit_stub_set_initialised(true);
    (void) timer_8_bit_set_prescaler(0U, TIMER8BIT_CLK_PRESCALER_1);

    // Fast PWM, full range mode : frequency is fixed by the prescaler and TOP value
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // Closest prescaler for a 1kHz frequency using a 16MHz clock is 64 : f = 16MHz / (64 * 256) = 976 Hz
    ASSERT_EQ(probed.frequency, 976U);
    // Pin stays high for OCR + 1 ticks out of the 256 of a single period, so a 30% duty cycle is achieved
    ASSERT_EQ(probed.duty_cycle, 30U);
    ASSERT_EQ(probed.pol, PWM_POLARITY_NORMAL);

    // Phase correct PWM, full range mode : dual slope operation halves the output frequency
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // f = 16MHz / (64 * 2 * 255) = 490 Hz
    ASSERT_EQ(probed.frequency, 490U);
    // Pin stays high for OCR ticks out of the 255 of a single slope, so the actual duty cycle is slightly below 30%
    ASSERT_EQ(probed.duty_cycle, 29U);
    ASSERT_EQ(probed.pol, PWM_POLARITY_NORMAL);

    // Inverting the compare output mode tells the probe that the polarity is inverted as well
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_INVERTED;
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(probed.pol, PWM_POLARITY_INVERTED);

    // Fast PWM, OCRA max mode, unit A : output pin toggles on compare match, so duty cycle is fixed to 50%
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_OCRA_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // OCRA is halved to compensate the frequency division by 2 : f = 16MHz / (64 * 125 * 2) = 1000 Hz
    ASSERT_EQ(probed.frequency, 1000U);
    ASSERT_EQ(probed.duty_cycle, 50U);
    ASSERT_EQ(probed.pol, PWM_POLARITY_NORMAL);

    // Phase correct PWM, OCRA max mode, unit A : toggle mode needs two periods to complete a single cycle
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // f = 16MHz / (64 * 4 * 62) = 1008 Hz
    ASSERT_EQ(probed.frequency, 1008U);
    ASSERT_EQ(probed.duty_cycle, 50U);

    // Unit B uses OCRA as the TOP value and OCRB to fine tune the duty cycle
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_OCRA_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // f = 16MHz / (64 * 250) = 1000 Hz
    ASSERT_EQ(probed.frequency, 1000U);
    ASSERT_EQ(probed.duty_cycle, 30U);
    ASSERT_EQ(probed.pol, PWM_POLARITY_NORMAL);

    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // f = 16MHz / (64 * 2 * 125) = 1000 Hz
    ASSERT_EQ(probed.frequency, 1000U);
    // Actual duty cycle is slightly below 30% because of the integer arithmetic
    ASSERT_EQ(probed.duty_cycle, 29U);
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, test_single_8_bit_async_probe_config)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };

    (void) timer_8_bit_async_stub_set_initialised(true);

    // Fast PWM, full range mode
    (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // Closest prescaler for a 1kHz frequency using a 16MHz clock is 64 : f = 16MHz / (64 * 256) = 976 Hz
    ASSERT_EQ(probed.frequency, 976U);
    ASSERT_EQ(probed.duty_cycle, 30U);
    ASSERT_EQ(probed.pol, PWM_POLARITY_NORMAL);

    // Unit B uses OCRA as the TOP value and OCRB to fine tune the duty cycle
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // f = 16MHz / (64 * 2 * 125) = 1000 Hz
    ASSERT_EQ(probed.frequency, 1000U);
    ASSERT_EQ(probed.duty_cycle, 29U);
}

TEST_F(PwmModule16BitTimerTestSuite, test_single_16_bit_probe_config)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };

    (void) timer_16_bit_stub_set_initialised(true);

    // Fast PWM, full range mode using the reduced 8 bit resolution
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // Closest prescaler for a 1kHz frequency using a 16MHz clock is 64 : f = 16MHz / (64 * 256) = 976 Hz
    ASSERT_EQ(probed.frequency, 976U);
    ASSERT_EQ(probed.duty_cycle, 30U);
    ASSERT_EQ(probed.pol, PWM_POLARITY_NORMAL);

    // Phase correct PWM using the ICR register as the TOP value : full control over frequency and duty cycle
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // ICR is computed to achieve the exact requested frequency : f = 16MHz / (2 * 1 * 8000) = 1000 Hz
    ASSERT_EQ(probed.frequency, 1000U);
    ASSERT_EQ(probed.duty_cycle, 30U);
    ASSERT_EQ(probed.pol, PWM_POLARITY_NORMAL);

    // Fast PWM using the OCRA register as the TOP value, unit B : OCRA drives the frequency, OCRB the duty cycle
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_OCRA_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    // OCRA = 16MHz / (1 * 1kHz) - 1 = 15999 : f = 16MHz / (1 * 16000) = 1000 Hz
    ASSERT_EQ(probed.frequency, 1000U);
    ASSERT_EQ(probed.duty_cycle, 30U);
    ASSERT_EQ(probed.pol, PWM_POLARITY_NORMAL);
}

TEST_F(PwmModule8BitTimerTestSuite, test_single_8_bit_ocr_overflow_uses_higher_prescaler)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;

    (void) timer_8_bit_stub_set_initialised(true);
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_OCRA_MAX);

    // A 60kHz target frequency using a 16MHz clock gives a 266 clock cycles period,
    // which does not fit into the 8 bit OCRA register with a prescaler of 1
    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 60 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    const pwm_error_t error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);

    // The prescaler has been raised one step further to fit OCRA into its register's range
    ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_8);
    // OCRA = 16MHz / (8 * 60kHz) - 1 = 32
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 32U);
    // OCRB fine tunes the duty cycle : 30% of a 32 ticks period gives 9
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocrb, 9U);
    // Actual output frequency differs from the requested one, because of the prescaler granularity
    // f = 16MHz / (8 * 33) = 60606 Hz
    ASSERT_EQ(properties.frequency, 60606U);

    // Probing the configuration gives the very same characteristics back
    pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };
    ASSERT_EQ(pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(probed.frequency, 60606U);
    ASSERT_EQ(probed.duty_cycle, 30U);
    ASSERT_EQ(probed.pol, PWM_POLARITY_NORMAL);
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, test_single_8_bit_async_ocr_overflow_uses_higher_prescaler)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;

    (void) timer_8_bit_async_stub_set_initialised(true);
    (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX);

    // A 60kHz target frequency using a 16MHz clock gives a 266 clock cycles period,
    // which does not fit into the 8 bit OCRA register with a prescaler of 1
    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 60 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    const pwm_error_t error = pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq);
    ASSERT_EQ(PWM_ERROR_OK, error);

    // The prescaler has been raised one step further to fit OCRA into its register's range
    ASSERT_EQ(timer_8_bit_async_stub_get_config()->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_8);
    // OCRA = 16MHz / (8 * 60kHz) - 1 = 32
    ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, 32U);
    // f = 16MHz / (8 * 33) = 60606 Hz
    ASSERT_EQ(properties.frequency, 60606U);
}

TEST_F(PwmModule8BitTimerTestSuite, test_probe_rejects_unknown_prescaler)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    timer_8_bit_stub_set_initialised(true);
    (void) timer_8_bit_set_prescaler(0U, (timer_8_bit_prescaler_selection_t) 0xFFU);
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_FULL_RANGE);
    (void) timer_8_bit_set_compare_match_A(0U, TIMER8BIT_CMOD_CLEAR_OCnX);

    pwm_props_t probed = { .frequency = 123U, .duty_cycle = 45U, .pol = PWM_POLARITY_INVERTED };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
    EXPECT_EQ(probed.frequency, 123U);
    EXPECT_EQ(probed.duty_cycle, 45U);
    EXPECT_EQ(probed.pol, PWM_POLARITY_INVERTED);
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, test_probe_rejects_unknown_prescaler)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    timer_8_bit_async_stub_set_initialised(true);
    (void) timer_8_bit_async_set_prescaler(0U, (timer_8_bit_async_prescaler_selection_t) 0xFFU);
    (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE);
    (void) timer_8_bit_async_set_compare_match_A(0U, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX);

    pwm_props_t probed = { .frequency = 123U, .duty_cycle = 45U, .pol = PWM_POLARITY_INVERTED };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
    EXPECT_EQ(probed.frequency, 123U);
    EXPECT_EQ(probed.duty_cycle, 45U);
    EXPECT_EQ(probed.pol, PWM_POLARITY_INVERTED);
}

TEST_F(PwmModule16BitTimerTestSuite, test_probe_rejects_unknown_prescaler)
{
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    timer_16_bit_stub_set_initialised(true);
    (void) timer_16_bit_set_prescaler(0U, (timer_16_bit_prescaler_selection_t) 0xFFU);
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE);
    (void) timer_16_bit_set_compare_match_A(0U, TIMER16BIT_CMOD_CLEAR_OCnX);

    pwm_props_t probed = { .frequency = 123U, .duty_cycle = 45U, .pol = PWM_POLARITY_INVERTED };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
    EXPECT_EQ(probed.frequency, 123U);
    EXPECT_EQ(probed.duty_cycle, 45U);
    EXPECT_EQ(probed.pol, PWM_POLARITY_INVERTED);
}

TEST_F(PwmModule16BitTimerTestSuite, test_probe_rejects_zero_icr_in_phase_correct_mode)
{
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    timer_16_bit_stub_set_initialised(true);
    (void) timer_16_bit_set_prescaler(0U, TIMER16BIT_CLK_PRESCALER_1);
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX);
    (void) timer_16_bit_set_compare_match_A(0U, TIMER16BIT_CMOD_CLEAR_OCnX);
    (void) timer_16_bit_set_icr_register_value(0U, 0U);

    pwm_props_t probed = { .frequency = 123U, .duty_cycle = 45U, .pol = PWM_POLARITY_INVERTED };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
    EXPECT_EQ(probed.frequency, 123U);
    EXPECT_EQ(probed.duty_cycle, 45U);
    EXPECT_EQ(probed.pol, PWM_POLARITY_INVERTED);
}

TEST_F(PwmModuleTestSuite, test_invalid_pwm_type_is_rejected_before_dispatch)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;
    pwm_config.soft[1].io_index = 1U;
    pwm_config.soft[1].timebase_index = 0U;
    pwm_config.soft[1].safe_state = IO_STATE_LOW;

    timer_8_bit_stub_reset();
    timer_8_bit_stub_set_initialised(true);
    timebase_stub_reset();
    timebase_stub_initialised = true;
    io_stub_reset();

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    EXPECT_EQ(PWM_ERROR_CONFIG, pwm_start(1U, PWM_TYPE_UNKNOWN));
    EXPECT_EQ(PWM_ERROR_CONFIG, pwm_stop(1U, PWM_TYPE_UNKNOWN));
    EXPECT_EQ(PWM_ERROR_CONFIG, pwm_config_single(1U, PWM_TYPE_UNKNOWN, &properties, &cpu_freq));
    EXPECT_EQ(PWM_ERROR_CONFIG, pwm_probe_config(1U, PWM_TYPE_UNKNOWN, &properties, &cpu_freq));
    EXPECT_EQ(PWM_ERROR_CONFIG, pwm_config_single(1U, PWM_TYPE_UNKNOWN, nullptr, nullptr));

    EXPECT_FALSE(timer_8_bit_stub_get_config()->started);
    EXPECT_EQ(io_stub_get_config()->write_count, 0U);
    EXPECT_EQ(PWM_ERROR_INDEX_OUT_OF_RANGE, pwm_start(PWM_MAX_SOFT_INSTANCES, PWM_TYPE_SOFTWARE));

    timebase_stub_reset();
    io_stub_reset();
}

TEST_F(PwmModule16BitTimerTestSuite, test_icr_frequency_scales_prescaler)
{
    timer_16_bit_stub_reset();
    timer_16_bit_stub_set_initialised(true);
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_ICR_MAX);

    pwm_props_t properties = { .frequency = 200U, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    auto * target = timer_16_bit_stub_get_config();
    EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_8);
    EXPECT_EQ(target->icr, 9999U);
    EXPECT_EQ(target->ocra, 4999U);
    EXPECT_EQ(properties.frequency, 200U);

    pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };
    ASSERT_EQ(PWM_ERROR_OK, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
    EXPECT_EQ(probed.frequency, 200U);
    EXPECT_EQ(probed.duty_cycle, 50U);
}

TEST_F(PwmModule16BitTimerTestSuite, test_ocra_toggle_preserves_achievable_frequency)
{
    timer_16_bit_stub_reset();
    timer_16_bit_stub_set_initialised(true);
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_OCRA_MAX);

    pwm_props_t properties = { .frequency = 200U, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    auto * target = timer_16_bit_stub_get_config();
    EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_1);
    EXPECT_EQ(target->ocra, 39999U);
    EXPECT_EQ(properties.frequency, 200U);
    EXPECT_EQ(properties.duty_cycle, 50U);
}

TEST_F(PwmModule16BitTimerTestSuite, test_unit_b_frequency_scales_prescaler)
{
    timer_16_bit_stub_reset();
    timer_16_bit_stub_set_initialised(true);
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_OCRA_MAX);

    pwm_props_t properties = { .frequency = 200U, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    auto * target = timer_16_bit_stub_get_config();
    EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_8);
    EXPECT_EQ(target->ocra, 9999U);
    EXPECT_EQ(target->ocrb, 2499U);

    pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };
    ASSERT_EQ(PWM_ERROR_OK, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
    EXPECT_EQ(probed.frequency, 200U);
    EXPECT_EQ(probed.duty_cycle, 25U);
}

TEST_F(PwmModule16BitTimerTestSuite, test_complementary_icr_frequency_scales_prescaler)
{
    timer_16_bit_stub_reset();
    timer_16_bit_stub_set_initialised(true);
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX);

    const uint32_t cpu_freq = 16 MHz;
    pwm_hard_compl_config_t config = {
        .properties = { .frequency = 100U, .duty_cycle = 40U, .pol = PWM_POLARITY_NORMAL },
        .timer_index = 0U,
        .dead_time = 10
    };
    ASSERT_EQ(PWM_ERROR_OK, pwm_hard_config_complementary(&config, &cpu_freq));

    auto * target = timer_16_bit_stub_get_config();
    EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_8);
    EXPECT_EQ(target->icr, 10000U);
    EXPECT_EQ(target->ocra, 4000U);
    EXPECT_EQ(target->ocrb, 5000U);
}

TEST_F(PwmModule16BitTimerTestSuite, test_icr_frequency_reports_actual_value)
{
    const uint32_t cpu_freq = 16 MHz;
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    {
        timer_16_bit_stub_reset();
        timer_16_bit_stub_set_initialised(true);
        (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_ICR_MAX);
        pwm_props_t properties = { .frequency = 4063U, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
        ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

        auto * target = timer_16_bit_stub_get_config();
        EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_1);
        EXPECT_EQ(target->icr, 3936U);
        EXPECT_EQ(properties.frequency, 4064U);

        pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };
        ASSERT_EQ(PWM_ERROR_OK, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
        EXPECT_EQ(probed.frequency, 4064U);
        EXPECT_EQ(probed.duty_cycle, 50U);
    }

    {
        timer_16_bit_stub_reset();
        timer_16_bit_stub_set_initialised(true);
        (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX);
        pwm_props_t properties = { .frequency = 2848U, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
        ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

        auto * target = timer_16_bit_stub_get_config();
        EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_1);
        EXPECT_EQ(target->icr, 2808U);
        EXPECT_EQ(properties.frequency, 2849U);

        pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };
        ASSERT_EQ(PWM_ERROR_OK, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
        EXPECT_EQ(probed.frequency, 2849U);
        EXPECT_EQ(probed.duty_cycle, 50U);
    }
}

TEST_F(PwmModule16BitTimerTestSuite, test_unit_b_frequency_reports_actual_value)
{
    const uint32_t cpu_freq = 16 MHz;
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;

    {
        timer_16_bit_stub_reset();
        timer_16_bit_stub_set_initialised(true);
        (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_OCRA_MAX);
        pwm_props_t properties = { .frequency = 4063U, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

        auto * target = timer_16_bit_stub_get_config();
        EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_1);
        EXPECT_EQ(target->ocra, 3936U);
        EXPECT_EQ(target->ocrb, 984U);
        EXPECT_EQ(properties.frequency, 4064U);

        pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };
        ASSERT_EQ(PWM_ERROR_OK, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
        EXPECT_EQ(probed.frequency, 4064U);
        EXPECT_EQ(probed.duty_cycle, 25U);
    }

    {
        timer_16_bit_stub_reset();
        timer_16_bit_stub_set_initialised(true);
        (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX);
        pwm_props_t properties = { .frequency = 2848U, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
        ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

        auto * target = timer_16_bit_stub_get_config();
        EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_1);
        EXPECT_EQ(target->ocra, 2808U);
        EXPECT_EQ(target->ocrb, 702U);
        EXPECT_EQ(properties.frequency, 2849U);

        pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };
        ASSERT_EQ(PWM_ERROR_OK, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
        EXPECT_EQ(probed.frequency, 2849U);
        EXPECT_EQ(probed.duty_cycle, 25U);
    }
}

TEST_F(PwmModule16BitTimerTestSuite, test_unit_b_fast_top_max_frequency_is_reported)
{
    timer_16_bit_stub_reset();
    timer_16_bit_stub_set_initialised(true);
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_OCRA_MAX);

    pwm_props_t properties = { .frequency = 100U, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 6553600UL;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    auto * target = timer_16_bit_stub_get_config();
    EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_1);
    EXPECT_EQ(target->ocra, 65535U);
    EXPECT_EQ(target->ocrb, 16383U);
    EXPECT_EQ(properties.frequency, 100U);

    pwm_props_t probed = { .frequency = 0U, .duty_cycle = 0U, .pol = PWM_POLARITY_NORMAL };
    ASSERT_EQ(PWM_ERROR_OK, pwm_probe_config(0U, PWM_TYPE_HARDWARE, &probed, &cpu_freq));
    EXPECT_EQ(probed.frequency, 100U);
    EXPECT_EQ(probed.duty_cycle, 25U);
}

TEST_F(PwmModuleTestSuite, test_config_single_rejects_invalid_properties)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    timer_8_bit_stub_set_initialised(true);
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_FULL_RANGE);

    auto * target = timer_8_bit_stub_get_config();
    target->prescaler = TIMER8BIT_CLK_PRESCALER_1024;
    target->ocra = 0xA5U;
    target->ocrb = 0x5AU;

    pwm_props_t properties = { .frequency = 0U, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    properties.frequency = 1 MHz;
    const uint32_t null_clock = 0U;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &null_clock));

    properties.duty_cycle = 101U;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    properties.duty_cycle = 50U;
    properties.frequency = 17 MHz;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    EXPECT_EQ(target->prescaler, TIMER8BIT_CLK_PRESCALER_1024);
    EXPECT_EQ(target->ocra, 0xA5U);
    EXPECT_EQ(target->ocrb, 0x5AU);

    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;
    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(100U);
    io_stub_reset();
    properties.frequency = 1 kHz;
    properties.duty_cycle = 101U;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &cpu_freq));
    EXPECT_EQ(io_stub_get_config()->write_count, 0U);

    timebase_stub_reset();
    io_stub_reset();
}

TEST_F(PwmModule8BitTimerTestSuite, test_complementary_rejects_invalid_properties)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    timer_8_bit_stub_set_initialised(true);
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE);

    auto * target = timer_8_bit_stub_get_config();
    target->ocra = 0xA5U;
    target->ocrb = 0x5AU;

    const uint32_t cpu_freq = 16 MHz;
    pwm_hard_compl_config_t config = {
        .properties = { .frequency = 1 MHz, .duty_cycle = 101U, .pol = PWM_POLARITY_NORMAL },
        .timer_index = 0U,
        .dead_time = -1
    };
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_hard_config_complementary(&config, &cpu_freq));

    config.properties.duty_cycle = 40U;
    config.properties.frequency = 0U;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_hard_config_complementary(&config, &cpu_freq));

    config.properties.frequency = 1 MHz;
    const uint32_t null_clock = 0U;
    ASSERT_EQ(PWM_ERROR_CONFIG, pwm_hard_config_complementary(&config, &null_clock));

    EXPECT_EQ(target->ocra, 0xA5U);
    EXPECT_EQ(target->ocrb, 0x5AU);
}

TEST_F(PwmModule8BitTimerTestSuite, test_8_bit_ocra_overflow_is_rejected)
{
    struct TestCase
    {
        timer_8_bit_waveform_generation_t waveform;
        pwm_hard_timer_unit_t unit;
        uint32_t frequency;
    };
    const TestCase test_cases[] =
    {
        { TIMER8BIT_WG_PWM_FAST_OCRA_MAX, PWM_HARD_TIMER_UNIT_A, 30U },
        { TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX, PWM_HARD_TIMER_UNIT_A, 10U },
        { TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX, PWM_HARD_TIMER_UNIT_B, 30U },
        { TIMER8BIT_WG_PWM_FAST_OCRA_MAX, PWM_HARD_TIMER_UNIT_B, 30U },
    };

    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    const uint32_t cpu_freq = 16 MHz;

    for (const auto & test_case : test_cases)
    {
        timer_8_bit_stub_reset();
        timer_8_bit_stub_set_initialised(true);
        pwm_config.hard[0].unit = test_case.unit;
        (void) timer_8_bit_set_waveform_generation(0U, test_case.waveform);
        auto * target = timer_8_bit_stub_get_config();
        target->ocra = 0xA5U;
        target->ocrb = 0x5AU;
        pwm_props_t properties = { .frequency = test_case.frequency, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };

        EXPECT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));
        EXPECT_EQ(target->ocra, 0xA5U);
        EXPECT_EQ(target->ocrb, 0x5AU);
    }
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, test_8_bit_async_ocra_overflow_is_rejected)
{
    struct TestCase
    {
        timer_8_bit_async_waveform_generation_t waveform;
        pwm_hard_timer_unit_t unit;
        uint32_t frequency;
    };
    const TestCase test_cases[] =
    {
        { TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX, PWM_HARD_TIMER_UNIT_A, 30U },
        { TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX, PWM_HARD_TIMER_UNIT_A, 10U },
        { TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX, PWM_HARD_TIMER_UNIT_B, 30U },
        { TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX, PWM_HARD_TIMER_UNIT_B, 30U },
    };

    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    const uint32_t cpu_freq = 16 MHz;

    for (const auto & test_case : test_cases)
    {
        timer_8_bit_async_stub_reset();
        timer_8_bit_async_stub_set_initialised(true);
        pwm_config.hard[0].unit = test_case.unit;
        (void) timer_8_bit_async_set_waveform_generation(0U, test_case.waveform);
        auto * target = timer_8_bit_async_stub_get_config();
        target->ocra = 0xA5U;
        target->ocrb = 0x5AU;
        pwm_props_t properties = { .frequency = test_case.frequency, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };

        EXPECT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));
        EXPECT_EQ(target->ocra, 0xA5U);
        EXPECT_EQ(target->ocrb, 0x5AU);
    }
}

TEST_F(PwmModule16BitTimerTestSuite, test_16_bit_zero_top_configurations_are_rejected)
{
    struct TestCase
    {
        timer_16_bit_waveform_generation_t waveform;
        pwm_hard_timer_unit_t unit;
        uint32_t frequency;
    };
    const TestCase test_cases[] =
    {
        { TIMER16BIT_WG_PWM_FAST_ICR_MAX, PWM_HARD_TIMER_UNIT_A, 9 MHz },
        { TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX, PWM_HARD_TIMER_UNIT_A, 9 MHz },
        { TIMER16BIT_WG_PWM_FAST_OCRA_MAX, PWM_HARD_TIMER_UNIT_B, 9 MHz },
        { TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX, PWM_HARD_TIMER_UNIT_B, 9 MHz },
    };

    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    const uint32_t cpu_freq = 16 MHz;

    for (const auto & test_case : test_cases)
    {
        timer_16_bit_stub_reset();
        timer_16_bit_stub_set_initialised(true);
        pwm_config.hard[0].unit = test_case.unit;
        (void) timer_16_bit_set_waveform_generation(0U, test_case.waveform);
        auto * target = timer_16_bit_stub_get_config();
        target->ocra = 0xA5A5U;
        target->ocrb = 0x5A5AU;
        target->icr = 0xA5A5U;
        pwm_props_t properties = { .frequency = test_case.frequency, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };

        EXPECT_EQ(PWM_ERROR_CONFIG, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));
        EXPECT_EQ(target->ocra, 0xA5A5U);
        EXPECT_EQ(target->ocrb, 0x5A5AU);
        EXPECT_EQ(target->icr, 0xA5A5U);
    }
}

TEST_F(PwmModule8BitTimerTestSuite, test_timer_index_is_used_for_unit_a_writes)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 1U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    auto * other = timer_8_bit_stub_get_config_for(0U);
    auto * target = timer_8_bit_stub_get_config_for(1U);
    other->initialised = true;
    target->initialised = true;
    other->prescaler = TIMER8BIT_CLK_PRESCALER_1024;
    other->ocra = 0xA5U;
    other->ocrb = 0x5AU;
    (void) timer_8_bit_set_waveform_generation(1U, TIMER8BIT_WG_PWM_FAST_OCRA_MAX);

    pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    EXPECT_EQ(target->prescaler, TIMER8BIT_CLK_PRESCALER_1);
    EXPECT_EQ(target->ocra, 7U);
    EXPECT_EQ(other->prescaler, TIMER8BIT_CLK_PRESCALER_1024);
    EXPECT_EQ(other->ocra, 0xA5U);
    EXPECT_EQ(other->ocrb, 0x5AU);
}

TEST_F(PwmModule8BitTimerTestSuite, test_timer_index_is_used_for_unit_b_writes)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 1U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;

    auto * other = timer_8_bit_stub_get_config_for(0U);
    auto * target = timer_8_bit_stub_get_config_for(1U);
    other->initialised = true;
    target->initialised = true;
    other->prescaler = TIMER8BIT_CLK_PRESCALER_1024;
    other->ocra = 0xA5U;
    other->ocrb = 0x5AU;
    (void) timer_8_bit_set_waveform_generation(1U, TIMER8BIT_WG_PWM_FAST_OCRA_MAX);

    pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    EXPECT_EQ(target->prescaler, TIMER8BIT_CLK_PRESCALER_1);
    EXPECT_EQ(target->ocra, 15U);
    EXPECT_EQ(target->ocrb, 3U);
    EXPECT_EQ(other->prescaler, TIMER8BIT_CLK_PRESCALER_1024);
    EXPECT_EQ(other->ocra, 0xA5U);
    EXPECT_EQ(other->ocrb, 0x5AU);
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, test_timer_index_is_used_for_unit_a_writes)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 1U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    auto * other = timer_8_bit_async_stub_get_config_for(0U);
    auto * target = timer_8_bit_async_stub_get_config_for(1U);
    other->initialised = true;
    target->initialised = true;
    other->prescaler = TIMER8BIT_ASYNC_CLK_PRESCALER_1024;
    other->ocra = 0xA5U;
    other->ocrb = 0x5AU;
    (void) timer_8_bit_async_set_waveform_generation(1U, TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX);

    pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    EXPECT_EQ(target->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
    EXPECT_EQ(target->ocra, 7U);
    EXPECT_EQ(other->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1024);
    EXPECT_EQ(other->ocra, 0xA5U);
    EXPECT_EQ(other->ocrb, 0x5AU);
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, test_timer_index_is_used_for_full_range_unit_b_writes)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 1U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;

    auto * other = timer_8_bit_async_stub_get_config_for(0U);
    auto * target = timer_8_bit_async_stub_get_config_for(1U);
    other->initialised = true;
    target->initialised = true;
    other->prescaler = TIMER8BIT_ASYNC_CLK_PRESCALER_1024;
    other->ocra = 0xA5U;
    other->ocrb = 0x5AU;
    (void) timer_8_bit_async_set_waveform_generation(1U, TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE);

    pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    EXPECT_EQ(target->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
    EXPECT_EQ(target->ocrb, 63U);
    EXPECT_EQ(properties.frequency, 62500U);
    EXPECT_EQ(other->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1024);
    EXPECT_EQ(other->ocra, 0xA5U);
    EXPECT_EQ(other->ocrb, 0x5AU);
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, test_timer_index_is_used_for_ocra_max_unit_b_writes)
{
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 1U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;

    auto * other = timer_8_bit_async_stub_get_config_for(0U);
    auto * target = timer_8_bit_async_stub_get_config_for(1U);
    other->initialised = true;
    target->initialised = true;
    other->prescaler = TIMER8BIT_ASYNC_CLK_PRESCALER_1024;
    other->ocra = 0xA5U;
    other->ocrb = 0x5AU;
    (void) timer_8_bit_async_set_waveform_generation(1U, TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX);

    pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 25U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    EXPECT_EQ(target->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1);
    EXPECT_EQ(target->ocra, 15U);
    EXPECT_EQ(target->ocrb, 3U);
    EXPECT_EQ(other->prescaler, TIMER8BIT_ASYNC_CLK_PRESCALER_1024);
    EXPECT_EQ(other->ocra, 0xA5U);
    EXPECT_EQ(other->ocrb, 0x5AU);
}

TEST_F(PwmModule16BitTimerTestSuite, test_timer_index_is_used_for_prescaler_write)
{
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 1U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    auto * other = timer_16_bit_stub_get_config_for(0U);
    auto * target = timer_16_bit_stub_get_config_for(1U);
    other->initialised = true;
    target->initialised = true;
    other->prescaler = TIMER16BIT_CLK_PRESCALER_1024;
    other->ocra = 0xA5A5U;
    (void) timer_16_bit_set_waveform_generation(1U, TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE);

    pwm_props_t properties = { .frequency = 1 MHz, .duty_cycle = 50U, .pol = PWM_POLARITY_NORMAL };
    const uint32_t cpu_freq = 16 MHz;
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq));

    EXPECT_EQ(target->prescaler, TIMER16BIT_CLK_PRESCALER_1);
    EXPECT_EQ(target->ocra, 127U);
    EXPECT_EQ(other->prescaler, TIMER16BIT_CLK_PRESCALER_1024);
    EXPECT_EQ(other->ocra, 0xA5A5U);
}

TEST_F(PwmModuleTestSuite, test_process_preserves_first_error_and_processes_all_instances)
{
    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;
    pwm_config.soft[1].io_index = 1U;
    pwm_config.soft[1].timebase_index = 0U;
    pwm_config.soft[1].safe_state = IO_STATE_LOW;

    timebase_stub_reset();
    io_stub_reset();
    timebase_stub_initialised = true;
    timebase_stub_set_next_duration(100U);

    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq));
    ASSERT_EQ(PWM_ERROR_OK, pwm_config_single(1U, PWM_TYPE_SOFTWARE, &properties, &clock_freq));

    uint16_t ticks[] = { 0U, 0U, 100U, 100U };
    timebase_stub_set_times(ticks, sizeof(ticks) / sizeof(ticks[0]));
    ASSERT_EQ(PWM_ERROR_OK, pwm_start(0U, PWM_TYPE_SOFTWARE));
    ASSERT_EQ(PWM_ERROR_OK, pwm_start(1U, PWM_TYPE_SOFTWARE));

    pwm_config.soft[0].io_index = IO_MAX_PINS;
    const uint8_t writes_before = io_stub_get_config()->write_count;
    ASSERT_EQ(PWM_ERROR_IO_ISSUE, pwm_process());
    EXPECT_EQ(writes_before + 1U, io_stub_get_config()->write_count);

    pwm_config.soft[0].io_index = 0U;
    timebase_stub_reset();
    io_stub_reset();
}

TEST_F(PwmModuleTestSuite, test_start_all_and_stop_all)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    pwm_config.soft[0].io_index = 0U;
    pwm_config.soft[0].timebase_index = 0U;
    pwm_config.soft[0].safe_state = IO_STATE_LOW;
    pwm_config.soft[1].io_index = 1U;
    pwm_config.soft[1].timebase_index = 0U;
    pwm_config.soft[1].safe_state = IO_STATE_LOW;

    (void) timer_8_bit_stub_set_initialised(true);
    timebase_stub_initialised = true;

    const uint32_t clock_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };
    timebase_stub_set_next_duration(100U);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_SOFTWARE, &properties, &clock_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_config_single(1U, PWM_TYPE_SOFTWARE, &properties, &clock_freq), PWM_ERROR_OK);

    // Starting all instances starts both software and hardware based PWMs
    pwm_error_t error = pwm_start_all();
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_TRUE(timer_8_bit_stub_get_config()->started);

    // Stopping all instances stops both software and hardware based PWMs
    error = pwm_stop_all();
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_FALSE(timer_8_bit_stub_get_config()->started);

    // Errors do not stop the whole process : a broken hardware configuration still lets the
    // software based instances start, and the first encountered error is reported back
    const timer_arch_t saved_arch = pwm_config.hard[0].arch;
    pwm_config.hard[0].arch = (timer_arch_t) 0xFFU;
    error = pwm_start_all();
    ASSERT_EQ(PWM_ERROR_CONFIG, error);
    ASSERT_FALSE(timer_8_bit_stub_get_config()->started);

    // Software based instances are processed before hardware based ones, so the software pwm has been started
    ASSERT_TRUE(io_stub_get_config()->write_count >= 1U);

    pwm_config.hard[0].arch = saved_arch;
    error = pwm_stop_all();
    ASSERT_EQ(PWM_ERROR_OK, error);
    ASSERT_FALSE(timer_8_bit_stub_get_config()->started);

    // Clean up stubbed timebase and io modules so that they don't interfere with other test suites
    timebase_stub_reset();
    io_stub_reset();
}


TEST_F(PwmModule8BitTimerTestSuite, test_single_8_bit_update_duty)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    (void) timer_8_bit_stub_set_initialised(true);

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    // Out of range indexes and duty cycles shall be rejected
    ASSERT_EQ(pwm_hard_update_duty(1U, 50U), PWM_ERROR_INDEX_OUT_OF_RANGE);
    ASSERT_EQ(pwm_hard_update_duty(0U, 101U), PWM_ERROR_CONFIG);

    // Full range mode : OCR register directly encodes the duty cycle
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 76U);
    ASSERT_EQ(pwm_hard_update_duty(0U, 60U), PWM_ERROR_OK);
    // 60% of a 255 ticks period : 60 * 255 / 100 = 153
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 153U);
    // Frequency and waveform generation are left untouched
    ASSERT_EQ(timer_8_bit_stub_get_config()->prescaler, TIMER8BIT_CLK_PRESCALER_64);

    // OCRA max mode : unit B duty cycle is fine tuned using OCRB, relative to the OCRA TOP value
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_OCRA_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    // OCRA = 16MHz / (64 * 1kHz) - 1 = 249
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 249U);
    ASSERT_EQ(pwm_hard_update_duty(0U, 50U), PWM_ERROR_OK);
    // 50% of a 249 ticks period : 50 * 249 / 100 = 124
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocrb, 124U);
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 249U);

    // OCRA max mode : unit A is driven as a toggle output pin, its duty cycle cannot be updated
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    ASSERT_EQ(pwm_hard_update_duty(0U, 50U), PWM_ERROR_CONFIG);

    // Invalid waveform generation modes shall be rejected as well
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_NORMAL);
    ASSERT_EQ(pwm_hard_update_duty(0U, 50U), PWM_ERROR_CONFIG);
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, test_single_8_bit_async_update_duty)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    (void) timer_8_bit_async_stub_set_initialised(true);

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    // Full range mode : OCR register directly encodes the duty cycle
    (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_hard_update_duty(0U, 60U), PWM_ERROR_OK);
    // 60% of a 255 ticks period : 60 * 255 / 100 = 153
    ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, 153U);
}

TEST_F(PwmModule16BitTimerTestSuite, test_single_16_bit_update_duty)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    (void) timer_16_bit_stub_set_initialised(true);

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    // Phase correct PWM using the ICR register as the TOP value
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    // ICR = 16MHz / (2 * 1 * 1kHz) = 8000
    ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 8000U);
    ASSERT_EQ(pwm_hard_update_duty(0U, 40U), PWM_ERROR_OK);
    // 40% of a 8000 ticks period : 40 * 8000 / 100 = 3200
    ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 3200U);
    // Frequency is left untouched
    ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 8000U);
}


TEST_F(PwmModule8BitTimerTestSuite, test_single_8_bit_update_ocr)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    (void) timer_8_bit_stub_set_initialised(true);

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    // Out of range indexes shall be rejected
    ASSERT_EQ(pwm_hard_update_ocr(1U, 100U), PWM_ERROR_INDEX_OUT_OF_RANGE);

    // Full range mode : the raw compare value is written as is into the duty OCR register
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_hard_update_ocr(0U, 200U), PWM_ERROR_OK);
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 200U);
    // A compare value above the counter's range would drive the output pin to a permanent state
    ASSERT_EQ(pwm_hard_update_ocr(0U, 256U), PWM_ERROR_CONFIG);

    // OCRA max mode : the raw compare value is validated against the OCRA register, which drives the counter's TOP value
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_B;
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_PWM_FAST_OCRA_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    // OCRA = 16MHz / (64 * 1kHz) - 1 = 249
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 249U);
    ASSERT_EQ(pwm_hard_update_ocr(0U, 100U), PWM_ERROR_OK);
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocrb, 100U);
    // TOP value is left untouched
    ASSERT_EQ(timer_8_bit_stub_get_config()->ocra, 249U);
    ASSERT_EQ(pwm_hard_update_ocr(0U, 250U), PWM_ERROR_CONFIG);

    // OCRA max mode : unit A is driven as a toggle output pin, its duty cycle cannot be updated
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;
    ASSERT_EQ(pwm_hard_update_ocr(0U, 100U), PWM_ERROR_CONFIG);

    // Invalid waveform generation modes shall be rejected as well
    (void) timer_8_bit_set_waveform_generation(0U, TIMER8BIT_WG_NORMAL);
    ASSERT_EQ(pwm_hard_update_ocr(0U, 100U), PWM_ERROR_CONFIG);
}

TEST_F(PwmModule8BitAsyncTimerTestSuite, test_single_8_bit_async_update_ocr)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_8_BIT_ASYNC;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    (void) timer_8_bit_async_stub_set_initialised(true);

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    // Full range mode : the raw compare value is written as is into the duty OCR register
    (void) timer_8_bit_async_set_waveform_generation(0U, TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_hard_update_ocr(0U, 200U), PWM_ERROR_OK);
    ASSERT_EQ(timer_8_bit_async_stub_get_config()->ocra, 200U);
    ASSERT_EQ(pwm_hard_update_ocr(0U, 256U), PWM_ERROR_CONFIG);
}

TEST_F(PwmModule16BitTimerTestSuite, test_single_16_bit_update_ocr)
{
    // Rewriting parts of pwm_config
    pwm_config.hard[0].arch = TIMER_ARCH_16_BIT;
    pwm_config.hard[0].timer_index = 0U;
    pwm_config.hard[0].unit = PWM_HARD_TIMER_UNIT_A;

    (void) timer_16_bit_stub_set_initialised(true);

    const uint32_t cpu_freq = 16 MHz;
    pwm_props_t properties = { .frequency = 1 kHz, .duty_cycle = 30U, .pol = PWM_POLARITY_NORMAL };

    // Phase correct PWM using the ICR register as the TOP value
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    // ICR = 16MHz / (2 * 1 * 1kHz) = 8000
    ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 8000U);
    ASSERT_EQ(pwm_hard_update_ocr(0U, 3200U), PWM_ERROR_OK);
    ASSERT_EQ(timer_16_bit_stub_get_config()->ocra, 3200U);
    // TOP value is left untouched
    ASSERT_EQ(timer_16_bit_stub_get_config()->icr, 8000U);
    // A compare value above the TOP one would drive the output pin to a permanent state
    ASSERT_EQ(pwm_hard_update_ocr(0U, 8001U), PWM_ERROR_CONFIG);

    // Reduced resolution modes bound the compare value to the counter's resolution
    properties.frequency = 1 kHz;
    properties.duty_cycle = 30U;
    properties.pol = PWM_POLARITY_NORMAL;
    (void) timer_16_bit_set_waveform_generation(0U, TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE);
    ASSERT_EQ(pwm_config_single(0U, PWM_TYPE_HARDWARE, &properties, &cpu_freq), PWM_ERROR_OK);
    ASSERT_EQ(pwm_hard_update_ocr(0U, 255U), PWM_ERROR_OK);
    ASSERT_EQ(pwm_hard_update_ocr(0U, 256U), PWM_ERROR_CONFIG);
}


int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}


