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

#include <stdbool.h>
#include <stddef.h>
#include <limits.h>

#include "config.h"
#include "timebase.h"
#include "timebase_internal.h"

#include "timer_8_bit.h"
#include "timer_16_bit.h"
#include "timer_8_bit_async.h"

#ifdef UNIT_TESTING
    /* Host tests are single-threaded and do not simulate interrupt exclusion. */
    #define TIMEBASE_ATOMIC_BLOCK(...)
    #define TIMEBASE_ATOMIC_RESTORESTATE 0U
#else
    #include <util/atomic.h>
    #define TIMEBASE_ATOMIC_BLOCK ATOMIC_BLOCK
    #define TIMEBASE_ATOMIC_RESTORESTATE ATOMIC_RESTORESTATE
#endif

#ifndef TIMEBASE_MAX_MODULES
    #warning "TIMEBASE_MAX_MODULES define is missing, please set the maximum number of available timebase modules in your config.h"
    #define TIMEBASE_MAX_MODULES 1U
#endif

timebase_internal_config_t timebase_internal_config[TIMEBASE_MAX_MODULES] = {0};

static inline bool is_index_valid(const uint8_t id)
{
    bool out = true;
    if (id >= TIMEBASE_MAX_MODULES)
    {
        out = false;
    }
    return out;
}

static inline void clear_accumulator(const uint8_t id)
{
    /* Critical: keep the ISR from reading a torn programmed/running pair while
     * the previous accumulator is invalidated during reconfiguration. */
    TIMEBASE_ATOMIC_BLOCK(TIMEBASE_ATOMIC_RESTORESTATE)
    {
        timebase_internal_config[id].accumulator.programmed = 0U;
        timebase_internal_config[id].accumulator.running = 0U;
    }
}

static inline void publish_accumulator(const uint8_t id, const uint16_t programmed)
{
    /* Critical: publish the new limit and reset its running value as one
     * coherent pair before the ISR can use them. */
    TIMEBASE_ATOMIC_BLOCK(TIMEBASE_ATOMIC_RESTORESTATE)
    {
        timebase_internal_config[id].accumulator.programmed = programmed;
        timebase_internal_config[id].accumulator.running = 0U;
    }
}

static void reset_internal_config(const uint8_t id)
{
    /* Critical: reset all multi-byte ISR-shared fields together so the compare
     * ISR cannot observe a partial 16-bit tick/accumulator state. */
    TIMEBASE_ATOMIC_BLOCK(TIMEBASE_ATOMIC_RESTORESTATE)
    {
        timebase_internal_config[id].accumulator.programmed = 0U;
        timebase_internal_config[id].accumulator.running = 0U;
        timebase_internal_config[id].tick = 0U;
    }
    timebase_internal_config[id].arch = TIMER_ARCH_UNDEFINED;
    timebase_internal_config[id].timer_id = 0;
    timebase_internal_config[id].initialised = false;
}

static inline timebase_error_t setup_8_bit_timer(const uint8_t timebase_id, uint32_t const * const clock_freq, uint32_t const * const target_freq)
{
    bool initialised = false;
    timer_error_t err = timer_8_bit_is_initialised(timebase_internal_config[timebase_id].timer_id, &initialised);
    uint8_t timer_id = timebase_internal_config[timebase_id].timer_id;

    if (TIMER_ERROR_OK != err)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    if(false == initialised)
    {
        return TIMEBASE_ERROR_TIMER_UNINITIALISED;
    }

    uint8_t ocra = 0;
    uint16_t accumulator = 0;
    clear_accumulator(timebase_id);
    timer_8_bit_prescaler_selection_t prescaler = TIMER8BIT_CLK_NO_CLOCK;
    timer_error_t ret = timer_8_bit_compute_matching_parameters(clock_freq,
                                                                target_freq,
                                                                &prescaler,
                                                                &ocra,
                                                                &accumulator);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    ret = timer_8_bit_stop(timer_id);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    timer_8_bit_config_t config = {0};
    ret = timer_8_bit_get_default_config(&config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    // Use old handle
    config.timing_config.comp_mode_a = TIMER8BIT_CMOD_CLEAR_OCnX;
    config.timing_config.comp_mode_b = TIMER8BIT_CMOD_NORMAL;
    config.timing_config.ocra_val = ocra;
    config.timing_config.prescaler = prescaler;
    config.interrupt_config.it_comp_match_a = true;

    ret = timer_8_bit_reconfigure(timebase_internal_config[timebase_id].timer_id, &config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    publish_accumulator(timebase_id, accumulator);
    return TIMEBASE_ERROR_OK;
}

static inline timebase_error_t setup_8_bit_async_timer(const uint8_t timebase_id, uint32_t const * const clock_freq, uint32_t const * const target_freq)
{
    bool initialised = false;
    timer_error_t err = timer_8_bit_async_is_initialised(timebase_internal_config[timebase_id].timer_id, &initialised);
    uint8_t timer_id = timebase_internal_config[timebase_id].timer_id;
    if (TIMER_ERROR_OK != err)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    if(false == initialised)
    {
        return TIMEBASE_ERROR_TIMER_UNINITIALISED;
    }

    uint8_t ocra = 0;
    uint16_t accumulator = 0;
    clear_accumulator(timebase_id);
    timer_8_bit_async_prescaler_selection_t prescaler = TIMER8BIT_ASYNC_CLK_NO_CLOCK;
    timer_error_t ret = timer_8_bit_async_compute_matching_parameters(clock_freq,
                                                                      target_freq,
                                                                      &prescaler,
                                                                      &ocra,
                                                                      &accumulator);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    ret = timer_8_bit_async_stop(timer_id);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    timer_8_bit_async_config_t config = {0};
    ret = timer_8_bit_async_get_default_config(&config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    // Use old handle
    config.timing_config.comp_match_a = TIMER8BIT_ASYNC_CMOD_CLEAR_OCnX;
    config.timing_config.comp_match_b = TIMER8BIT_ASYNC_CMOD_NORMAL;
    config.timing_config.ocra_val = ocra;
    config.timing_config.prescaler = prescaler;
    config.interrupt_config.it_comp_match_a = true;

    ret = timer_8_bit_async_reconfigure(timebase_internal_config[timebase_id].timer_id, &config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    publish_accumulator(timebase_id, accumulator);
    return TIMEBASE_ERROR_OK;
}

static inline timebase_error_t setup_16_bit_timer(const uint8_t timebase_id, uint32_t const * const clock_freq, uint32_t const * const target_freq)
{
    bool initialised = false;
    timer_error_t err = timer_16_bit_is_initialised(timebase_internal_config[timebase_id].timer_id, &initialised);
    if (TIMER_ERROR_OK != err)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    if(false == initialised)
    {
        return TIMEBASE_ERROR_TIMER_UNINITIALISED;
    }

    uint16_t ocra = 0;
    uint16_t accumulator = 0;
    clear_accumulator(timebase_id);
    timer_16_bit_prescaler_selection_t prescaler = TIMER16BIT_CLK_NO_CLOCK;
    timer_error_t ret = timer_16_bit_compute_matching_parameters(clock_freq,
                                                                 target_freq,
                                                                 TIMER_GENERIC_RESOLUTION_16_BIT,
                                                                 &prescaler,
                                                                 &ocra,
                                                                 &accumulator);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    ret = timer_16_bit_stop(timebase_internal_config[timebase_id].timer_id);

    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    timer_16_bit_config_t config = {0};
    ret = timer_16_bit_get_default_config(&config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    // Use old handle
    config.timing_config.comp_match_a = TIMER16BIT_CMOD_CLEAR_OCnX;
    config.timing_config.comp_match_b = TIMER16BIT_CMOD_NORMAL;
    config.timing_config.ocra_val = ocra;
    config.timing_config.prescaler = prescaler;
    config.interrupt_config.it_comp_match_a = true;

    ret = timer_16_bit_reconfigure(timebase_internal_config[timebase_id].timer_id, &config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    publish_accumulator(timebase_id, accumulator);
    return TIMEBASE_ERROR_OK;
}

/* Timebase owns compare A while initialised. Deinit disables only that interrupt
 * and stops the clock; the application retains the underlying timer lifecycle. */
static inline timebase_error_t deinit_8_bit_timer(const uint8_t timer_id)
{
    timer_8_bit_interrupt_config_t config = {0};
    timer_error_t ret = timer_8_bit_get_interrupt_config(timer_id, &config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    config.it_comp_match_a = false;
    ret = timer_8_bit_set_interrupt_config(timer_id, &config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    ret = timer_8_bit_stop(timer_id);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }
    return TIMEBASE_ERROR_OK;
}

static inline timebase_error_t deinit_8_bit_async_timer(const uint8_t timer_id)
{
    timer_8_bit_async_interrupt_config_t config = {0};
    timer_error_t ret = timer_8_bit_async_get_interrupt_config(timer_id, &config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    config.it_comp_match_a = false;
    ret = timer_8_bit_async_set_interrupt_config(timer_id, &config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    ret = timer_8_bit_async_stop(timer_id);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }
    return TIMEBASE_ERROR_OK;
}

static inline timebase_error_t deinit_16_bit_timer(const uint8_t timer_id)
{
    timer_16_bit_interrupt_config_t config = {0};
    timer_error_t ret = timer_16_bit_get_interrupt_config(timer_id, &config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    config.it_comp_match_a = false;
    ret = timer_16_bit_set_interrupt_config(timer_id, &config);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }

    ret = timer_16_bit_stop(timer_id);
    if (TIMER_ERROR_OK != ret)
    {
        return TIMEBASE_ERROR_TIMER_ERROR;
    }
    return TIMEBASE_ERROR_OK;
}

static inline timebase_error_t convert_timescale_to_frequency(const uint8_t id, uint32_t * const target_frequency)
{
    /* Handle target frequency */
    switch (timebase_static_config[id].timescale)
    {
        case TIMEBASE_TIMESCALE_MICROSECONDS:
            *target_frequency = 1000000UL;
            break;
        case TIMEBASE_TIMESCALE_MILLISECONDS:
            *target_frequency = 1000UL;
            break;
        case TIMEBASE_TIMESCALE_SECONDS:
            *target_frequency = 1UL;
            break;
        case TIMEBASE_TIMESCALE_CUSTOM:
            *target_frequency = timebase_static_config[id].custom_target_freq;
            break;
        default:
            return TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE;
    }
    return TIMEBASE_ERROR_OK;
}

timebase_error_t timebase_compute_timer_parameters(const uint8_t id, uint16_t * const prescaler_val, uint16_t * const ocr_value, uint16_t * const accumulator)
{
    timer_8_bit_prescaler_selection_t prescaler = TIMER8BIT_CLK_NO_CLOCK;
    uint32_t target_frequency = 0;
    if (false == is_index_valid(id))
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    if (NULL == prescaler_val || NULL == ocr_value || NULL == accumulator)
    {
        return TIMEBASE_ERROR_NULL_POINTER;
    }

    timebase_error_t ret = convert_timescale_to_frequency(id, &target_frequency);
    if (TIMEBASE_ERROR_OK != ret)
    {
        return ret;
    }
    uint16_t ocra = 0;
    timer_error_t timer_ret = TIMER_ERROR_OK;

    // Initialise each timer using the right parameters set
    switch(timebase_static_config[id].timer.type)
    {
        case TIMER_ARCH_8_BIT:
            timer_ret = timer_8_bit_compute_matching_parameters(&timebase_static_config[id].clock_freq,
                                                                &target_frequency,
                                                                &prescaler,
                                                                (uint8_t*) &ocra,
                                                                accumulator);
            if (TIMER_ERROR_OK != timer_ret)
            {
                return TIMEBASE_ERROR_TIMER_ERROR;
            }
            *prescaler_val = timer_8_bit_prescaler_to_value(prescaler);
            *ocr_value = ocra;
            break;

        case TIMER_ARCH_8_BIT_ASYNC:
            timer_ret = timer_8_bit_async_compute_matching_parameters(&timebase_static_config[id].clock_freq,
                                                                      &target_frequency,
                                                                      (timer_8_bit_async_prescaler_selection_t *) &prescaler,
                                                                      (uint8_t*) &ocra,
                                                                      accumulator);
            if (TIMER_ERROR_OK != timer_ret)
            {
                return TIMEBASE_ERROR_TIMER_ERROR;
            }
            *prescaler_val = timer_8_bit_async_prescaler_to_value((timer_8_bit_async_prescaler_selection_t) prescaler);
            *ocr_value = ocra;
            break;

        case TIMER_ARCH_16_BIT:
            timer_ret = timer_16_bit_compute_matching_parameters(&timebase_static_config[id].clock_freq,
                                                                 &target_frequency,
                                                                 TIMER_GENERIC_RESOLUTION_16_BIT,
                                                                 (timer_16_bit_prescaler_selection_t *)&prescaler,
                                                                 &ocra,
                                                                 accumulator);
            if (TIMER_ERROR_OK != timer_ret)
            {
                return TIMEBASE_ERROR_TIMER_ERROR;
            }
            *prescaler_val = timer_16_bit_prescaler_to_value((timer_16_bit_prescaler_selection_t) prescaler);
            *ocr_value = ocra;
            break;

        default:
            return TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE;
    }
    return TIMEBASE_ERROR_OK;
}


timebase_error_t timebase_init(const uint8_t id)
{
    timebase_error_t ret = TIMEBASE_ERROR_OK;
    if (false == is_index_valid(id))
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    uint32_t target_freq = 0;
    ret = convert_timescale_to_frequency(id, &target_freq);
    if (TIMEBASE_ERROR_OK != ret)
    {
        return ret;
    }

    if ((TIMER_ARCH_8_BIT != timebase_static_config[id].timer.type) &&
        (TIMER_ARCH_8_BIT_ASYNC != timebase_static_config[id].timer.type) &&
        (TIMER_ARCH_16_BIT != timebase_static_config[id].timer.type))
    {
        return TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE;
    }

    timebase_internal_config[id].initialised = false;
    timebase_internal_config[id].timer_id = timebase_static_config[id].timer.index;
    timebase_internal_config[id].arch = timebase_static_config[id].timer.type;

    // Initialise each timer using the right parameters set
    switch(timebase_static_config[id].timer.type)
    {
        case TIMER_ARCH_8_BIT:
            ret = setup_8_bit_timer(id, &(timebase_static_config[id].clock_freq), &target_freq);
            break;

        case TIMER_ARCH_8_BIT_ASYNC:
            ret = setup_8_bit_async_timer(id,  &(timebase_static_config[id].clock_freq), &target_freq);
            break;

        case TIMER_ARCH_16_BIT:
            ret = setup_16_bit_timer(id, &(timebase_static_config[id].clock_freq), &target_freq);
            break;

        default:
            return TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE;
    }

    if (TIMEBASE_ERROR_OK == ret)
    {
        timebase_internal_config[id].initialised = true;
    }
    return ret;
}

void timebase_interrupt_callback(const uint8_t timebase_id)
{
    if (false == is_index_valid(timebase_id))
    {
        return;
    }

    /* The lifecycle gate is a single byte on AVR, so its volatile read is atomic. */
    if (false == timebase_internal_config[timebase_id].initialised)
    {
        return;
    }

    /* AVR vector entry already disables interrupts, so this ISR-side update needs
     * no nested atomic block; volatile ensures every shared access is emitted. */

    // If an accumulator value was set, increment it and when the running accumulator matches the programmed one,
    // This counts as a new tick.
    if (timebase_internal_config[timebase_id].accumulator.programmed != 0)
    {
        if (timebase_internal_config[timebase_id].accumulator.running < timebase_internal_config[timebase_id].accumulator.programmed)
        {
            timebase_internal_config[timebase_id].accumulator.running++;
        }
        else
        {
            timebase_internal_config[timebase_id].accumulator.running = 0;
            timebase_internal_config[timebase_id].tick++;
        }
    }
    // Otherwise, no accumulator is set, so an interrupt means direct tick increment.
    else
    {
        timebase_internal_config[timebase_id].tick++;
    }
}

timebase_error_t timebase_compute_period_from_frequency(const uint8_t id, uint32_t const * const frequency, const timebase_frequency_t funit, uint16_t * const period)
{
    if (false == is_index_valid(id))
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    if (NULL == frequency || NULL == period)
    {
        return TIMEBASE_ERROR_NULL_POINTER;
    }

    uint32_t multiplicator = 1U;
    uint32_t tick_frequency = 0U;
    if(TIMEBASE_FREQUENCY_MILLI_HZ == funit)
    {
        multiplicator = 1000U;
    }

    switch(timebase_static_config[id].timescale)
    {
        case TIMEBASE_TIMESCALE_SECONDS:
            tick_frequency = 1UL;
            break;

        case TIMEBASE_TIMESCALE_MILLISECONDS:
            tick_frequency = 1000UL;
            break;

        case TIMEBASE_TIMESCALE_MICROSECONDS:
            tick_frequency = 1000000UL;
            break;

        case TIMEBASE_TIMESCALE_CUSTOM:
            tick_frequency = timebase_static_config[id].custom_target_freq;
            break;

        case TIMEBASE_TIMESCALE_UNDEFINED:
        default:
            return TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE;
    }

    if (0U == *frequency)
    {
        return TIMEBASE_ERROR_FREQUENCY_TOO_LOW;
    }

    // This wide intermediate prevents overflow before the output range check.
    // It is only used at configuration time, not in the runtime tick path.
    uint64_t calculated_period = ((uint64_t) multiplicator * (uint64_t) tick_frequency) / (uint64_t) *frequency;

    // If we reach 0, it means we cannot achieve the required frequency
    if(calculated_period <= 1U)
    {
        return TIMEBASE_ERROR_FREQUENCY_TOO_HIGH;
    }

    if(calculated_period > (uint64_t) USHRT_MAX)
    {
        return TIMEBASE_ERROR_FREQUENCY_TOO_LOW;
    }

    *period = (uint16_t) calculated_period;

    return TIMEBASE_ERROR_OK;
}


timebase_error_t timebase_deinit(const uint8_t id)
{
    if (false == is_index_valid(id))
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    if (false == timebase_internal_config[id].initialised)
    {
        return TIMEBASE_ERROR_UNINITIALISED;
    }

    timebase_error_t ret = TIMEBASE_ERROR_OK;
    switch (timebase_internal_config[id].arch)
    {
        case TIMER_ARCH_8_BIT:
            ret = deinit_8_bit_timer(timebase_internal_config[id].timer_id);
            break;

        case TIMER_ARCH_8_BIT_ASYNC:
            ret = deinit_8_bit_async_timer(timebase_internal_config[id].timer_id);
            break;

        case TIMER_ARCH_16_BIT:
            ret = deinit_16_bit_timer(timebase_internal_config[id].timer_id);
            break;

        default:
            return TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE;
    }

    if (TIMEBASE_ERROR_OK != ret)
    {
        return ret;
    }

    reset_internal_config(id);
    return TIMEBASE_ERROR_OK;
}


timebase_error_t timebase_get_tick(const uint8_t id, uint16_t * const tick)
{
    if (false == is_index_valid(id))
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    if (NULL == tick)
    {
        return TIMEBASE_ERROR_NULL_POINTER;
    }

    if (false == timebase_internal_config[id].initialised)
    {
        return TIMEBASE_ERROR_UNINITIALISED;
    }

    uint16_t current_tick = 0U;
    /* Critical: prevent the compare ISR from updating the 16-bit tick between
     * the two byte reads on AVR. */
    TIMEBASE_ATOMIC_BLOCK(TIMEBASE_ATOMIC_RESTORESTATE)
    {
        current_tick = timebase_internal_config[id].tick;
    }
    *tick = current_tick;

    return TIMEBASE_ERROR_OK;
}

timebase_error_t timebase_get_duration(uint16_t const * const reference, uint16_t const * const new_tick, uint16_t * const duration)
{
    if( NULL == reference || NULL == new_tick || NULL == duration)
    {
        return TIMEBASE_ERROR_NULL_POINTER;
    }

    // Two 16-bit snapshots can only resolve intervals shorter than 65536 ticks.
    // If the counter wrapped, compute the distance across the single possible wrap.
    if (*reference > *new_tick)
    {
        uint32_t offset_tick = (uint32_t) *new_tick + (USHRT_MAX + 1UL);
        *duration = (offset_tick - (uint32_t) *reference);
    }
    else
    {
        *duration = *new_tick - *reference;
    }

    return TIMEBASE_ERROR_OK;
}

timebase_error_t timebase_get_duration_now(const uint8_t id, uint16_t const * const reference, uint16_t * const duration)
{
    if (false == is_index_valid(id))
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    if (NULL == reference || NULL == duration)
    {
        return TIMEBASE_ERROR_NULL_POINTER;
    }

    uint16_t now = 0;
    timebase_error_t err = timebase_get_tick(id, &now);
    if (TIMEBASE_ERROR_OK != err)
    {
        return err;
    }

    return timebase_get_duration(reference, &now, duration);
}

timebase_error_t timebase_is_initialised(const uint8_t id, bool * const initialised)
{
    if (false == is_index_valid(id))
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    if (NULL == initialised)
    {
        return TIMEBASE_ERROR_NULL_POINTER;
    }

    *initialised = timebase_internal_config[id].initialised;
    return TIMEBASE_ERROR_OK;
}

timebase_error_t timebase_compute_frequency_from_period(const uint8_t id, const uint16_t * const period, const timebase_frequency_t funit, uint32_t * const frequency)
{
    if (false == is_index_valid(id))
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    if (NULL == period || NULL == frequency)
    {
        return TIMEBASE_ERROR_NULL_POINTER;
    }

    if (0 == *period)
    {
        return TIMEBASE_ERROR_FREQUENCY_TOO_HIGH;
    }

    uint32_t multiplicator = 1U;
    uint32_t tick_frequency = 0U;
    if(TIMEBASE_FREQUENCY_MILLI_HZ == funit)
    {
        multiplicator = 1000U;
    }

    // Each timescale encodes the amount of ticks this timebase generates per second,
    // so the output frequency is the ratio between this tick frequency and the input period
    switch(timebase_static_config[id].timescale)
    {
        case TIMEBASE_TIMESCALE_SECONDS:
            tick_frequency = 1UL;
            break;

        case TIMEBASE_TIMESCALE_MILLISECONDS:
            tick_frequency = 1000UL;
            break;

        case TIMEBASE_TIMESCALE_MICROSECONDS:
            tick_frequency = 1000000UL;
            break;

        case TIMEBASE_TIMESCALE_CUSTOM:
            tick_frequency = timebase_static_config[id].custom_target_freq;
            break;

        case TIMEBASE_TIMESCALE_UNDEFINED:
        default:
            return TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE;
    }

    // Keep the configuration-time intermediate wide enough to avoid overflow
    // before checking whether the output frequency is representable.
    uint64_t calculated_frequency = ((uint64_t) multiplicator * (uint64_t) tick_frequency) / (uint64_t) *period;
    if (0U == calculated_frequency)
    {
        return TIMEBASE_ERROR_FREQUENCY_TOO_LOW;
    }

    if (calculated_frequency > (uint64_t) UINT32_MAX)
    {
        return TIMEBASE_ERROR_FREQUENCY_TOO_HIGH;
    }

    *frequency = (uint32_t) calculated_frequency;
    return TIMEBASE_ERROR_OK;
}
