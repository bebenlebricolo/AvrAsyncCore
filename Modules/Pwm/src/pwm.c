#include "io.h"
#include "pwm.h"
#include "timebase.h"
#include "timer_8_bit.h"
#include "timer_16_bit.h"
#include "timer_8_bit_async.h"

#include <string.h>


#ifndef PWM_MAX_SOFT_INSTANCES
#define PWM_MAX_SOFT_INSTANCES 1U
#warning "PWM_MAX_SOFT_INSTANCES macro not defined in config.h, fallsback to 1U by default"
#endif

#ifndef PWM_MAX_HARD_INSTANCES
#define PWM_MAX_HARD_INSTANCES 1U
#warning "PWM_MAX_HARD_INSTANCES macro not defined in config.h, fallsback to 1U by default"
#endif


/**
 * @brief Static storage for pwm configuration
 * This is done this way to enhance the dynamic nature of PWMs, so that we can
 * still override their config at anytime (especially frequencies and duty cycles, not)
*/
static struct
{
    uint16_t period;                    /**< Gives the time period in ticks for a single software PWM                           */
    uint16_t switch_tick;               /**< Used to implement duty cycle and events.                                           */
                                        //   The switch tick indicates when a pin has to change its state                       */
    uint16_t last_tick;                 /**< Holds the last tick retrieved from timebase module                                 */
    uint16_t start_tick;                /**< Holds the start tick of the current frame/period retrieved from timebase module    */
    io_state_t state;                   /**< Records the current IO state, so that we can keep track of the duty cycle as well  */
    bool started;                       /**< Records if a specific software pwm is started or not                               */
    struct
    {
        pwm_soft_event_callback_t rising_edge;  /**< Rising edge event  */
        pwm_soft_event_callback_t falling_edge; /**< Falling edge event */
        pwm_soft_event_callback_t toggling;     /**< Toggled pin event  */
        pwm_soft_event_callback_t reset;        /**< Counter reset event*/
    } events;
} soft_config[PWM_MAX_SOFT_INSTANCES] = {0};

#ifdef UNIT_TESTING
void pwm_soft_reset_state_for_tests(void)
{
    memset(soft_config, 0, sizeof(soft_config));
}
#endif


static pwm_error_t pwm_init_single_hard(pwm_hard_static_config_t const * const config);

/**
 * @brief Configures a single timer 8 bit instance based on common parameters
 * @param index         : pwm instance index
 * @param properties    : pwm specifications (aka properties)
 * @param clock_freq      : current CPU frequency
 * @return pwm_error_t  :
 *      PWM_ERROR_OK        : operation succeeded
 *      PWM_ERROR_CONFIG    : PWM configuration error, driver or dependencies were not configured correctly
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when configuring underlying timer, probably a global configuration error
 */
static pwm_error_t configure_timer_8_bit_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq);

/**
 * @brief Configures a single timer 8 bit asynchronous instance based on common parameters
 * @param index         : pwm instance index
 * @param properties    : pwm specifications (aka properties)
 * @param clock_freq      : current CPU frequency
 * @return pwm_error_t  :
 *      PWM_ERROR_OK        : operation succeeded
 *      PWM_ERROR_CONFIG    : PWM configuration error, driver or dependencies were not configured correctly
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when configuring underlying timer, probably a global configuration error
 */
static pwm_error_t configure_timer_8_bit_async_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq);

/**
 * @brief Configures a single timer 16 bit instance based on common parameters
 * @param index         : pwm instance index
 * @param properties    : pwm specifications (aka properties)
 * @param clock_freq      : current CPU frequency
 * @return pwm_error_t  :
 *      PWM_ERROR_OK        : operation succeeded
 *      PWM_ERROR_CONFIG    : PWM configuration error, driver or dependencies were not configured correctly
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when configuring underlying timer, probably a global configuration error
 */
static pwm_error_t configure_timer_16_bit_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq);

/**
 * @brief Verifies that pwm index fits within the range
 *
 * @param index     : index to be checked
 * @return true     : index is valid and can be used without buffer overflow issues
 * @return false    : index is out of range and cannot be used as is.
 */
static inline bool type_valid(const pwm_type_t type);
static inline bool index_valid(const uint8_t index, const pwm_type_t type);

pwm_error_t pwm_init(void)
{
    pwm_error_t err = PWM_ERROR_OK;

    // Iterate over pwm_config and search hard configurations
    for (uint8_t i = 0 ; i < PWM_MAX_HARD_INSTANCES ; i++)
    {
        const pwm_error_t current_err = pwm_init_single_hard(&pwm_config.hard[i]);
        if ((PWM_ERROR_OK != current_err) && (PWM_ERROR_OK == err))
        {
            err = current_err;
        }
    }

    if (err != PWM_ERROR_OK)
    {
        err = PWM_ERROR_CONFIG;
    }

    return err;
}


static pwm_error_t check_initialisation(pwm_hard_static_config_t const * const config)
{
    pwm_error_t err = PWM_ERROR_OK;
    bool timer_initialised = false;
    timer_error_t timerr = TIMER_ERROR_OK;
    switch(config->arch)
    {
        case TIMER_ARCH_8_BIT:
            timerr = timer_8_bit_is_initialised(config->timer_index, &timer_initialised);
            break;

        case TIMER_ARCH_8_BIT_ASYNC:
            timerr = timer_8_bit_async_is_initialised(config->timer_index, &timer_initialised);
            break;

        case TIMER_ARCH_16_BIT:
            timerr = timer_16_bit_is_initialised(config->timer_index, &timer_initialised);
            break;

        default:
            err = PWM_ERROR_CONFIG;
            break;
    }
    // Handle the valid timer arch cases when api failed
    if ((PWM_ERROR_OK == err) && (TIMER_ERROR_OK != timerr))
    {
        err = PWM_ERROR_CONFIG;
    }

    // Reject requests if timer drivers are not initialised beforehand
    if(false == timer_initialised)
    {
        err = PWM_ERROR_CONFIG;
    }

    return err;
}

// This function essentially checks timer are setup correctly
// and initialisation steps were performed prior to use the pwm driver.
static pwm_error_t pwm_init_single_hard(pwm_hard_static_config_t const * const config)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;

    ret = check_initialisation(config);
    if(PWM_ERROR_OK == ret)
    {
        switch(config->arch)
        {
            case TIMER_ARCH_8_BIT:
                timerr = timer_8_bit_stop(config->timer_index);
                break;

            case TIMER_ARCH_8_BIT_ASYNC:
                timerr = timer_8_bit_async_stop(config->timer_index);
                break;

            case TIMER_ARCH_16_BIT:
                timerr = timer_16_bit_stop(config->timer_index);
                break;

            default:
                ret = PWM_ERROR_CONFIG;
                break;
        }
    }


    // Timer should be already initialised, otherwise we are trying to use peripheral in an undefined state
    // that might not behave as we expect.
    if (TIMER_ERROR_OK != timerr)
    {
        ret = PWM_ERROR_CONFIG;
    }

    return ret;
}

pwm_error_t pwm_start(const uint8_t index, const pwm_type_t type)
{
    pwm_error_t ret = PWM_ERROR_OK;
    if (false == type_valid(type))
    {
        return PWM_ERROR_CONFIG;
    }
    if (!index_valid(index, type))
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    if( PWM_TYPE_SOFTWARE == type)
    {
        // Start software PWM
        pwm_soft_static_config_t * config = &pwm_config.soft[index];
        // A null period means the software PWM has not been configured yet
        if (0U == soft_config[index].period)
        {
            return PWM_ERROR_CONFIG;
        }
        timebase_error_t timberr = TIMEBASE_ERROR_OK;
        io_error_t ioerr = IO_ERROR_OK;

        ioerr = io_write(config->io_index, config->safe_state);
        if(IO_ERROR_OK != ioerr)
        {
            ret = PWM_ERROR_IO_ISSUE;
        }

        // Handling timebase module interaction
        if(PWM_ERROR_OK == ret)
        {
            uint16_t tick = 0;
            timberr = timebase_get_tick(config->timebase_index, &tick);
            if(TIMEBASE_ERROR_OK != timberr)
            {
                ret = PWM_ERROR_TIMEBASE_ISSUE;
            }
            else
            {
                soft_config[index].start_tick = tick;
                soft_config[index].last_tick = tick;
                soft_config[index].state = config->safe_state;
                soft_config[index].started = true;
            }
        }
    }
    else
    {
        pwm_hard_static_config_t * config = &pwm_config.hard[index];
        timer_error_t timerr = TIMER_ERROR_OK;
        switch(config->arch)
        {
            case TIMER_ARCH_8_BIT :
                timerr = timer_8_bit_start(config->timer_index);
                break;

            case TIMER_ARCH_8_BIT_ASYNC :
                timerr = timer_8_bit_async_start(config->timer_index);
                break;

            case TIMER_ARCH_16_BIT :
                timerr = timer_16_bit_start(config->timer_index);
                break;

            default:
                ret = PWM_ERROR_CONFIG;
                break;
        }

        // Caught some issue with the timer drivers
        if(TIMER_ERROR_OK != timerr)
        {
            ret = PWM_ERROR_TIMER_ISSUE;
        }
    }

    return ret;
}

pwm_error_t pwm_stop(const uint8_t index, const pwm_type_t type)
{
    pwm_error_t ret = PWM_ERROR_OK;
    if (false == type_valid(type))
    {
        return PWM_ERROR_CONFIG;
    }
    if (!index_valid(index, type))
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    if( PWM_TYPE_SOFTWARE == type)
    {
        // Stop software pwm
        pwm_soft_static_config_t * config = &pwm_config.soft[index];
        io_error_t ioerr = io_write(config->io_index, config->safe_state);
        if(IO_ERROR_OK != ioerr)
        {
            ret = PWM_ERROR_IO_ISSUE;
        }
        else
        {
            soft_config[index].started = false;
            soft_config[index].state = config->safe_state;
        }
    }
    else
    {
        pwm_hard_static_config_t * config = &pwm_config.hard[index];
        timer_error_t timerr = TIMER_ERROR_OK;
        switch(config->arch)
        {
            case TIMER_ARCH_8_BIT :
                timerr = timer_8_bit_stop(config->timer_index);
                break;

            case TIMER_ARCH_8_BIT_ASYNC :
                timerr = timer_8_bit_async_stop(config->timer_index);
                break;

            case TIMER_ARCH_16_BIT :
                timerr = timer_16_bit_stop(config->timer_index);
                break;

            default:
                ret = PWM_ERROR_CONFIG;
                break;
        }

        // Caught some issue with the timer drivers
        if(TIMER_ERROR_OK != timerr)
        {
            ret = PWM_ERROR_TIMER_ISSUE;
        }
    }

    return ret;
}

pwm_error_t pwm_start_all(void)
{
    pwm_error_t ret = PWM_ERROR_OK;

    // Software based PWM instances are processed first, then hardware based ones.
    // Errors do not stop the whole process : every single PWM instance is started no matter what,
    // and the first encountered error is brought back to the caller for diagnosis purposes
    for (uint8_t i = 0 ; i < PWM_MAX_SOFT_INSTANCES ; i++)
    {
        const pwm_error_t err = pwm_start(i, PWM_TYPE_SOFTWARE);
        if ((PWM_ERROR_OK != err) && (PWM_ERROR_OK == ret))
        {
            ret = err;
        }
    }

    for (uint8_t i = 0 ; i < PWM_MAX_HARD_INSTANCES ; i++)
    {
        const pwm_error_t err = pwm_start(i, PWM_TYPE_HARDWARE);
        if ((PWM_ERROR_OK != err) && (PWM_ERROR_OK == ret))
        {
            ret = err;
        }
    }

    return ret;
}

pwm_error_t pwm_stop_all(void)
{
    pwm_error_t ret = PWM_ERROR_OK;

    // Software based PWM instances are processed first, then hardware based ones.
    // Errors do not stop the whole process : every single PWM instance is stopped no matter what,
    // and the first encountered error is brought back to the caller for diagnosis purposes
    for (uint8_t i = 0 ; i < PWM_MAX_SOFT_INSTANCES ; i++)
    {
        const pwm_error_t err = pwm_stop(i, PWM_TYPE_SOFTWARE);
        if ((PWM_ERROR_OK != err) && (PWM_ERROR_OK == ret))
        {
            ret = err;
        }
    }

    for (uint8_t i = 0 ; i < PWM_MAX_HARD_INSTANCES ; i++)
    {
        const pwm_error_t err = pwm_stop(i, PWM_TYPE_HARDWARE);
        if ((PWM_ERROR_OK != err) && (PWM_ERROR_OK == ret))
        {
            ret = err;
        }
    }

    return ret;
}

pwm_error_t pwm_config_single(const uint8_t index, const pwm_type_t type, pwm_props_t * const properties, const uint32_t * clock_freq)
{
    pwm_error_t ret = PWM_ERROR_OK;
    if (false == type_valid(type))
    {
        return PWM_ERROR_CONFIG;
    }
    if (!index_valid(index, type))
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    if ((NULL == properties) || (NULL == clock_freq))
    {
        return PWM_ERROR_NULL_POINTER;
    }

    if ((0U == properties->frequency) || (0U == *clock_freq) || (properties->duty_cycle > 100U))
    {
        return PWM_ERROR_CONFIG;
    }

    if (PWM_TYPE_HARDWARE == type)
    {
        pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

        // At this point the accumulator should be 0, otherwise it means the generated PWM is not slow enough
        // and this driver does not support it for now
        switch(timer_config->arch)
        {
            case TIMER_ARCH_8_BIT:
                ret = configure_timer_8_bit_single(index, properties, clock_freq);
                break;

            case TIMER_ARCH_8_BIT_ASYNC:
                ret = configure_timer_8_bit_async_single(index, properties, clock_freq);
                break;

            case TIMER_ARCH_16_BIT:
                ret = configure_timer_16_bit_single(index, properties, clock_freq);
                break;

            default:
                ret = PWM_ERROR_CONFIG;
                break;

        }
    }
    // Software based PWM
    else
    {
        pwm_soft_static_config_t * timer_config = &pwm_config.soft[index];
        io_error_t err = io_write(timer_config->io_index, timer_config->safe_state);
        if (IO_ERROR_OK != err)
        {
            ret = PWM_ERROR_CONFIG;
        }

        // Same, reject timebase misinitialisation as well
        bool timebase_initialised = false;
        timebase_error_t timberr = timebase_is_initialised(timer_config->timebase_index, &timebase_initialised);
        if(TIMEBASE_ERROR_OK != timberr || false == timebase_initialised)
        {
            ret = PWM_ERROR_CONFIG;
        }
        uint16_t period = 0;

        if(PWM_ERROR_OK == ret)
        {
            timberr = timebase_compute_period_from_frequency(timer_config->timebase_index, &properties->frequency, TIMEBASE_FREQUENCY_HZ, &period);
            if((TIMEBASE_ERROR_OK != timberr) || (0U == period))
            {
                ret = PWM_ERROR_CONFIG;
            }
        }

        // Transaction with IO driver and Timebase Module are validated, we can now start to work with the registered pin.
        if (PWM_ERROR_OK == ret)
        {
            soft_config[index].period = period;
            soft_config[index].switch_tick = ((uint32_t) properties->duty_cycle * period) / 100U;
        }
    }

    return ret;
}


static pwm_error_t configure_timer_8_bit_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq)
{
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_error_t ret = PWM_ERROR_OK;

    uint8_t ocr_value = 0;
    uint16_t prescaler_value = 1U;

    timer_8_bit_prescaler_selection_t prescaler = TIMER8BIT_CLK_NO_CLOCK;
    timer_8_bit_waveform_generation_t waveform = TIMER8BIT_WG_NORMAL;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    // Compute closest prescaler first
    timerr = timer_8_bit_compute_closest_prescaler(clock_freq, &properties->frequency, &prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_CONFIG;
    }
    prescaler_value = timer_8_bit_prescaler_to_value(prescaler);
    if (0U == prescaler_value)
    {
        return PWM_ERROR_CONFIG;
    }
    timerr = timer_8_bit_set_prescaler(timer_config->timer_index, prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // We need to probe the waveform generation modes from Timer driver because it drives the way we configure a PWM afterwards
    // (Because timer8 bit has some limitations when it comes to having PWMs with full frequency and duty cycle control, a lot depends on the Waveform Generation)
    timerr = timer_8_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Handles the hardware PWM unit A or B
    if ( PWM_HARD_TIMER_UNIT_A == timer_config->unit)
    {
        // The waveform selection mode tells us about the kind of desired PWM
        switch(waveform)
        {
            // TOP value is set to 255
            case TIMER8BIT_WG_PWM_FAST_FULL_RANGE:
            case TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE:
            {
                // Select the polarity
                if(properties->pol == PWM_POLARITY_NORMAL)
                {
                    // When OCRA is hit, output pin should be cleared (means that output pin is SET high when counter reaches TOP)
                    timerr = timer_8_bit_set_compare_match_A(timer_config->timer_index, TIMER8BIT_CMOD_CLEAR_OCnX);
                }
                else
                {
                    // When OCRA is hit, output pin should be set (means that output pin is CLEARED low when counter reaches TOP)
                    timerr = timer_8_bit_set_compare_match_A(timer_config->timer_index, TIMER8BIT_CMOD_SET_OCnX);
                }
                if(TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                // OCRA value represents the duty_cycle value now
                ocr_value = (properties->duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U;
                timerr = timer_8_bit_set_ocra_register_value(timer_config->timer_index, ocr_value);
                if(TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                // Properties object needs to be updated with the actual frequency used by the timer
                // As per datasheet, Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1)),
                // whereas Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                if (TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE == waveform)
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * 2U * COUNTER_MAX_VALUE_8_BIT));
                }
                else
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * (COUNTER_MAX_VALUE_8_BIT + 1U)));
                }

                break;
            }
            // TOP value is controlled by OCRA value
            case TIMER8BIT_WG_PWM_FAST_OCRA_MAX:
            case TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
                // Here, the only configuration that will make the pin work as a real PWM output (wihtout glitches) is the TIMER8BIT_CMOD_TOGGLE_OCnX
                // So it will effectively divide the output frequency by 2 in both Fast PWM mode and Phase correct PWM mode (which already divides output frequency by 2)
                timerr = timer_8_bit_set_compare_match_A(timer_config->timer_index, TIMER8BIT_CMOD_TOGGLE_OCnX);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                if (TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform)
                {
                    // In Phase correct PWM mode, the counter reaches the OCRA register (acting as the TOP value) once per period,
                    // so the toggling output pin needs two full periods to complete a single cycle : f_OCnx = f_clk_I/O / (2 * 2 * N * TOP)
                    uint32_t computed_ocra = (*clock_freq / (prescaler_value * 4U * properties->frequency));
                    if ((0U == computed_ocra) || (computed_ocra > COUNTER_MAX_VALUE_8_BIT))
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    ocr_value = (uint8_t) computed_ocra;
                }
                else
                {
                    uint32_t computed_ocra = (*clock_freq / (prescaler_value * properties->frequency));
                    if (computed_ocra < 2U)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    computed_ocra -= 1U;
                    // Trying to compensate for the 50% duty cycle and toggling mode which halves the output frequency
                    if(computed_ocra > 2U )
                    {
                        computed_ocra /= 2U;
                    }
                    if (computed_ocra > COUNTER_MAX_VALUE_8_BIT)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    ocr_value = (uint8_t) computed_ocra;
                }
                if (0U == ocr_value)
                {
                    // Requested frequency is too high to be achieved using this configuration
                    return PWM_ERROR_CONFIG;
                }
                // Note : no prescaler arbitration can improve the OCRA resolution here.
                // The closest prescaler search already selected the lowest prescaler which keeps the OCRA value
                // within its 8 bit range, so if OCRA still comes out too small, then the requested frequency is
                // simply out of reach for this mode : a higher prescaler would only lower the output frequency even further.
                timerr = timer_8_bit_set_ocra_register_value(timer_config->timer_index, ocr_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                // Properties object needs to be updated with the actual frequency used by the timer
                // Note that OCRA needs to be multiplied by 2 because of the toggling nature of the output pin ;
                // So it behaves as if ocra was twice as large with a normal COMP mode switching
                if (TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform)
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * 4U * ocr_value));
                }
                else
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocr_value + 1U) * 2U));
                }
                properties->duty_cycle = 50U;
                break;

            // Misconfigured Timer, could not proceed further
            case TIMER8BIT_WG_CTC:
            case TIMER8BIT_WG_NORMAL:
            default:
                return PWM_ERROR_CONFIG;
        }

    }
    // UNIT B has a different treatment than UNIT A on timer 8 bit and variants
    else /* UNIT B */
    {
        // Select the polarity
        if(properties->pol == PWM_POLARITY_NORMAL)
        {
            // When OCRB is hit, output pin should be cleared (means that output pin is SET high when counter reaches TOP)
            timerr = timer_8_bit_set_compare_match_B(timer_config->timer_index, TIMER8BIT_CMOD_CLEAR_OCnX);
        }
        else
        {
            // When OCRB is hit, output pin should be set (means that output pin is CLEARED low when counter reaches TOP)
            timerr = timer_8_bit_set_compare_match_B(timer_config->timer_index, TIMER8BIT_CMOD_SET_OCnX);
        }

        // The waveform selection mode tells us about the kind of desired PWM
        switch(waveform)
        {
            // TOP value is set to 255
            // This configuration is valid for fixed frequency PWM with precise control over duty_cycle
            case TIMER8BIT_WG_PWM_FAST_FULL_RANGE:
            case TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE:
            {
                // OCRB value represents the duty_cycle value now
                ocr_value = (properties->duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U;
                timerr = timer_8_bit_set_ocrb_register_value(timer_config->timer_index, ocr_value);
                if(TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                // As per datasheet, Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1)),
                // whereas Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                if (TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE == waveform)
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * 2U * COUNTER_MAX_VALUE_8_BIT));
                }
                else
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * (COUNTER_MAX_VALUE_8_BIT + 1U)));
                }
                break;
            }

            // TOP value is controlled by OCRA value
            case TIMER8BIT_WG_PWM_FAST_OCRA_MAX:
            case TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
            {

                // Compute exact frequency value for OCRA
                // We don't try to modify OCRA value to compensate for 50% output frequency, because in this case
                // the output pin is not toggled
                if (TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform)
                {
                    // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                    uint32_t computed_ocra = (*clock_freq / (prescaler_value * 2U * properties->frequency));
                    if ((0U == computed_ocra) || (computed_ocra > COUNTER_MAX_VALUE_8_BIT))
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    ocr_value = (uint8_t) computed_ocra;
                }
                else
                {
                    uint32_t quotient = (*clock_freq / ((uint32_t) prescaler_value * properties->frequency));
                    if (quotient < 2U)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    uint32_t computed_ocra = quotient - 1U;
                    // The integer division performed by the closest prescaler search can make the computed OCRA value
                    // slightly too big to fit into the timer's 8 bit register, in which case a higher prescaler is used
                    // to scale it back into the register's range (at the cost of a coarser frequency resolution)
                    while (computed_ocra > COUNTER_MAX_VALUE_8_BIT)
                    {
                        // Requested frequency is too low to be achieved using this configuration,
                        // even with the highest available prescaler
                        if (TIMER8BIT_CLK_PRESCALER_1024 == prescaler)
                        {
                            return PWM_ERROR_CONFIG;
                        }
                        prescaler = (timer_8_bit_prescaler_selection_t) (prescaler + 1U);
                        prescaler_value = timer_8_bit_prescaler_to_value(prescaler);
                        timerr = timer_8_bit_set_prescaler(timer_config->timer_index, prescaler);
                        if (TIMER_ERROR_OK != timerr)
                        {
                            return PWM_ERROR_TIMER_ISSUE;
                        }
                        quotient = (*clock_freq / ((uint32_t) prescaler_value * properties->frequency));
                        if (quotient < 2U)
                        {
                            return PWM_ERROR_CONFIG;
                        }
                        computed_ocra = quotient - 1U;
                    }
                    ocr_value = (uint8_t) computed_ocra;
                }
                if (0U == ocr_value)
                {
                    // Requested frequency is too high to be achieved using this configuration
                    return PWM_ERROR_CONFIG;
                }
                // Set timer ocra value, to control output frequency
                timerr = timer_8_bit_set_ocra_register_value(timer_config->timer_index, ocr_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                if (TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform)
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * 2U * ocr_value));
                }
                else
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocr_value + 1U)));
                }

                // Compute exact duty cycle value for OCRB (reuse the ocr_value variable)
                ocr_value = (properties->duty_cycle * ocr_value) / 100U;
                // Set timer ocrb value, to control duty_cycle
                timerr = timer_8_bit_set_ocrb_register_value(timer_config->timer_index, ocr_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                break;
            }
            // Misconfigured Timer, could not proceed further
            case TIMER8BIT_WG_CTC:
            case TIMER8BIT_WG_NORMAL:
            default:
                return PWM_ERROR_CONFIG;
        }
    }
    return ret;
}

// Timer 8 bit async share the same infrastructure as the 8 bit one
static pwm_error_t configure_timer_8_bit_async_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq)
{
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_error_t ret = PWM_ERROR_OK;

    uint8_t ocr_value = 0;
    uint16_t prescaler_value = 1U;

    timer_8_bit_async_prescaler_selection_t prescaler = TIMER8BIT_ASYNC_CLK_NO_CLOCK;
    timer_8_bit_async_waveform_generation_t waveform = TIMER8BIT_ASYNC_WG_NORMAL;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    // Compute closest prescaler first
    timerr = timer_8_bit_async_compute_closest_prescaler(clock_freq, &properties->frequency, &prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_CONFIG;
    }
    prescaler_value = timer_8_bit_async_prescaler_to_value(prescaler);
    if (0U == prescaler_value)
    {
        return PWM_ERROR_CONFIG;
    }
    timerr = timer_8_bit_async_set_prescaler(timer_config->timer_index, prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // We need to probe the waveform generation modes from Timer driver because it drives the way we configure a PWM afterwards
    // (Because timer8 bit has some limitations when it comes to having PWMs with full frequency and duty cycle control, a lot depends on the Waveform Generation)
    timerr = timer_8_bit_async_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Handles the hardware PWM unit A or B
    if ( PWM_HARD_TIMER_UNIT_A == timer_config->unit)
    {
        // The waveform selection mode tells us about the kind of desired PWM
        switch(waveform)
        {
            // TOP value is set to 255
            case TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE:
            case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE:
            {
                // Select the polarity
                if(properties->pol == PWM_POLARITY_NORMAL)
                {
                    // When OCRA is hit, output pin should be cleared (means that output pin is SET high when counter reaches TOP)
                    timerr = timer_8_bit_async_set_compare_match_A(timer_config->timer_index, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX);
                }
                else
                {
                    // When OCRA is hit, output pin should be set (means that output pin is CLEARED low when counter reaches TOP)
                    timerr = timer_8_bit_async_set_compare_match_A(timer_config->timer_index, TIMER8BIT_ASYNC_CMOD_SET_OCnX);
                }
                if(TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                // OCRA value represents the duty_cycle value now
                ocr_value = (properties->duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U;
                timerr = timer_8_bit_async_set_ocra_register_value(timer_config->timer_index, ocr_value);
                if(TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                // Properties object needs to be updated with the actual frequency used by the timer
                // As per datasheet, Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1)),
                // whereas Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                if (TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE == waveform)
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * 2U * COUNTER_MAX_VALUE_8_BIT));
                }
                else
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * (COUNTER_MAX_VALUE_8_BIT + 1U)));
                }

                break;
            }
            // TOP value is controlled by OCRA value
            case TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX:
            case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX:
                // Here, the only configuration that will make the pin work as a real PWM output (wihtout glitches) is the TIMER8BIT_CMOD_TOGGLE_OCnX
                // So it will effectively divide the output frequency by 2 in both Fast PWM mode and Phase correct PWM mode (which already divides output frequency by 2)
                timerr = timer_8_bit_async_set_compare_match_A(timer_config->timer_index, TIMER8BIT_ASYNC_CMOD_TOGGLE_OCnX);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                if (TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform)
                {
                    // In Phase correct PWM mode, the counter reaches the OCRA register (acting as the TOP value) once per period,
                    // so the toggling output pin needs two full periods to complete a single cycle : f_OCnx = f_clk_I/O / (2 * 2 * N * TOP)
                    uint32_t computed_ocra = (*clock_freq / (prescaler_value * 4U * properties->frequency));
                    if ((0U == computed_ocra) || (computed_ocra > COUNTER_MAX_VALUE_8_BIT))
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    ocr_value = (uint8_t) computed_ocra;
                }
                else
                {
                    uint32_t computed_ocra = (*clock_freq / (prescaler_value * properties->frequency));
                    if (computed_ocra < 2U)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    computed_ocra -= 1U;
                    // Trying to compensate for the 50% duty cycle and toggling mode which halves the output frequency
                    if(computed_ocra > 2U )
                    {
                        computed_ocra /= 2U;
                    }
                    if (computed_ocra > COUNTER_MAX_VALUE_8_BIT)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    ocr_value = (uint8_t) computed_ocra;
                }
                if (0U == ocr_value)
                {
                    // Requested frequency is too high to be achieved using this configuration
                    return PWM_ERROR_CONFIG;
                }
                // Note : no prescaler arbitration can improve the OCRA resolution here.
                // The closest prescaler search already selected the lowest prescaler which keeps the OCRA value
                // within its 8 bit range, so if OCRA still comes out too small, then the requested frequency is
                // simply out of reach for this mode : a higher prescaler would only lower the output frequency even further.
                timerr = timer_8_bit_async_set_ocra_register_value(timer_config->timer_index, ocr_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                // Properties object needs to be updated with the actual frequency used by the timer
                // Note that OCRA needs to be multiplied by 2 because of the toggling nature of the output pin ;
                // So it behaves as if ocra was twice as large with a normal COMP mode switching
                if (TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform)
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * 4U * ocr_value));
                }
                else
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocr_value + 1U) * 2U));
                }
                properties->duty_cycle = 50U;

                break;

            // Misconfigured Timer, could not proceed further
            case TIMER8BIT_ASYNC_WG_CTC:
            case TIMER8BIT_ASYNC_WG_NORMAL:
            default:
                return PWM_ERROR_CONFIG;
        }

    }
    // UNIT B has a different treatment than UNIT A on timer 8 bit and variants
    else /* UNIT B */
    {
        // Select the polarity
        if(properties->pol == PWM_POLARITY_NORMAL)
        {
            // When OCRB is hit, output pin should be cleared (means that output pin is SET high when counter reaches TOP)
            timerr = timer_8_bit_async_set_compare_match_B(timer_config->timer_index, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX);
        }
        else
        {
            // When OCRB is hit, output pin should be set (means that output pin is CLEARED low when counter reaches TOP)
            timerr = timer_8_bit_async_set_compare_match_B(timer_config->timer_index, TIMER8BIT_ASYNC_CMOD_SET_OCnX);
        }

        // The waveform selection mode tells us about the kind of desired PWM
        switch(waveform)
        {
            // TOP value is set to 255
            // This configuration is valid for fixed frequency PWM with precise control over duty_cycle
            case TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE:
            case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE:
            {
                // OCRB value represents the duty_cycle value now
                ocr_value = (properties->duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U;
                timerr = timer_8_bit_async_set_ocrb_register_value(timer_config->timer_index, ocr_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                // As per datasheet, Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1)),
                // whereas Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                if (TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE == waveform)
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * 2U * COUNTER_MAX_VALUE_8_BIT));
                }
                else
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * (COUNTER_MAX_VALUE_8_BIT + 1U)));
                }

                break;
            }

            // TOP value is controlled by OCRA value
            case TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX:
            case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX:
            {

                // Compute exact frequency value for OCRA
                // We don't try to modify OCRA value to compensate for 50% output frequency, because in this case
                // the output pin is not toggled
                if (TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform)
                {
                    // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                    uint32_t computed_ocra = (*clock_freq / (prescaler_value * 2U * properties->frequency));
                    if ((0U == computed_ocra) || (computed_ocra > COUNTER_MAX_VALUE_8_BIT))
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    ocr_value = (uint8_t) computed_ocra;
                }
                else
                {
                    uint32_t quotient = (*clock_freq / ((uint32_t) prescaler_value * properties->frequency));
                    if (quotient < 2U)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    uint32_t computed_ocra = quotient - 1U;
                    // The integer division performed by the closest prescaler search can make the computed OCRA value
                    // slightly too big to fit into the timer's 8 bit register, in which case a higher prescaler is used
                    // to scale it back into the register's range (at the cost of a coarser frequency resolution)
                    while (computed_ocra > COUNTER_MAX_VALUE_8_BIT)
                    {
                        // Requested frequency is too low to be achieved using this configuration,
                        // even with the highest available prescaler
                        if (TIMER8BIT_ASYNC_CLK_PRESCALER_1024 == prescaler)
                        {
                            return PWM_ERROR_CONFIG;
                        }
                        prescaler = (timer_8_bit_async_prescaler_selection_t) (prescaler + 1U);
                        prescaler_value = timer_8_bit_async_prescaler_to_value(prescaler);
                        timerr = timer_8_bit_async_set_prescaler(timer_config->timer_index, prescaler);
                        if (TIMER_ERROR_OK != timerr)
                        {
                            return PWM_ERROR_TIMER_ISSUE;
                        }
                        quotient = (*clock_freq / ((uint32_t) prescaler_value * properties->frequency));
                        if (quotient < 2U)
                        {
                            return PWM_ERROR_CONFIG;
                        }
                        computed_ocra = quotient - 1U;
                    }
                    ocr_value = (uint8_t) computed_ocra;
                }
                if (0U == ocr_value)
                {
                    // Requested frequency is too high to be achieved using this configuration
                    return PWM_ERROR_CONFIG;
                }
                // Set timer ocra value, to control output frequency
                timerr = timer_8_bit_async_set_ocra_register_value(timer_config->timer_index, ocr_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                if (TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform)
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * 2U * ocr_value));
                }
                else
                {
                    properties->frequency = (*clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocr_value + 1U)));
                }

                // Compute exact duty cycle value for OCRB (reuse the ocr_value variable)
                ocr_value = (properties->duty_cycle * ocr_value) / 100U;
                // Set timer ocrb value, to control duty_cycle
                timerr = timer_8_bit_async_set_ocrb_register_value(timer_config->timer_index, ocr_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                break;
            }
            // Misconfigured Timer, could not proceed further
            case TIMER8BIT_ASYNC_WG_CTC:
            case TIMER8BIT_ASYNC_WG_NORMAL:
            default:
                return PWM_ERROR_CONFIG;
        }
    }
    return ret;
}

/**
 * @brief Retrieves the current time resolution (either 8, 9, 10 or 16 bits) based on the given waveform generation mode
 *
 * @param waveform  : waveform generation mode used by hardware timer implementation
 * @return converted value, or TIMER_GENERIC_RESOLUTION_UNDEFINED if input waveform does not match a valid selection
 */
static timer_generic_resolution_t derive_16_bit_timer_resolution_from_waveform_selection(const timer_16_bit_waveform_generation_t waveform)
{
    timer_generic_resolution_t resolution = TIMER_GENERIC_RESOLUTION_UNDEFINED;
    switch(waveform)
    {
        // TOP value is set to 255
        case TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE:
            resolution = TIMER_GENERIC_RESOLUTION_8_BIT;
            break;

        // TOP value is set to 511
        case TIMER16BIT_WG_PWM_FAST_9_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE:
            resolution = TIMER_GENERIC_RESOLUTION_9_BIT;
            break;

        // Top value is set to 1023
        case TIMER16BIT_WG_PWM_FAST_10_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE:
            resolution = TIMER_GENERIC_RESOLUTION_10_BIT;
            break;
        // TOP value is governed by ICR register
        case TIMER16BIT_WG_PWM_FAST_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX:
        case TIMER16BIT_WG_PWM_FAST_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX:
            resolution = TIMER_GENERIC_RESOLUTION_16_BIT;
            break;

        // Misconfigured Timer, could not proceed further
        // The following modes are generally used to trigger interrupts and are not used as PWM modes
        // In this context, those values are not valid
        case TIMER16BIT_WG_NORMAL:
        case TIMER16BIT_WG_CTC_ICR_MAX:
        case TIMER16BIT_WG_CTC_OCRA_MAX:
        default :
            break;
    }

    return resolution;
}

/* Compute a compare value and escalate the prescaler while it exceeds the
 * 16-bit range. minimum_value is checked before the optional toggle halving. */
static pwm_error_t compute_16_bit_pwm_value(pwm_hard_static_config_t const * const timer_config,
                                            const uint32_t * const clock_freq,
                                            const uint32_t frequency,
                                            const uint8_t factor,
                                            const uint32_t minimum_value,
                                            const bool subtract_one,
                                            const bool halve,
                                            timer_16_bit_prescaler_selection_t * const prescaler,
                                            uint16_t * const prescaler_value,
                                            uint32_t * const computed_value)
{
    for (;;)
    {
        if (0U == *prescaler_value)
        {
            return PWM_ERROR_CONFIG;
        }

        uint32_t quotient = (*clock_freq / ((uint32_t) *prescaler_value * factor * frequency));
        if (0U == quotient)
        {
            return PWM_ERROR_CONFIG;
        }

        uint32_t value = subtract_one ? quotient - 1U : quotient;
        if (value < minimum_value)
        {
            return PWM_ERROR_CONFIG;
        }
        if ((true == halve) && (value > 2U))
        {
            value /= 2U;
        }
        if (0U == value)
        {
            return PWM_ERROR_CONFIG;
        }
        if (value <= COUNTER_MAX_VALUE_16_BIT)
        {
            *computed_value = value;
            return PWM_ERROR_OK;
        }

        // A larger prescaler is the only way to bring the value back into range
        if (TIMER16BIT_CLK_PRESCALER_1024 == *prescaler)
        {
            return PWM_ERROR_CONFIG;
        }
        *prescaler = (timer_16_bit_prescaler_selection_t) (*prescaler + 1U);
        *prescaler_value = timer_16_bit_prescaler_to_value(*prescaler);
        timer_error_t timerr = timer_16_bit_set_prescaler(timer_config->timer_index, *prescaler);
        if (TIMER_ERROR_OK != timerr)
        {
            return PWM_ERROR_TIMER_ISSUE;
        }
    }
}

/**
 * @brief Specifically targets and configures a single 16 bit hardware timer using PWM expected properties, PWM instance and current timer's input clock frequency
 *
 * @param index         : index of the referenced PWM instance as per configured in static PWM driver configuration table
 * @param properties    : expected (or desired) PWM properties
 * @param clock_freq    : current timer's input clock frequency
 * @return pwm_error_t
 *      PWM_ERROR_OK          : configuration is successful
 *      PWM_ERROR_TIMER_ISSUE : encountered an issue with the underlying timer's capabilities and / or configuration
 *      PWM_ERROR_CONFIG      : something is off in the base configuration of either PWM driver or underlying timer 16 bit driver (waveform generation can be off for instance)
 */
static pwm_error_t configure_timer_16_bit_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq)
{
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_error_t ret = PWM_ERROR_OK;

    uint16_t ocr_value = 0;

    timer_16_bit_prescaler_selection_t prescaler = TIMER16BIT_CLK_NO_CLOCK;
    timer_16_bit_waveform_generation_t waveform = TIMER16BIT_WG_NORMAL;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];
    uint16_t prescaler_value = 1U;

    // We need to probe the waveform generation modes from Timer driver because it drives the way we configure a PWM afterwards
    // (Because timer8 bit has some limitations when it comes to having PWMs with full frequency and duty cycle control, a lot depends on the Waveform Generation)
    timerr = timer_16_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Retrieve actual current timer resolution based on current waveform generation mode as per set in timer 16 bit registers
    timer_generic_resolution_t resolution = derive_16_bit_timer_resolution_from_waveform_selection(waveform);

    // Compute closest prescaler first
    timerr = timer_16_bit_compute_closest_prescaler(clock_freq, &properties->frequency, resolution, &prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_CONFIG;
    }

    timerr = timer_16_bit_set_prescaler(timer_config->timer_index, prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }
    prescaler_value = timer_16_bit_prescaler_to_value(prescaler);
    if (0U == prescaler_value)
    {
        return PWM_ERROR_CONFIG;
    }


    // Select the polarity globally, checking special cases later on
    if( PWM_HARD_TIMER_UNIT_A == timer_config->unit)
    {
        if(properties->pol == PWM_POLARITY_NORMAL)
        {
            // When OCRA is hit, output pin should be cleared (means that output pin is SET high when counter reaches TOP)
            timerr = timer_16_bit_set_compare_match_A(timer_config->timer_index, TIMER16BIT_CMOD_CLEAR_OCnX);
        }
        else
        {
            // When OCRA is hit, output pin should be set (means that output pin is CLEARED low when counter reaches TOP)
            timerr = timer_16_bit_set_compare_match_A(timer_config->timer_index, TIMER16BIT_CMOD_SET_OCnX);
        }
    }
    else
    {
        if(properties->pol == PWM_POLARITY_NORMAL)
        {
            // When OCRA is hit, output pin should be cleared (means that output pin is SET high when counter reaches TOP)
            timerr = timer_16_bit_set_compare_match_B(timer_config->timer_index, TIMER16BIT_CMOD_CLEAR_OCnX);
        }
        else
        {
            // When OCRA is hit, output pin should be set (means that output pin is CLEARED low when counter reaches TOP)
            timerr = timer_16_bit_set_compare_match_B(timer_config->timer_index, TIMER16BIT_CMOD_SET_OCnX);
        }
    }

    if(TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // The waveform selection mode tells us about the kind of desired PWM
    switch(waveform)
    {
        // TOP value is set to 255
        case TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE:
            // OCR value represents duty_cycle
            ocr_value = (properties->duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U;
            if( PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr |= timer_16_bit_set_ocra_register_value(timer_config->timer_index, &ocr_value);
            }
            else
            {
                timerr |= timer_16_bit_set_ocrb_register_value(timer_config->timer_index, &ocr_value);
            }

            // Actual output frequency is affected by this configuration, because of timer's construction
            // As per datasheet, Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1)),
            // whereas Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
            if (TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE == waveform)
            {
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * COUNTER_MAX_VALUE_8_BIT);
            }
            else
            {
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * (COUNTER_MAX_VALUE_8_BIT + 1U));
            }
            break;

        // TOP value is set to 511
        case TIMER16BIT_WG_PWM_FAST_9_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE:
            // OCR value represents duty_cycle
            ocr_value = ((uint32_t) properties->duty_cycle * COUNTER_MAX_VALUE_9_BIT) / 100U;
            if( PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr |= timer_16_bit_set_ocra_register_value(timer_config->timer_index, &ocr_value);
            }
            else
            {
                timerr |= timer_16_bit_set_ocrb_register_value(timer_config->timer_index, &ocr_value);
            }

            // Actual output frequency is affected by this configuration, because of timer's construction
            // As per datasheet, Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1)),
            // whereas Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
            if (TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE == waveform)
            {
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * COUNTER_MAX_VALUE_9_BIT);
            }
            else
            {
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * (COUNTER_MAX_VALUE_9_BIT + 1U));
            }

            break;

        // Top value is set to 1023
        case TIMER16BIT_WG_PWM_FAST_10_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE:
            // OCR value represents duty_cycle
            ocr_value = ((uint32_t) properties->duty_cycle * COUNTER_MAX_VALUE_10_BIT) / 100U;
            if( PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr |= timer_16_bit_set_ocra_register_value(timer_config->timer_index, &ocr_value);
            }
            else
            {
                timerr |= timer_16_bit_set_ocrb_register_value(timer_config->timer_index, &ocr_value);
            }

            // Actual output frequency is affected by this configuration, because of timer's construction
            // As per datasheet, Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1)),
            // whereas Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
            if (TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE == waveform)
            {
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * COUNTER_MAX_VALUE_10_BIT);
            }
            else
            {
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * (COUNTER_MAX_VALUE_10_BIT + 1U));
            }
            break;

        // TOP value is governed by ICR register
        case TIMER16BIT_WG_PWM_FAST_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX:
            // ICR value governs frequency, wheras OCRA/B govern duty cycle
            {
                uint32_t computed_icr = 0U;
                const bool fast_mode = (TIMER16BIT_WG_PWM_FAST_ICR_MAX == waveform);
                ret = compute_16_bit_pwm_value(timer_config, clock_freq, properties->frequency,
                                               fast_mode ? 1U : 2U, 1U, fast_mode, false,
                                               &prescaler, &prescaler_value, &computed_icr);
                if (PWM_ERROR_OK != ret)
                {
                    return ret;
                }
                uint16_t icr_value = (uint16_t) computed_icr;
                ocr_value = ((uint32_t) properties->duty_cycle * icr_value) / 100U;
                timerr = timer_16_bit_set_icr_register_value(timer_config->timer_index, icr_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                if( PWM_HARD_TIMER_UNIT_A == timer_config->unit)
                {
                    timerr |= timer_16_bit_set_ocra_register_value(timer_config->timer_index, &ocr_value);
                }
                else
                {
                    timerr |= timer_16_bit_set_ocrb_register_value(timer_config->timer_index, &ocr_value);
                }
                if (TIMER_ERROR_OK == timerr)
                {
                    if (TIMER16BIT_WG_PWM_FAST_ICR_MAX == waveform)
                    {
                        properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) icr_value + 1U));
                    }
                    else
                    {
                        properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * icr_value);
                    }
                }
                // Output frequency characteristics should match the input requested properties at this point
            }
            break;

        // TOP value is governed by OCRA value
        case TIMER16BIT_WG_PWM_FAST_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX:
            if ( PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                if ((TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform) || (TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX == waveform))
                {
                    // In Phase correct PWM modes, the counter reaches the OCRA register (acting as the TOP value) once per period,
                    // so the toggling output pin needs two full periods to complete a single cycle : f_OCnA = f_clk_I/O / (2 * 2 * N * TOP)
                    uint32_t computed_ocra = 0U;
                    // As per datasheet, the minimum resolution allowed is 2-bit, achieved when OCRnA is set to 0x0003
                    ret = compute_16_bit_pwm_value(timer_config, clock_freq, properties->frequency,
                                                   4U, 3U, false, false,
                                                   &prescaler, &prescaler_value, &computed_ocra);
                    if (PWM_ERROR_OK != ret)
                    {
                        return ret;
                    }
                    ocr_value = (uint16_t) computed_ocra;
                }
                else
                {
                    // Fast PWM mode : f_OCnA = f_clk_I/O / (2 * N * (1 + TOP))
                    uint32_t computed_ocra = 0U;
                    ret = compute_16_bit_pwm_value(timer_config, clock_freq, properties->frequency,
                                                   1U, 4U, true, true,
                                                   &prescaler, &prescaler_value, &computed_ocra);
                    if (PWM_ERROR_OK != ret)
                    {
                        return ret;
                    }
                    ocr_value = (uint16_t) computed_ocra;
                }
                timerr = timer_16_bit_set_ocra_register_value(timer_config->timer_index, &ocr_value);

                // Frequency is governed by OCRA, duty cycle is 50% and frequency is halved because output pin is toggled
                // So divide OCRA by 2 (multiplying resulting frequency) in order to still get a 50% duty cycle PWM with the right frequency
                timerr |= timer_16_bit_set_compare_match_A(timer_config->timer_index, TIMER16BIT_CMOD_TOGGLE_OCnX);
                if ((TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform) || (TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX == waveform))
                {
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 4U * ocr_value);
                }
                else
                {
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocr_value + 1U) * 2U);
                }
                properties->duty_cycle = 50U;   // output duty cycle is fixed
            }
            else
            {
                // OCRA is used to control output frequency,
                // OCRB fine tunes the duty_cycle

                // Ocr value will become the OCRB value, using OCRA as the limit counter value (TOP)
                const bool phase_mode = (TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX == waveform) ||
                                        (TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX == waveform);
                uint32_t computed_ocra = 0U;
                ret = compute_16_bit_pwm_value(timer_config, clock_freq, properties->frequency,
                                               phase_mode ? 2U : 1U, 1U, !phase_mode, false,
                                               &prescaler, &prescaler_value, &computed_ocra);
                if (PWM_ERROR_OK != ret)
                {
                    return ret;
                }
                ocr_value = (uint16_t) computed_ocra;
                const uint16_t top_value = ocr_value;
                timerr = timer_16_bit_set_ocra_register_value(timer_config->timer_index, &ocr_value);

                ocr_value = ((uint32_t) properties->duty_cycle * ocr_value) / 100U;
                timerr |= timer_16_bit_set_ocrb_register_value(timer_config->timer_index, &ocr_value);
                if (TIMER_ERROR_OK == timerr)
                {
                    if (true == phase_mode)
                    {
                        properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * top_value);
                    }
                    else
                    {
                        properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) top_value + 1U));
                    }
                }

                // In that case, both frequency and duty cycle are achieved through the use of this configuration.
                // So output frequency characteristics should match the requested input pwm properties parameters
            }
            break;

        // Misconfigured Timer, could not proceed further
        // The following modes are generally used to trigger interrupts and are not used as PWM modes
        case TIMER16BIT_WG_NORMAL:
        case TIMER16BIT_WG_CTC_ICR_MAX:
        case TIMER16BIT_WG_CTC_OCRA_MAX:
        default:
            return PWM_ERROR_CONFIG;
    }

    if(TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }


    return ret;
}

/**
 * @brief Probes the actual configuration of a single timer 8 bit instance, without writing into its registers
 * @param index         : pwm instance index
 * @param properties    : probed pwm properties, given back to the caller
 * @param clock_freq    : current CPU frequency
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : PWM configuration error, underlying timer is not configured as a valid PWM
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when reading underlying timer's registers
 */
static pwm_error_t probe_timer_8_bit_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq);

/**
 * @brief Probes the actual configuration of a single timer 8 bit asynchronous instance, without writing into its registers
 * @param index         : pwm instance index
 * @param properties    : probed pwm properties, given back to the caller
 * @param clock_freq    : current CPU frequency
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : PWM configuration error, underlying timer is not configured as a valid PWM
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when reading underlying timer's registers
 */
static pwm_error_t probe_timer_8_bit_async_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq);

/**
 * @brief Probes the actual configuration of a single timer 16 bit instance, without writing into its registers
 * @param index         : pwm instance index
 * @param properties    : probed pwm properties, given back to the caller
 * @param clock_freq    : current CPU frequency
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : PWM configuration error, underlying timer is not configured as a valid PWM
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when reading underlying timer's registers
 */
static pwm_error_t probe_timer_16_bit_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq);

pwm_error_t pwm_probe_config(const uint8_t index, const pwm_type_t type, pwm_props_t * const properties, const uint32_t * clock_freq)
{
    pwm_error_t ret = PWM_ERROR_OK;
    if (false == type_valid(type))
    {
        return PWM_ERROR_CONFIG;
    }
    if (!index_valid(index, type))
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    if ((NULL == properties) || (NULL == clock_freq))
    {
        return PWM_ERROR_NULL_POINTER;
    }

    if (PWM_TYPE_HARDWARE == type)
    {
        pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];
        switch(timer_config->arch)
        {
            case TIMER_ARCH_8_BIT:
                ret = probe_timer_8_bit_single(index, properties, clock_freq);
                break;

            case TIMER_ARCH_8_BIT_ASYNC:
                ret = probe_timer_8_bit_async_single(index, properties, clock_freq);
                break;

            case TIMER_ARCH_16_BIT:
                ret = probe_timer_16_bit_single(index, properties, clock_freq);
                break;

            default:
                ret = PWM_ERROR_CONFIG;
                break;
        }
    }
    // Software based PWM
    else
    {
        // A null period means the software PWM has not been configured yet
        if (0 == soft_config[index].period)
        {
            return PWM_ERROR_CONFIG;
        }

        pwm_soft_static_config_t * config = &pwm_config.soft[index];
        uint32_t frequency = 0;
        timebase_error_t timberr = timebase_compute_frequency_from_period(config->timebase_index,
                                                                          &soft_config[index].period,
                                                                          TIMEBASE_FREQUENCY_HZ,
                                                                          &frequency);
        if (TIMEBASE_ERROR_OK != timberr)
        {
            return PWM_ERROR_TIMEBASE_ISSUE;
        }

        properties->frequency = frequency;
        // Duty cycle gives the amount of time the output pin spends at its starting state, which is the safe state
        properties->duty_cycle = (uint8_t) (((uint32_t) soft_config[index].switch_tick * 100U) / soft_config[index].period);
        // The period always starts at the safe state of the pin, which encodes the output polarity
        properties->pol = (IO_STATE_HIGH == config->safe_state) ? PWM_POLARITY_NORMAL : PWM_POLARITY_INVERTED;
    }

    return ret;
}


/**
 * @brief Configures a single timer 8 bit instance to output complementary PWM signals, based on common parameters
 * @param config       : complementary pwm configuration (holds pwm properties and dead time)
 * @param clock_freq   : current CPU frequency
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : PWM configuration error, driver or dependencies were not configured correctly
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when configuring underlying timer, probably a global configuration error
 */
static pwm_error_t configure_timer_8_bit_complementary(pwm_hard_compl_config_t const * const config, const uint32_t * clock_freq);

/**
 * @brief Configures a single timer 8 bit asynchronous instance to output complementary PWM signals, based on common parameters
 * @param config       : complementary pwm configuration (holds pwm properties and dead time)
 * @param clock_freq   : current CPU frequency
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : PWM configuration error, driver or dependencies were not configured correctly
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when configuring underlying timer, probably a global configuration error
 */
static pwm_error_t configure_timer_8_bit_async_complementary(pwm_hard_compl_config_t const * const config, const uint32_t * clock_freq);

/**
 * @brief Configures a single timer 16 bit instance to output complementary PWM signals, based on common parameters
 * @param config       : complementary pwm configuration (holds pwm properties and dead time)
 * @param clock_freq   : current CPU frequency
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : PWM configuration error, driver or dependencies were not configured correctly
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when configuring underlying timer, probably a global configuration error
 */
static pwm_error_t configure_timer_16_bit_complementary(pwm_hard_compl_config_t const * const config, const uint32_t * clock_freq);

pwm_error_t pwm_hard_config_complementary(pwm_hard_compl_config_t const * const config, const uint32_t * clock_freq )
{
    pwm_error_t ret = PWM_ERROR_OK;

    if ((NULL == config) || (NULL == clock_freq))
    {
        return PWM_ERROR_CONFIG;
    }

    if (config->timer_index >= PWM_MAX_HARD_INSTANCES)
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    if ((0U == config->properties.frequency) || (0U == *clock_freq) || (config->properties.duty_cycle > 100U))
    {
        return PWM_ERROR_CONFIG;
    }

    pwm_hard_static_config_t * timer_config = &pwm_config.hard[config->timer_index];
    switch(timer_config->arch)
    {
        case TIMER_ARCH_8_BIT:
            ret = configure_timer_8_bit_complementary(config, clock_freq);
            break;

        case TIMER_ARCH_8_BIT_ASYNC:
            ret = configure_timer_8_bit_async_complementary(config, clock_freq);
            break;

        case TIMER_ARCH_16_BIT:
            ret = configure_timer_16_bit_complementary(config, clock_freq);
            break;

        default:
            ret = PWM_ERROR_CONFIG;
            break;
    }

    return ret;
}

static pwm_error_t configure_timer_8_bit_complementary(pwm_hard_compl_config_t const * const config, const uint32_t * clock_freq)
{
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_error_t ret = PWM_ERROR_OK;

    uint8_t ocra_value = 0;
    uint8_t ocrb_value = 0;

    timer_8_bit_prescaler_selection_t prescaler = TIMER8BIT_CLK_NO_CLOCK;
    timer_8_bit_waveform_generation_t waveform = TIMER8BIT_WG_NORMAL;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[config->timer_index];

    // We need to probe the waveform generation mode from Timer driver because complementary PWM
    // can only be achieved with double slope configurations, where OCRnA and OCRnB both control
    // the duty cycles of their own hardware units
    timerr = timer_8_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Only phase correct mode with a fixed TOP value can be used to generate complementary patterns,
    // because OCRA register is needed to drive the duty cycle of the A hardware unit
    if (TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE != waveform)
    {
        return PWM_ERROR_CONFIG;
    }

    // Compute closest prescaler first
    timerr = timer_8_bit_compute_closest_prescaler(clock_freq, &config->properties.frequency, &prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_CONFIG;
    }
    timerr = timer_8_bit_set_prescaler(timer_config->timer_index, prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Unit A is driven using the requested polarity, whereas unit B outputs the opposite pattern,
    // so that both signals are alternating around the BOTTOM and TOP values of the counter
    if(PWM_POLARITY_NORMAL == config->properties.pol)
    {
        timerr = timer_8_bit_set_compare_match_A(timer_config->timer_index, TIMER8BIT_CMOD_CLEAR_OCnX);
        timerr |= timer_8_bit_set_compare_match_B(timer_config->timer_index, TIMER8BIT_CMOD_SET_OCnX);
    }
    else
    {
        timerr = timer_8_bit_set_compare_match_A(timer_config->timer_index, TIMER8BIT_CMOD_SET_OCnX);
        timerr |= timer_8_bit_set_compare_match_B(timer_config->timer_index, TIMER8BIT_CMOD_CLEAR_OCnX);
    }
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Dead time is expressed in percent of the PWM period and shifts the OCRnB register value,
    // a positive dead time generates a time slot where both signals are low,
    // whereas a negative one makes both signals overlap
    const int16_t ocrb_percent = (int16_t) config->properties.duty_cycle + (int16_t) config->dead_time;
    if ((ocrb_percent > 100) || (ocrb_percent < 0))
    {
        return PWM_ERROR_CONFIG;
    }

    // OCRA value represents the duty cycle of the A hardware unit
    ocra_value = (uint8_t) (((uint16_t) config->properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
    // OCRB value represents the duty cycle of the B hardware unit, shifted by the dead time
    ocrb_value = (uint8_t) (((uint16_t) ocrb_percent * COUNTER_MAX_VALUE_8_BIT) / 100U);

    timerr = timer_8_bit_set_ocra_register_value(timer_config->timer_index, ocra_value);
    timerr |= timer_8_bit_set_ocrb_register_value(timer_config->timer_index, ocrb_value);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    return ret;
}

static pwm_error_t configure_timer_8_bit_async_complementary(pwm_hard_compl_config_t const * const config, const uint32_t * clock_freq)
{
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_error_t ret = PWM_ERROR_OK;

    uint8_t ocra_value = 0;
    uint8_t ocrb_value = 0;

    timer_8_bit_async_prescaler_selection_t prescaler = TIMER8BIT_ASYNC_CLK_NO_CLOCK;
    timer_8_bit_async_waveform_generation_t waveform = TIMER8BIT_ASYNC_WG_NORMAL;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[config->timer_index];

    // We need to probe the waveform generation mode from Timer driver because complementary PWM
    // can only be achieved with double slope configurations, where OCRnA and OCRnB both control
    // the duty cycles of their own hardware units
    timerr = timer_8_bit_async_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Only phase correct mode with a fixed TOP value can be used to generate complementary patterns,
    // because OCRA register is needed to drive the duty cycle of the A hardware unit
    if (TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE != waveform)
    {
        return PWM_ERROR_CONFIG;
    }

    // Compute closest prescaler first
    timerr = timer_8_bit_async_compute_closest_prescaler(clock_freq, &config->properties.frequency, &prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_CONFIG;
    }
    timerr = timer_8_bit_async_set_prescaler(timer_config->timer_index, prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Unit A is driven using the requested polarity, whereas unit B outputs the opposite pattern,
    // so that both signals are alternating around the BOTTOM and TOP values of the counter
    if(PWM_POLARITY_NORMAL == config->properties.pol)
    {
        timerr = timer_8_bit_async_set_compare_match_A(timer_config->timer_index, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX);
        timerr |= timer_8_bit_async_set_compare_match_B(timer_config->timer_index, TIMER8BIT_ASYNC_CMOD_SET_OCnX);
    }
    else
    {
        timerr = timer_8_bit_async_set_compare_match_A(timer_config->timer_index, TIMER8BIT_ASYNC_CMOD_SET_OCnX);
        timerr |= timer_8_bit_async_set_compare_match_B(timer_config->timer_index, TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX);
    }
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Dead time is expressed in percent of the PWM period and shifts the OCRnB register value,
    // a positive dead time generates a time slot where both signals are low,
    // whereas a negative one makes both signals overlap
    const int16_t ocrb_percent = (int16_t) config->properties.duty_cycle + (int16_t) config->dead_time;
    if ((ocrb_percent > 100) || (ocrb_percent < 0))
    {
        return PWM_ERROR_CONFIG;
    }

    // OCRA value represents the duty cycle of the A hardware unit
    ocra_value = (uint8_t) (((uint16_t) config->properties.duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
    // OCRB value represents the duty cycle of the B hardware unit, shifted by the dead time
    ocrb_value = (uint8_t) (((uint16_t) ocrb_percent * COUNTER_MAX_VALUE_8_BIT) / 100U);

    timerr = timer_8_bit_async_set_ocra_register_value(timer_config->timer_index, ocra_value);
    timerr |= timer_8_bit_async_set_ocrb_register_value(timer_config->timer_index, ocrb_value);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    return ret;
}

static pwm_error_t configure_timer_16_bit_complementary(pwm_hard_compl_config_t const * const config, const uint32_t * clock_freq)
{
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_error_t ret = PWM_ERROR_OK;

    uint16_t ocra_value = 0;
    uint16_t ocrb_value = 0;
    uint16_t top_value = 0;
    uint16_t prescaler_value = 1U;

    timer_16_bit_prescaler_selection_t prescaler = TIMER16BIT_CLK_NO_CLOCK;
    timer_16_bit_waveform_generation_t waveform = TIMER16BIT_WG_NORMAL;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[config->timer_index];

    // We need to probe the waveform generation mode from Timer driver because complementary PWM
    // can only be achieved with double slope configurations, where OCRnA and OCRnB both control
    // the duty cycles of their own hardware units
    timerr = timer_16_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Retrieve actual current timer resolution based on current waveform generation mode as per set in timer 16 bit registers
    timer_generic_resolution_t resolution = derive_16_bit_timer_resolution_from_waveform_selection(waveform);

    // Compute closest prescaler first
    timerr = timer_16_bit_compute_closest_prescaler(clock_freq, &config->properties.frequency, resolution, &prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_CONFIG;
    }
    timerr = timer_16_bit_set_prescaler(timer_config->timer_index, prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }
    prescaler_value = timer_16_bit_prescaler_to_value(prescaler);
    if (0U == prescaler_value)
    {
        return PWM_ERROR_CONFIG;
    }

    // Unit A is driven using the requested polarity, whereas unit B outputs the opposite pattern,
    // so that both signals are alternating around the BOTTOM and TOP values of the counter
    if(PWM_POLARITY_NORMAL == config->properties.pol)
    {
        timerr = timer_16_bit_set_compare_match_A(timer_config->timer_index, TIMER16BIT_CMOD_CLEAR_OCnX);
        timerr |= timer_16_bit_set_compare_match_B(timer_config->timer_index, TIMER16BIT_CMOD_SET_OCnX);
    }
    else
    {
        timerr = timer_16_bit_set_compare_match_A(timer_config->timer_index, TIMER16BIT_CMOD_SET_OCnX);
        timerr |= timer_16_bit_set_compare_match_B(timer_config->timer_index, TIMER16BIT_CMOD_CLEAR_OCnX);
    }
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // Extract the TOP value of the counter, based on the waveform generation mode
    switch(waveform)
    {
        // TOP value is set to 255
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE:
            top_value = COUNTER_MAX_VALUE_8_BIT;
            break;

        // TOP value is set to 511
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE:
            top_value = COUNTER_MAX_VALUE_9_BIT;
            break;

        // Top value is set to 1023
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE:
            top_value = COUNTER_MAX_VALUE_10_BIT;
            break;

        // TOP value is governed by ICR register, so output frequency can be tuned to match user's expectations
        // Phase correct and phase and frequency correct PWM modes are based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX:
        {
            uint32_t computed_top = 0U;
            // As per datasheet, the minimum resolution allowed is 2-bit, achieved when ICRn is set to 0x0003
            ret = compute_16_bit_pwm_value(timer_config, clock_freq, config->properties.frequency,
                                           2U, 3U, false, false,
                                           &prescaler, &prescaler_value, &computed_top);
            if (PWM_ERROR_OK != ret)
            {
                return ret;
            }
            top_value = (uint16_t) computed_top;
            timerr = timer_16_bit_set_icr_register_value(timer_config->timer_index, top_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        // Complementary PWM requires a double slope configuration and cannot sacrifice the
        // OCRA register to drive the counter's TOP value, so the remaining modes are not valid
        case TIMER16BIT_WG_NORMAL:
        case TIMER16BIT_WG_CTC_ICR_MAX:
        case TIMER16BIT_WG_CTC_OCRA_MAX:
        case TIMER16BIT_WG_PWM_FAST_ICR_MAX:
        case TIMER16BIT_WG_PWM_FAST_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX:
        default:
            return PWM_ERROR_CONFIG;
    }

    // Dead time is expressed in percent of the PWM period and shifts the OCRnB register value,
    // a positive dead time generates a time slot where both signals are low,
    // whereas a negative one makes both signals overlap
    const int16_t ocrb_percent = (int16_t) config->properties.duty_cycle + (int16_t) config->dead_time;
    if ((ocrb_percent > 100) || (ocrb_percent < 0))
    {
        return PWM_ERROR_CONFIG;
    }

    // OCRA value represents the duty cycle of the A hardware unit
    ocra_value = (uint16_t) (((uint32_t) config->properties.duty_cycle * top_value) / 100U);
    // OCRB value represents the duty cycle of the B hardware unit, shifted by the dead time
    ocrb_value = (uint16_t) (((uint32_t) ocrb_percent * top_value) / 100U);

    timerr = timer_16_bit_set_ocra_register_value(timer_config->timer_index, &ocra_value);
    timerr |= timer_16_bit_set_ocrb_register_value(timer_config->timer_index, &ocrb_value);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    return ret;
}


static pwm_error_t probe_timer_8_bit_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    timer_8_bit_prescaler_selection_t prescaler = TIMER8BIT_CLK_NO_CLOCK;
    timer_8_bit_waveform_generation_t waveform = TIMER8BIT_WG_NORMAL;
    timer_8_bit_compare_output_mode_t comp_mode = TIMER8BIT_CMOD_NORMAL;
    uint8_t ocra_value = 0;
    uint8_t ocrb_value = 0;

    timerr = timer_8_bit_get_prescaler(timer_config->timer_index, &prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // A stopped timer cannot output any PWM, so probing it makes no sense
    if (TIMER8BIT_CLK_NO_CLOCK == prescaler)
    {
        return PWM_ERROR_CONFIG;
    }
    const uint16_t prescaler_value = timer_8_bit_prescaler_to_value(prescaler);
    if (0U == prescaler_value)
    {
        return PWM_ERROR_CONFIG;
    }

    timerr = timer_8_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    switch(waveform)
    {
        // TOP value is set to 255
        case TIMER8BIT_WG_PWM_FAST_FULL_RANGE:
        case TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE:
        {
            // Probe the compare output mode and the OCR value of the targeted hardware unit
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr = timer_8_bit_get_compare_match_A(timer_config->timer_index, &comp_mode);
                timerr |= timer_8_bit_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            }
            else
            {
                timerr = timer_8_bit_get_compare_match_B(timer_config->timer_index, &comp_mode);
                timerr |= timer_8_bit_get_ocrb_register_value(timer_config->timer_index, &ocrb_value);
            }
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }

            // The compare output mode encodes the polarity of the generated PWM signal
            switch(comp_mode)
            {
                case TIMER8BIT_CMOD_CLEAR_OCnX:
                    properties->pol = PWM_POLARITY_NORMAL;
                    break;

                case TIMER8BIT_CMOD_SET_OCnX:
                    properties->pol = PWM_POLARITY_INVERTED;
                    break;

                default:
                    // Output pin is either toggled or disconnected : this is not a valid single PWM configuration
                    return PWM_ERROR_CONFIG;
            }

            const uint8_t ocr_value = (PWM_HARD_TIMER_UNIT_A == timer_config->unit) ? ocra_value : ocrb_value;
            if (TIMER8BIT_WG_PWM_FAST_FULL_RANGE == waveform)
            {
                // Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1))
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * (COUNTER_MAX_VALUE_8_BIT + 1U));
                // Pin is set when the counter reaches BOTTOM and cleared on compare match, so it stays high for OCR + 1 ticks
                properties->duty_cycle = (uint8_t) ((((uint32_t) ocr_value + 1U) * 100U) / (COUNTER_MAX_VALUE_8_BIT + 1U));
            }
            else
            {
                // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * COUNTER_MAX_VALUE_8_BIT);
                properties->duty_cycle = (uint8_t) (((uint16_t) ocr_value * 100U) / COUNTER_MAX_VALUE_8_BIT);
            }
            break;
        }

        // TOP value is controlled by the OCRA register
        case TIMER8BIT_WG_PWM_FAST_OCRA_MAX:
        case TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        {
            timerr = timer_8_bit_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }

            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                // The only glitch free configuration sets the A hardware unit as a toggle output pin
                timerr = timer_8_bit_get_compare_match_A(timer_config->timer_index, &comp_mode);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                if (TIMER8BIT_CMOD_TOGGLE_OCnX != comp_mode)
                {
                    return PWM_ERROR_CONFIG;
                }

                if (TIMER8BIT_WG_PWM_FAST_OCRA_MAX == waveform)
                {
                    // Output pin toggles on every compare match, which halves the output frequency : f_OCnx = f_clk_I/O / (2 * N * (1 + TOP))
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocra_value + 1U) * 2U);
                }
                else
                {
                    // In Phase correct PWM mode, the toggling output pin needs two full periods to complete a single cycle
                    // f_OCnx = f_clk_I/O / (2 * 2 * N * TOP)
                    if (0U == ocra_value)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 4U * ocra_value);
                }
                // Toggling output pin is always generating a 50% duty cycle PWM, and polarity does not make sense here
                properties->duty_cycle = 50U;
                properties->pol = PWM_POLARITY_NORMAL;
            }
            else
            {
                timerr = timer_8_bit_get_compare_match_B(timer_config->timer_index, &comp_mode);
                timerr |= timer_8_bit_get_ocrb_register_value(timer_config->timer_index, &ocrb_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                // The compare output mode encodes the polarity of the generated PWM signal
                switch(comp_mode)
                {
                    case TIMER8BIT_CMOD_CLEAR_OCnX:
                        properties->pol = PWM_POLARITY_NORMAL;
                        break;

                    case TIMER8BIT_CMOD_SET_OCnX:
                        properties->pol = PWM_POLARITY_INVERTED;
                        break;

                    default:
                        // Output pin is either toggled or disconnected : this is not a valid single PWM configuration
                        return PWM_ERROR_CONFIG;
                }

                if (TIMER8BIT_WG_PWM_FAST_OCRA_MAX == waveform)
                {
                    // OCRA value drives the output frequency : f_OCnx = f_clk_I/O / (N * (1 + TOP))
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocra_value + 1U));
                    properties->duty_cycle = (uint8_t) ((((uint32_t) ocrb_value + 1U) * 100U) / ((uint32_t) ocra_value + 1U));
                }
                else
                {
                    if (0U == ocra_value)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * ocra_value);
                    properties->duty_cycle = (uint8_t) (((uint16_t) ocrb_value * 100U) / ocra_value);
                }
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        case TIMER8BIT_WG_CTC:
        case TIMER8BIT_WG_NORMAL:
        default:
            return PWM_ERROR_CONFIG;
    }

    return ret;
}

static pwm_error_t probe_timer_8_bit_async_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    timer_8_bit_async_prescaler_selection_t prescaler = TIMER8BIT_ASYNC_CLK_NO_CLOCK;
    timer_8_bit_async_waveform_generation_t waveform = TIMER8BIT_ASYNC_WG_NORMAL;
    timer_8_bit_async_compare_output_mode_t comp_mode = TIMER8BIT_ASYNC_CMOD_NORMAL;
    uint8_t ocra_value = 0;
    uint8_t ocrb_value = 0;

    timerr = timer_8_bit_async_get_prescaler(timer_config->timer_index, &prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // A stopped timer cannot output any PWM, so probing it makes no sense
    if (TIMER8BIT_ASYNC_CLK_NO_CLOCK == prescaler)
    {
        return PWM_ERROR_CONFIG;
    }
    const uint16_t prescaler_value = timer_8_bit_async_prescaler_to_value(prescaler);
    if (0U == prescaler_value)
    {
        return PWM_ERROR_CONFIG;
    }

    timerr = timer_8_bit_async_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    switch(waveform)
    {
        // TOP value is set to 255
        case TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE:
        case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE:
        {
            // Probe the compare output mode and the OCR value of the targeted hardware unit
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr = timer_8_bit_async_get_compare_match_A(timer_config->timer_index, &comp_mode);
                timerr |= timer_8_bit_async_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            }
            else
            {
                timerr = timer_8_bit_async_get_compare_match_B(timer_config->timer_index, &comp_mode);
                timerr |= timer_8_bit_async_get_ocrb_register_value(timer_config->timer_index, &ocrb_value);
            }
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }

            // The compare output mode encodes the polarity of the generated PWM signal
            switch(comp_mode)
            {
                case TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX:
                    properties->pol = PWM_POLARITY_NORMAL;
                    break;

                case TIMER8BIT_ASYNC_CMOD_SET_OCnX:
                    properties->pol = PWM_POLARITY_INVERTED;
                    break;

                default:
                    // Output pin is either toggled or disconnected : this is not a valid single PWM configuration
                    return PWM_ERROR_CONFIG;
            }

            const uint8_t ocr_value = (PWM_HARD_TIMER_UNIT_A == timer_config->unit) ? ocra_value : ocrb_value;
            if (TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE == waveform)
            {
                // Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1))
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * (COUNTER_MAX_VALUE_8_BIT + 1U));
                // Pin is set when the counter reaches BOTTOM and cleared on compare match, so it stays high for OCR + 1 ticks
                properties->duty_cycle = (uint8_t) ((((uint32_t) ocr_value + 1U) * 100U) / (COUNTER_MAX_VALUE_8_BIT + 1U));
            }
            else
            {
                // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * COUNTER_MAX_VALUE_8_BIT);
                properties->duty_cycle = (uint8_t) (((uint16_t) ocr_value * 100U) / COUNTER_MAX_VALUE_8_BIT);
            }
            break;
        }

        // TOP value is controlled by the OCRA register
        case TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX:
        case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        {
            timerr = timer_8_bit_async_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }

            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                // The only glitch free configuration sets the A hardware unit as a toggle output pin
                timerr = timer_8_bit_async_get_compare_match_A(timer_config->timer_index, &comp_mode);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                if (TIMER8BIT_ASYNC_CMOD_TOGGLE_OCnX != comp_mode)
                {
                    return PWM_ERROR_CONFIG;
                }

                if (TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX == waveform)
                {
                    // Output pin toggles on every compare match, which halves the output frequency : f_OCnx = f_clk_I/O / (2 * N * (1 + TOP))
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocra_value + 1U) * 2U);
                }
                else
                {
                    // In Phase correct PWM mode, the toggling output pin needs two full periods to complete a single cycle
                    // f_OCnx = f_clk_I/O / (2 * 2 * N * TOP)
                    if (0U == ocra_value)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 4U * ocra_value);
                }
                // Toggling output pin is always generating a 50% duty cycle PWM, and polarity does not make sense here
                properties->duty_cycle = 50U;
                properties->pol = PWM_POLARITY_NORMAL;
            }
            else
            {
                timerr = timer_8_bit_async_get_compare_match_B(timer_config->timer_index, &comp_mode);
                timerr |= timer_8_bit_async_get_ocrb_register_value(timer_config->timer_index, &ocrb_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                // The compare output mode encodes the polarity of the generated PWM signal
                switch(comp_mode)
                {
                    case TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX:
                        properties->pol = PWM_POLARITY_NORMAL;
                        break;

                    case TIMER8BIT_ASYNC_CMOD_SET_OCnX:
                        properties->pol = PWM_POLARITY_INVERTED;
                        break;

                    default:
                        // Output pin is either toggled or disconnected : this is not a valid single PWM configuration
                        return PWM_ERROR_CONFIG;
                }

                if (TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX == waveform)
                {
                    // OCRA value drives the output frequency : f_OCnx = f_clk_I/O / (N * (1 + TOP))
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocra_value + 1U));
                    properties->duty_cycle = (uint8_t) ((((uint32_t) ocrb_value + 1U) * 100U) / ((uint32_t) ocra_value + 1U));
                }
                else
                {
                    if (0U == ocra_value)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * ocra_value);
                    properties->duty_cycle = (uint8_t) (((uint16_t) ocrb_value * 100U) / ocra_value);
                }
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        case TIMER8BIT_ASYNC_WG_CTC:
        case TIMER8BIT_ASYNC_WG_NORMAL:
        default:
            return PWM_ERROR_CONFIG;
    }

    return ret;
}

static pwm_error_t probe_timer_16_bit_single(const uint8_t index, pwm_props_t * const properties, const uint32_t * clock_freq)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    timer_16_bit_prescaler_selection_t prescaler = TIMER16BIT_CLK_NO_CLOCK;
    timer_16_bit_waveform_generation_t waveform = TIMER16BIT_WG_NORMAL;
    timer_16_bit_compare_output_mode_t comp_mode = TIMER16BIT_CMOD_NORMAL;
    uint16_t ocra_value = 0;
    uint16_t ocrb_value = 0;

    timerr = timer_16_bit_get_prescaler(timer_config->timer_index, &prescaler);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    // A stopped timer cannot output any PWM, so probing it makes no sense
    if (TIMER16BIT_CLK_NO_CLOCK == prescaler)
    {
        return PWM_ERROR_CONFIG;
    }
    const uint16_t prescaler_value = timer_16_bit_prescaler_to_value(prescaler);
    if (0U == prescaler_value)
    {
        return PWM_ERROR_CONFIG;
    }

    timerr = timer_16_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    switch(waveform)
    {
        // TOP value is set by the timer resolution, either 255, 511 or 1023
        case TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_FAST_9_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_FAST_10_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE:
        {
            // Probe the compare output mode and the OCR value of the targeted hardware unit
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr = timer_16_bit_get_compare_match_A(timer_config->timer_index, &comp_mode);
                timerr |= timer_16_bit_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            }
            else
            {
                timerr = timer_16_bit_get_compare_match_B(timer_config->timer_index, &comp_mode);
                timerr |= timer_16_bit_get_ocrb_register_value(timer_config->timer_index, &ocrb_value);
            }
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }

            // The compare output mode encodes the polarity of the generated PWM signal
            switch(comp_mode)
            {
                case TIMER16BIT_CMOD_CLEAR_OCnX:
                    properties->pol = PWM_POLARITY_NORMAL;
                    break;

                case TIMER16BIT_CMOD_SET_OCnX:
                    properties->pol = PWM_POLARITY_INVERTED;
                    break;

                default:
                    // Output pin is either toggled or disconnected : this is not a valid single PWM configuration
                    return PWM_ERROR_CONFIG;
            }

            // The timer resolution gives the TOP value of the counter for the reduced span waveform generation modes
            const uint16_t top_value = timer_generic_resolution_to_top_value(derive_16_bit_timer_resolution_from_waveform_selection(waveform));
            const uint16_t ocr_value = (PWM_HARD_TIMER_UNIT_A == timer_config->unit) ? ocra_value : ocrb_value;
            const bool is_fast_mode = ((TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE == waveform) ||
                                       (TIMER16BIT_WG_PWM_FAST_9_bit_FULL_RANGE == waveform) ||
                                       (TIMER16BIT_WG_PWM_FAST_10_bit_FULL_RANGE == waveform));
            if (true == is_fast_mode)
            {
                // Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (TOP + 1))
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) top_value + 1U));
                // Pin is set when the counter reaches BOTTOM and cleared on compare match, so it stays high for OCR + 1 ticks
                properties->duty_cycle = (uint8_t) ((((uint32_t) ocr_value + 1U) * 100U) / ((uint32_t) top_value + 1U));
            }
            else
            {
                // Phase correct PWM mode is based on a dual slope operation : f_OCnx = f_clk_I/O / (2 * N * TOP)
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * top_value);
                properties->duty_cycle = (uint8_t) (((uint32_t) ocr_value * 100U) / top_value);
            }
            break;
        }

        // TOP value is governed by the ICR register
        case TIMER16BIT_WG_PWM_FAST_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX:
        {
            uint16_t top_value = 0;
            timerr = timer_16_bit_get_icr_register_value(timer_config->timer_index, &top_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            if ((TIMER16BIT_WG_PWM_FAST_ICR_MAX != waveform) && (0U == top_value))
            {
                return PWM_ERROR_CONFIG;
            }

            // Probe the compare output mode and the OCR value of the targeted hardware unit
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr = timer_16_bit_get_compare_match_A(timer_config->timer_index, &comp_mode);
                timerr |= timer_16_bit_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            }
            else
            {
                timerr = timer_16_bit_get_compare_match_B(timer_config->timer_index, &comp_mode);
                timerr |= timer_16_bit_get_ocrb_register_value(timer_config->timer_index, &ocrb_value);
            }
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }

            // The compare output mode encodes the polarity of the generated PWM signal
            switch(comp_mode)
            {
                case TIMER16BIT_CMOD_CLEAR_OCnX:
                    properties->pol = PWM_POLARITY_NORMAL;
                    break;

                case TIMER16BIT_CMOD_SET_OCnX:
                    properties->pol = PWM_POLARITY_INVERTED;
                    break;

                default:
                    // Output pin is either toggled or disconnected : this is not a valid single PWM configuration
                    return PWM_ERROR_CONFIG;
            }

            const uint16_t ocr_value = (PWM_HARD_TIMER_UNIT_A == timer_config->unit) ? ocra_value : ocrb_value;
            if (TIMER16BIT_WG_PWM_FAST_ICR_MAX == waveform)
            {
                // Fast PWM mode uses a single slope counter : f_OCnx = f_clk_I/O / (N * (1 + TOP))
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) top_value + 1U));
                properties->duty_cycle = (uint8_t) ((((uint32_t) ocr_value + 1U) * 100U) / ((uint32_t) top_value + 1U));
            }
            else
            {
                // Phase correct and phase and frequency correct PWM modes are based on a dual slope operation
                // f_OCnx = f_clk_I/O / (2 * N * TOP)
                properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * top_value);
                properties->duty_cycle = (uint8_t) (((uint32_t) ocr_value * 100U) / top_value);
            }
            break;
        }

        // TOP value is governed by the OCRA register
        case TIMER16BIT_WG_PWM_FAST_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX:
        {
            timerr = timer_16_bit_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }

            const bool is_fast_mode = (TIMER16BIT_WG_PWM_FAST_OCRA_MAX == waveform);

            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                // The only glitch free configuration sets the A hardware unit as a toggle output pin
                timerr = timer_16_bit_get_compare_match_A(timer_config->timer_index, &comp_mode);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }
                if (TIMER16BIT_CMOD_TOGGLE_OCnX != comp_mode)
                {
                    return PWM_ERROR_CONFIG;
                }

                if (true == is_fast_mode)
                {
                    // Output pin toggles on every compare match, which halves the output frequency : f_OCnA = f_clk_I/O / (2 * N * (1 + TOP))
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocra_value + 1U) * 2U);
                }
                else
                {
                    // In Phase correct PWM modes, the toggling output pin needs two full periods to complete a single cycle
                    // f_OCnA = f_clk_I/O / (2 * 2 * N * TOP)
                    if (0U == ocra_value)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 4U * ocra_value);
                }
                // Toggling output pin is always generating a 50% duty cycle PWM, and polarity does not make sense here
                properties->duty_cycle = 50U;
                properties->pol = PWM_POLARITY_NORMAL;
            }
            else
            {
                timerr = timer_16_bit_get_compare_match_B(timer_config->timer_index, &comp_mode);
                timerr |= timer_16_bit_get_ocrb_register_value(timer_config->timer_index, &ocrb_value);
                if (TIMER_ERROR_OK != timerr)
                {
                    return PWM_ERROR_TIMER_ISSUE;
                }

                // The compare output mode encodes the polarity of the generated PWM signal
                switch(comp_mode)
                {
                    case TIMER16BIT_CMOD_CLEAR_OCnX:
                        properties->pol = PWM_POLARITY_NORMAL;
                        break;

                    case TIMER16BIT_CMOD_SET_OCnX:
                        properties->pol = PWM_POLARITY_INVERTED;
                        break;

                    default:
                        // Output pin is either toggled or disconnected : this is not a valid single PWM configuration
                        return PWM_ERROR_CONFIG;
                }

                if (true == is_fast_mode)
                {
                    // OCRA value drives the output frequency : f_OCnB = f_clk_I/O / (N * (1 + TOP))
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * ((uint32_t) ocra_value + 1U));
                    properties->duty_cycle = (uint8_t) ((((uint32_t) ocrb_value + 1U) * 100U) / ((uint32_t) ocra_value + 1U));
                }
                else
                {
                    if (0U == ocra_value)
                    {
                        return PWM_ERROR_CONFIG;
                    }
                    // Phase correct PWM mode is based on a dual slope operation : f_OCnB = f_clk_I/O / (2 * N * TOP)
                    properties->frequency = *clock_freq / ((uint32_t) prescaler_value * 2U * ocra_value);
                    properties->duty_cycle = (uint8_t) (((uint32_t) ocrb_value * 100U) / ocra_value);
                }
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        // The following modes are generally used to trigger interrupts and are not used as PWM modes
        case TIMER16BIT_WG_NORMAL:
        case TIMER16BIT_WG_CTC_ICR_MAX:
        case TIMER16BIT_WG_CTC_OCRA_MAX:
        default:
            return PWM_ERROR_CONFIG;
    }

    return ret;
}


/**
 * @brief Updates the duty cycle of a single timer 8 bit instance, only rewriting the OCR register which drives the output pin
 * @param index         : pwm instance index
 * @param duty_cycle    : new duty cycle, ranging from 0 to 100
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : duty cycle is out of range, or underlying timer is not configured as a valid single PWM
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when reading or writing underlying timer's registers
 */
static pwm_error_t update_timer_8_bit_duty(const uint8_t index, const uint8_t duty_cycle)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    timer_8_bit_waveform_generation_t waveform = TIMER8BIT_WG_NORMAL;
    uint8_t ocra_value = 0;

    timerr = timer_8_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    switch(waveform)
    {
        // TOP value is set to 255, OCR register directly encodes the duty cycle
        case TIMER8BIT_WG_PWM_FAST_FULL_RANGE:
        case TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE:
        {
            const uint8_t ocr_value = (uint8_t) (((uint16_t) duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr = timer_8_bit_set_ocra_register_value(timer_config->timer_index, ocr_value);
            }
            else
            {
                timerr = timer_8_bit_set_ocrb_register_value(timer_config->timer_index, ocr_value);
            }
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // TOP value is controlled by the OCRA register, so only the B hardware unit duty cycle can be updated
        case TIMER8BIT_WG_PWM_FAST_OCRA_MAX:
        case TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        {
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                // Unit A is driven as a toggle output pin, so its duty cycle is fixed to 50% and cannot be updated
                return PWM_ERROR_CONFIG;
            }
            timerr = timer_8_bit_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            if (0U == ocra_value)
            {
                return PWM_ERROR_CONFIG;
            }
            const uint8_t ocrb_value = (uint8_t) (((uint16_t) duty_cycle * ocra_value) / 100U);
            timerr = timer_8_bit_set_ocrb_register_value(timer_config->timer_index, ocrb_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        case TIMER8BIT_WG_CTC:
        case TIMER8BIT_WG_NORMAL:
        default:
            return PWM_ERROR_CONFIG;
    }

    return ret;
}

/**
 * @brief Updates the duty cycle of a single timer 8 bit asynchronous instance, only rewriting the OCR register which drives the output pin
 * @param index         : pwm instance index
 * @param duty_cycle    : new duty cycle, ranging from 0 to 100
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : duty cycle is out of range, or underlying timer is not configured as a valid single PWM
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when reading or writing underlying timer's registers
 */
static pwm_error_t update_timer_8_bit_async_duty(const uint8_t index, const uint8_t duty_cycle)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    timer_8_bit_async_waveform_generation_t waveform = TIMER8BIT_ASYNC_WG_NORMAL;
    uint8_t ocra_value = 0;

    timerr = timer_8_bit_async_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    switch(waveform)
    {
        // TOP value is set to 255, OCR register directly encodes the duty cycle
        case TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE:
        case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE:
        {
            const uint8_t ocr_value = (uint8_t) (((uint16_t) duty_cycle * COUNTER_MAX_VALUE_8_BIT) / 100U);
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr = timer_8_bit_async_set_ocra_register_value(timer_config->timer_index, ocr_value);
            }
            else
            {
                timerr = timer_8_bit_async_set_ocrb_register_value(timer_config->timer_index, ocr_value);
            }
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // TOP value is controlled by the OCRA register, so only the B hardware unit duty cycle can be updated
        case TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX:
        case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        {
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                // Unit A is driven as a toggle output pin, so its duty cycle is fixed to 50% and cannot be updated
                return PWM_ERROR_CONFIG;
            }
            timerr = timer_8_bit_async_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            if (0U == ocra_value)
            {
                return PWM_ERROR_CONFIG;
            }
            const uint8_t ocrb_value = (uint8_t) (((uint16_t) duty_cycle * ocra_value) / 100U);
            timerr = timer_8_bit_async_set_ocrb_register_value(timer_config->timer_index, ocrb_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        case TIMER8BIT_ASYNC_WG_CTC:
        case TIMER8BIT_ASYNC_WG_NORMAL:
        default:
            return PWM_ERROR_CONFIG;
    }

    return ret;
}

/**
 * @brief Updates the duty cycle of a single timer 16 bit instance, only rewriting the OCR register which drives the output pin
 * @param index         : pwm instance index
 * @param duty_cycle    : new duty cycle, ranging from 0 to 100
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : duty cycle is out of range, or underlying timer is not configured as a valid single PWM
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when reading or writing underlying timer's registers
 */
static pwm_error_t update_timer_16_bit_duty(const uint8_t index, const uint8_t duty_cycle)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    timer_16_bit_waveform_generation_t waveform = TIMER16BIT_WG_NORMAL;
    uint16_t top_value = 0;

    timerr = timer_16_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    switch(waveform)
    {
        // TOP value is set by the timer resolution, either 255, 511 or 1023
        case TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_FAST_9_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_FAST_10_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE:
            top_value = timer_generic_resolution_to_top_value(derive_16_bit_timer_resolution_from_waveform_selection(waveform));
            break;

        // TOP value is governed by the ICR register
        case TIMER16BIT_WG_PWM_FAST_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX:
            timerr = timer_16_bit_get_icr_register_value(timer_config->timer_index, &top_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;

        // TOP value is governed by the OCRA register, so only the B hardware unit duty cycle can be updated
        case TIMER16BIT_WG_PWM_FAST_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX:
        {
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                // Unit A is driven as a toggle output pin, so its duty cycle is fixed to 50% and cannot be updated
                return PWM_ERROR_CONFIG;
            }
            timerr = timer_16_bit_get_ocra_register_value(timer_config->timer_index, &top_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        // The following modes are generally used to trigger interrupts and are not used as PWM modes
        case TIMER16BIT_WG_NORMAL:
        case TIMER16BIT_WG_CTC_ICR_MAX:
        case TIMER16BIT_WG_CTC_OCRA_MAX:
        default:
            return PWM_ERROR_CONFIG;
    }

    if (0U == top_value)
    {
        return PWM_ERROR_CONFIG;
    }

    // OCR register directly encodes the duty cycle, as a ratio of the counter's TOP value
    uint16_t ocr_value = (uint16_t) (((uint32_t) duty_cycle * top_value) / 100U);
    if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
    {
        timerr = timer_16_bit_set_ocra_register_value(timer_config->timer_index, &ocr_value);
    }
    else
    {
        timerr = timer_16_bit_set_ocrb_register_value(timer_config->timer_index, &ocr_value);
    }
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    return ret;
}

pwm_error_t pwm_hard_update_duty(const uint8_t index, const uint8_t duty_cycle)
{
    if (!index_valid(index, PWM_TYPE_HARDWARE))
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    if (duty_cycle > 100U)
    {
        return PWM_ERROR_CONFIG;
    }

    pwm_error_t ret = PWM_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];
    switch(timer_config->arch)
    {
        case TIMER_ARCH_8_BIT:
            ret = update_timer_8_bit_duty(index, duty_cycle);
            break;

        case TIMER_ARCH_8_BIT_ASYNC:
            ret = update_timer_8_bit_async_duty(index, duty_cycle);
            break;

        case TIMER_ARCH_16_BIT:
            ret = update_timer_16_bit_duty(index, duty_cycle);
            break;

        default:
            ret = PWM_ERROR_CONFIG;
            break;
    }

    return ret;
}

/**
 * @brief Updates the duty cycle of a single timer 8 bit instance, writing a raw compare value into the OCR register which drives the output pin
 * @param index         : pwm instance index
 * @param ocr_value    : new raw compare value, which shall not exceed the counter's TOP value
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : compare value is out of the counter's range, or underlying timer is not configured as a valid single PWM
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when reading or writing underlying timer's registers
 */
static pwm_error_t update_timer_8_bit_ocr(const uint8_t index, const uint16_t ocr_value)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    timer_8_bit_waveform_generation_t waveform = TIMER8BIT_WG_NORMAL;
    uint8_t ocra_value = 0;

    timerr = timer_8_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    switch(waveform)
    {
        // TOP value is set to 255, OCR register directly encodes the duty cycle
        case TIMER8BIT_WG_PWM_FAST_FULL_RANGE:
        case TIMER8BIT_WG_PWM_PHASE_CORRECT_FULL_RANGE:
        {
            // The compare value is bounded by the timer's counter width
            if (ocr_value > COUNTER_MAX_VALUE_8_BIT)
            {
                return PWM_ERROR_CONFIG;
            }
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr = timer_8_bit_set_ocra_register_value(timer_config->timer_index, (uint8_t) ocr_value);
            }
            else
            {
                timerr = timer_8_bit_set_ocrb_register_value(timer_config->timer_index, (uint8_t) ocr_value);
            }
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // TOP value is controlled by the OCRA register, so only the B hardware unit duty cycle can be updated
        case TIMER8BIT_WG_PWM_FAST_OCRA_MAX:
        case TIMER8BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        {
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                // Unit A is driven as a toggle output pin, so its duty cycle is fixed to 50% and cannot be updated
                return PWM_ERROR_CONFIG;
            }
            timerr = timer_8_bit_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            // A compare value above the TOP one would drive the output pin to a permanent state
            if ((0U == ocra_value) || (ocr_value > ocra_value))
            {
                return PWM_ERROR_CONFIG;
            }
            timerr = timer_8_bit_set_ocrb_register_value(timer_config->timer_index, (uint8_t) ocr_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        case TIMER8BIT_WG_CTC:
        case TIMER8BIT_WG_NORMAL:
        default:
            return PWM_ERROR_CONFIG;
    }

    return ret;
}

/**
 * @brief Updates the duty cycle of a single timer 8 bit asynchronous instance, writing a raw compare value into the OCR register which drives the output pin
 * @param index         : pwm instance index
 * @param ocr_value    : new raw compare value, which shall not exceed the counter's TOP value
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : compare value is out of the counter's range, or underlying timer is not configured as a valid single PWM
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when reading or writing underlying timer's registers
 */
static pwm_error_t update_timer_8_bit_async_ocr(const uint8_t index, const uint16_t ocr_value)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    timer_8_bit_async_waveform_generation_t waveform = TIMER8BIT_ASYNC_WG_NORMAL;
    uint8_t ocra_value = 0;

    timerr = timer_8_bit_async_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    switch(waveform)
    {
        // TOP value is set to 255, OCR register directly encodes the duty cycle
        case TIMER8BIT_ASYNC_WG_PWM_FAST_FULL_RANGE:
        case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_FULL_RANGE:
        {
            // The compare value is bounded by the timer's counter width
            if (ocr_value > COUNTER_MAX_VALUE_8_BIT)
            {
                return PWM_ERROR_CONFIG;
            }
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                timerr = timer_8_bit_async_set_ocra_register_value(timer_config->timer_index, (uint8_t) ocr_value);
            }
            else
            {
                timerr = timer_8_bit_async_set_ocrb_register_value(timer_config->timer_index, (uint8_t) ocr_value);
            }
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // TOP value is controlled by the OCRA register, so only the B hardware unit duty cycle can be updated
        case TIMER8BIT_ASYNC_WG_PWM_FAST_OCRA_MAX:
        case TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        {
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                // Unit A is driven as a toggle output pin, so its duty cycle is fixed to 50% and cannot be updated
                return PWM_ERROR_CONFIG;
            }
            timerr = timer_8_bit_async_get_ocra_register_value(timer_config->timer_index, &ocra_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            // A compare value above the TOP one would drive the output pin to a permanent state
            if ((0U == ocra_value) || (ocr_value > ocra_value))
            {
                return PWM_ERROR_CONFIG;
            }
            timerr = timer_8_bit_async_set_ocrb_register_value(timer_config->timer_index, (uint8_t) ocr_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        case TIMER8BIT_ASYNC_WG_CTC:
        case TIMER8BIT_ASYNC_WG_NORMAL:
        default:
            return PWM_ERROR_CONFIG;
    }

    return ret;
}

/**
 * @brief Updates the duty cycle of a single timer 16 bit instance, writing a raw compare value into the OCR register which drives the output pin
 * @param index         : pwm instance index
 * @param ocr_value    : new raw compare value, which shall not exceed the counter's TOP value
 * @return pwm_error_t  :
 *      PWM_ERROR_OK          : operation succeeded
 *      PWM_ERROR_CONFIG      : compare value is out of the counter's range, or underlying timer is not configured as a valid single PWM
 *      PWM_ERROR_TIMER_ISSUE : encountered issues when reading or writing underlying timer's registers
 */
static pwm_error_t update_timer_16_bit_ocr(const uint8_t index, const uint16_t ocr_value)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timer_error_t timerr = TIMER_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];

    timer_16_bit_waveform_generation_t waveform = TIMER16BIT_WG_NORMAL;
    uint16_t top_value = 0;

    timerr = timer_16_bit_get_waveform_generation(timer_config->timer_index, &waveform);
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    switch(waveform)
    {
        // TOP value is set by the timer resolution, either 255, 511 or 1023
        case TIMER16BIT_WG_PWM_FAST_8_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_8_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_FAST_9_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_9_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_FAST_10_bit_FULL_RANGE:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_10_bit_FULL_RANGE:
            top_value = timer_generic_resolution_to_top_value(derive_16_bit_timer_resolution_from_waveform_selection(waveform));
            break;

        // TOP value is governed by the ICR register
        case TIMER16BIT_WG_PWM_FAST_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_ICR_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_ICR_MAX:
            timerr = timer_16_bit_get_icr_register_value(timer_config->timer_index, &top_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;

        // TOP value is governed by the OCRA register, so only the B hardware unit duty cycle can be updated
        case TIMER16BIT_WG_PWM_FAST_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_CORRECT_OCRA_MAX:
        case TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_OCRA_MAX:
        {
            if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
            {
                // Unit A is driven as a toggle output pin, so its duty cycle is fixed to 50% and cannot be updated
                return PWM_ERROR_CONFIG;
            }
            timerr = timer_16_bit_get_ocra_register_value(timer_config->timer_index, &top_value);
            if (TIMER_ERROR_OK != timerr)
            {
                return PWM_ERROR_TIMER_ISSUE;
            }
            break;
        }

        // Misconfigured Timer, could not proceed further
        // The following modes are generally used to trigger interrupts and are not used as PWM modes
        case TIMER16BIT_WG_NORMAL:
        case TIMER16BIT_WG_CTC_ICR_MAX:
        case TIMER16BIT_WG_CTC_OCRA_MAX:
        default:
            return PWM_ERROR_CONFIG;
    }

    // A compare value above the TOP one would drive the output pin to a permanent state
    if ((0U == top_value) || (ocr_value > top_value))
    {
        return PWM_ERROR_CONFIG;
    }

    if (PWM_HARD_TIMER_UNIT_A == timer_config->unit)
    {
        timerr = timer_16_bit_set_ocra_register_value(timer_config->timer_index, &ocr_value);
    }
    else
    {
        timerr = timer_16_bit_set_ocrb_register_value(timer_config->timer_index, &ocr_value);
    }
    if (TIMER_ERROR_OK != timerr)
    {
        return PWM_ERROR_TIMER_ISSUE;
    }

    return ret;
}

pwm_error_t pwm_hard_update_ocr(const uint8_t index, const uint16_t ocr_value)
{
    if (!index_valid(index, PWM_TYPE_HARDWARE))
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    pwm_error_t ret = PWM_ERROR_OK;
    pwm_hard_static_config_t * timer_config = &pwm_config.hard[index];
    switch(timer_config->arch)
    {
        case TIMER_ARCH_8_BIT:
            ret = update_timer_8_bit_ocr(index, ocr_value);
            break;

        case TIMER_ARCH_8_BIT_ASYNC:
            ret = update_timer_8_bit_async_ocr(index, ocr_value);
            break;

        case TIMER_ARCH_16_BIT:
            ret = update_timer_16_bit_ocr(index, ocr_value);
            break;

        default:
            ret = PWM_ERROR_CONFIG;
            break;
    }

    return ret;
}


static inline pwm_error_t process_soft_end_of_period(const uint8_t index)
{
    // Tells if the pin actually changed its state during the current period,
    // so that edge events are only generated on real transitions
    const bool transition_happened = (pwm_config.soft[index].safe_state != soft_config[index].state);

    soft_config[index].start_tick = soft_config[index].last_tick;

    io_error_t ioerr = io_write(pwm_config.soft[index].io_index, pwm_config.soft[index].safe_state);
    if(IO_ERROR_OK != ioerr)
    {
        return PWM_ERROR_IO_ISSUE;
    }

    // Pin is now back to its safe state, so does the internal state tracking
    soft_config[index].state = pwm_config.soft[index].safe_state;

    // Generate the edge event matching the transition, but only if the pin really toggled
    // during this period (a duty cycle of 100% never toggles the pin, for instance)
    if(true == transition_happened)
    {
        if(IO_STATE_HIGH == pwm_config.soft[index].safe_state)
        {
            // Pin is transitioning from low to high state
            if(NULL != soft_config[index].events.rising_edge)
            {
                soft_config[index].events.rising_edge();
            }
        }
        else
        {
            // Pin is transitioning from high to low state
            if(NULL != soft_config[index].events.falling_edge)
            {
                soft_config[index].events.falling_edge();
            }
        }
    }

    // Generate the reset event
    if(NULL != soft_config[index].events.reset)
    {
        soft_config[index].events.reset();
    }

    // Call the toggling event as well (we're changing state !)
    if(NULL != soft_config[index].events.toggling)
    {
        soft_config[index].events.toggling();
    }

    return PWM_ERROR_OK;;
}

static inline pwm_error_t process_soft_toggling(const uint8_t index)
{
    pwm_error_t ret = PWM_ERROR_OK;
    // If starting safe state matches last updated state, it means we are still on the 'left' part of the PWM cycle
    // So we need to operate the transition
    if(pwm_config.soft[index].safe_state == soft_config[index].state)
    {
        io_error_t ioerr = IO_ERROR_OK;
        if(IO_STATE_LOW == soft_config[index].state)
        {
            ioerr = io_write(pwm_config.soft[index].io_index, IO_STATE_HIGH);

            // Generate event
            if(IO_ERROR_OK == ioerr && NULL != soft_config[index].events.rising_edge)
            {
                soft_config[index].events.rising_edge();
            }
        }
        else
        {
            ioerr = io_write(pwm_config.soft[index].io_index, IO_STATE_LOW);

            // Generate event
            if(IO_ERROR_OK == ioerr && NULL != soft_config[index].events.falling_edge)
            {
                soft_config[index].events.falling_edge();
            }
        }

        // Global IOError check
        if(IO_ERROR_OK != ioerr)
        {
            ret = PWM_ERROR_IO_ISSUE;
        }
        else
        {
            // Track the new state so that this transition is not performed twice within the same period
            // (the period is still measured from its very beginning, which happens to be start_tick)
            soft_config[index].state = (IO_STATE_LOW == soft_config[index].state) ? IO_STATE_HIGH : IO_STATE_LOW;

            // Call the toggling event as well (we're changing state !)
            if(NULL != soft_config[index].events.toggling)
            {
                soft_config[index].events.toggling();
            }
        }
    }
    return ret;
}

pwm_error_t pwm_process(void)
{
    pwm_error_t ret = PWM_ERROR_OK;
    timebase_error_t timberr = TIMEBASE_ERROR_OK;
    uint16_t duration = 0;
    uint8_t timebase_index = 0;

    // Nothing to do for the hardware part, this is already automatically handled
    // by the timers themselves.
    for(uint8_t index = 0 ; index < PWM_MAX_SOFT_INSTANCES; index++)
    {
        if(true == soft_config[index].started)
        {
            timebase_index = pwm_config.soft[index].timebase_index;
            timberr = timebase_get_tick(timebase_index, &soft_config[index].last_tick);
            if (TIMEBASE_ERROR_OK != timberr)
            {
                if (PWM_ERROR_OK == ret)
                {
                    ret = PWM_ERROR_TIMEBASE_ISSUE;
                }
                continue;
            }

            timberr = timebase_get_duration(&soft_config[index].start_tick, &soft_config[index].last_tick, &duration);
            if (TIMEBASE_ERROR_OK != timberr)
            {
                if (PWM_ERROR_OK == ret)
                {
                    ret = PWM_ERROR_TIMEBASE_ISSUE;
                }
                continue;
            }

            // We reached the end of the current period, it's time to start a new one !
            if(duration >= soft_config[index].period)
            {
                const pwm_error_t err = process_soft_end_of_period(index);
                if ((PWM_ERROR_OK != err) && (PWM_ERROR_OK == ret))
                {
                    ret = err;
                }
                continue;
            }

            // We are now in the 'right' part of the PWM, there's is probably some work to do !
            if(duration >= soft_config[index].switch_tick)
            {
                const pwm_error_t err = process_soft_toggling(index);
                if ((PWM_ERROR_OK != err) && (PWM_ERROR_OK == ret))
                {
                    ret = err;
                }
                continue;
            }
        }
    }

    // Every started instance is processed, and the first encountered error is brought back
    // to calling layer for error handling
    return ret;
}



static inline bool type_valid(const pwm_type_t type)
{
    return (PWM_TYPE_SOFTWARE == type) || (PWM_TYPE_HARDWARE == type);
}

static inline bool index_valid(const uint8_t index, const pwm_type_t type)
{
    if (false == type_valid(type))
    {
        return false;
    }
    if (PWM_TYPE_HARDWARE == type)
    {
        return index < PWM_MAX_HARD_INSTANCES;
    }
    return index < PWM_MAX_SOFT_INSTANCES;
}


pwm_error_t pwm_soft_register_event(const uint8_t index, const pwm_soft_event_callback_t callback, const pwm_soft_event_t when)
{
    if(false == index_valid(index, PWM_TYPE_SOFTWARE))
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    pwm_error_t ret = PWM_ERROR_OK;
    switch(when)
    {
        case PWM_SOFT_EVENT_FALLING_EDGE:
            soft_config[index].events.falling_edge = callback;
            break;

        case PWM_SOFT_EVENT_TOGGLED:
            soft_config[index].events.toggling = callback;
            break;

        case PWM_SOFT_EVENT_RESET:
            soft_config[index].events.reset = callback;
            break;

        case PWM_SOFT_EVENT_RISING_EDGE:
            soft_config[index].events.rising_edge = callback;
            break;

        default:
            ret = PWM_ERROR_CONFIG;
            break;
    }

    return ret;
}

pwm_error_t pwm_soft_remove_event(const uint8_t index, const pwm_soft_event_t when)
{
    if(false == index_valid(index, PWM_TYPE_SOFTWARE))
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    pwm_error_t ret = PWM_ERROR_OK;
    switch(when)
    {
        case PWM_SOFT_EVENT_FALLING_EDGE:
            soft_config[index].events.falling_edge = NULL;
            break;

        case PWM_SOFT_EVENT_TOGGLED:
            soft_config[index].events.toggling = NULL;
            break;

        case PWM_SOFT_EVENT_RESET:
            soft_config[index].events.reset = NULL;
            break;

        case PWM_SOFT_EVENT_RISING_EDGE:
            soft_config[index].events.rising_edge = NULL;
            break;

        default:
            ret = PWM_ERROR_CONFIG;
            break;
    }

    return ret;
}

pwm_error_t pwm_soft_clear_all_events(const uint8_t index)
{
    if(false == index_valid(index, PWM_TYPE_SOFTWARE))
    {
        return PWM_ERROR_INDEX_OUT_OF_RANGE;
    }

    soft_config[index].events.falling_edge = NULL;
    soft_config[index].events.rising_edge = NULL;
    soft_config[index].events.toggling = NULL;
    soft_config[index].events.reset = NULL;

    return PWM_ERROR_OK;
}
