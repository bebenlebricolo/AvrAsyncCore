#include <stddef.h>

#include "timebase.h"
#include "timebase_stub.h"

bool timebase_stub_initialised = false;

#define TIMEBASE_STUB_MAX_STUBBED_TICKS (32U)

/**
 * @brief Holds the stubbed ticks which will be served on each timebase_get_tick call
*/
typedef struct
{
    uint16_t values[TIMEBASE_STUB_MAX_STUBBED_TICKS];   /**< Stubbed ticks data                    */
    uint8_t index;                                      /**< Current FIFO index                    */
    uint8_t length;                                     /**< Number of stubbed ticks in the FIFO   */
} stubbed_ticks_t;

static stubbed_ticks_t ticks_fifo = {0};
static uint16_t next_duration = 0;
static uint32_t tick_frequency = 1000U; /**< Gives the amount of ticks this stubbed timebase generates per second */

/**
 * @brief Pops a single tick from the stubbed FIFO, looping back to the first value when the end of the FIFO is reached
 *
 * @return the next stubbed tick value, 0 if the FIFO is empty
*/
static inline uint16_t get_stubbed_tick(void)
{
    uint16_t returned_value = 0;
    if (0 != ticks_fifo.length)
    {
        returned_value = ticks_fifo.values[ticks_fifo.index];
        ticks_fifo.index++;
        ticks_fifo.index %= ticks_fifo.length;
    }
    return returned_value;
}

timebase_error_t timebase_get_tick(const uint8_t id, uint16_t * const tick)
{
    (void) id;
    *tick = get_stubbed_tick();
    return TIMEBASE_ERROR_OK;
}

timebase_error_t timebase_is_initialised(const uint8_t id, bool * const initialised)
{
    (void) id;
    *initialised = timebase_stub_initialised;
    return TIMEBASE_ERROR_OK;
}

timebase_error_t timebase_get_duration(uint16_t const * const reference, uint16_t const * const new_tick, uint16_t * const duration)
{
    // Duration is computed from the stubbed ticks, so that tests can drive the whole
    // software PWM with a single stream of ticks (wrap-around safe by construction)
    *duration = (uint16_t) (*new_tick - *reference);
    return TIMEBASE_ERROR_OK;
}

timebase_error_t timebase_compute_period_from_frequency(const uint8_t id, uint32_t const * const frequency, const timebase_frequency_t funit, uint16_t * const period)
{
    // Aligned with the real driver contract : index validation first, then NULL pointers and zero frequency
    if (id >= TIMEBASE_MAX_MODULES)
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    if ((NULL == frequency) || (NULL == period))
    {
        return TIMEBASE_ERROR_NULL_POINTER;
    }

    if (0U == *frequency)
    {
        return TIMEBASE_ERROR_FREQUENCY_TOO_LOW;
    }

    (void) funit;
    *period = next_duration;
    return TIMEBASE_ERROR_OK;
}

timebase_error_t timebase_compute_frequency_from_period(const uint8_t id, const uint16_t * const period, const timebase_frequency_t funit, uint32_t * const frequency)
{
    // Aligned with the real driver contract : index validation first, then NULL pointers
    if (id >= TIMEBASE_MAX_MODULES)
    {
        return TIMEBASE_ERROR_INVALID_INDEX;
    }

    if ((NULL == period) || (NULL == frequency))
    {
        return TIMEBASE_ERROR_NULL_POINTER;
    }

    if (0 == *period)
    {
        return TIMEBASE_ERROR_FREQUENCY_TOO_HIGH;
    }

    uint32_t multiplicator = (TIMEBASE_FREQUENCY_MILLI_HZ == funit) ? 1000U : 1U;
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

void timebase_stub_set_next_duration(const uint16_t duration)
{
    next_duration = duration;
}

void timebase_stub_set_tick_frequency(const uint32_t frequency)
{
    tick_frequency = frequency;
}

void timebase_stub_set_times(uint16_t const * const ticks, const uint8_t len)
{
    uint8_t length = (len <= TIMEBASE_STUB_MAX_STUBBED_TICKS) ? len : TIMEBASE_STUB_MAX_STUBBED_TICKS;
    for (uint8_t i = 0 ; i < length ; i++)
    {
        ticks_fifo.values[i] = ticks[i];
    }
    ticks_fifo.length = length;
    ticks_fifo.index = 0;
}

void timebase_stub_reset(void)
{
    for (uint8_t i = 0 ; i < TIMEBASE_STUB_MAX_STUBBED_TICKS ; i++)
    {
        ticks_fifo.values[i] = 0;
    }
    ticks_fifo.index = 0;
    ticks_fifo.length = 0;
    next_duration = 0;
    tick_frequency = 1000U;
    timebase_stub_initialised = false;
}
