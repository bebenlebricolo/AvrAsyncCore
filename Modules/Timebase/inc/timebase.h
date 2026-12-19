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

#ifndef TIMEBASE_HEADER
#define TIMEBASE_HEADER

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>
#include <stdbool.h>
#include "config.h"
#include "timer_generic.h"

/**
 * @brief Describes available error codes for this timebase module
*/
typedef enum
{
    TIMEBASE_ERROR_OK,                      /**< No particular error                                            */
    TIMEBASE_ERROR_UNINITIALISED,           /**< Targeted timebase instance has not been initialised yet
                                                 (essentially meaning underlying timer has not been configured
                                                 yet, so timebase may run eratically)                           */
    TIMEBASE_ERROR_NULL_POINTER,            /**< One or more parameters are not initialised properly            */
    TIMEBASE_ERROR_INVALID_INDEX,           /**< Index is not set correctly, probably out of bounds             */
    TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE,  /**< Given timer type is not compatible with timer_arch_t enum      */
    TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE,   /**< Given timescale is not relevant to timebase module             */

    TIMEBASE_ERROR_FREQUENCY_TOO_HIGH,      /**< Targeted timebase instance could not implement given frequency */
    TIMEBASE_ERROR_TIMER_UNINITIALISED,     /**< Underlying timer is not initialised                            */
    TIMEBASE_ERROR_TIMER_ERROR,             /**< Encountered an error while using underlying timer driver       */
    TIMEBASE_ERROR_FREQUENCY_TOO_LOW,       /**< Given frequency is zero or requires a period beyond 16 bits    */
} timebase_error_t;

/**
 * @brief Selects the reference timebase
*/
typedef enum
{
    TIMEBASE_TIMESCALE_UNDEFINED,       /**< Undefined timescale, default value                                                     */
    TIMEBASE_TIMESCALE_MICROSECONDS,    /**< Microsecond timescale                                                                  */
    TIMEBASE_TIMESCALE_MILLISECONDS,    /**< Millisecond timescale                                                                  */
    TIMEBASE_TIMESCALE_SECONDS,         /**< Second timescale                                                                       */
    TIMEBASE_TIMESCALE_CUSTOM,          /**< Custom timescale, allows to use a custom configuration to handle timebase generation   */
} timebase_timescale_t;

/**
 * @brief Packs frequencies base units.
 * @details This enum is quite strange but allows us to calculate timebase ticks periods for frequencies that are lower than 1 Hz.
 * Amongst other things, it prevents from using floating point arithmetics (which is heavy) and allows us to
 * Generate very slow events, that could make sense from a pure timing point of view.
 */
typedef enum
{
    TIMEBASE_FREQUENCY_HZ,       /**< Default Hz unit for frequencies   */
    TIMEBASE_FREQUENCY_MILLI_HZ, /**< Quite weird to see this, but that's the only way we can calculate periods for frequencies that are lower than 1 HZ */
} timebase_frequency_t;

/**
 * @brief Initialisation structure
*/
typedef struct
{
    struct
    {
        timer_arch_t type;  /**< Used to select a timer from its type                                       */
        uint8_t index;          /**< Used to select a particular timer from the available ones                  */
    } timer;
    uint32_t clock_freq;              /**< Gives the CPU frequency to compute the right prescaler for the timebase    */

    struct
    {
        timebase_timescale_t timescale; /**< Selects what is the resolution of the timer                                                */
        uint32_t custom_target_freq;    /**< Custom target frequency (only used if timescale = TIMEBASE_TIMESCALE_CUSTOM enum value )   */
                                        // it basically allows to set a specific target frequency which does not fall in common use cases
                                        // such as 1000Hz, 1Hz, 1000000Hz etc.
    };
} timebase_config_t;

/**
 * @brief Computes selected timer initialisation parameters without initialising the underlying timer.
 * @param[in]   id            : index of the targeted timebase instance
 * @param[out]  prescaler_val : computed numeric prescaler value for the selected timer driver
 * @param[out]  ocr_value     : Output Compare value used to trigger an interrupt and load the accumulator with it
 * @param[out]  accumulator   : computed software accumulator value
 * @return
 *          TIMEBASE_ERROR_OK                       :   operation succeeded
 *          TIMEBASE_ERROR_INVALID_INDEX            :   given module id is out of bounds
 *          TIMEBASE_ERROR_NULL_POINTER             :   one or more output pointers are NULL
 *          TIMEBASE_ERROR_TIMER_ERROR              :   underlying timer parameter computation failed
 *          TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE   :   targeted timer type does not exist
 *          TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE    :   timescale is not relevant to timebase module
*/
timebase_error_t timebase_compute_timer_parameters(const uint8_t id, uint16_t * const prescaler_val, uint16_t * const ocr_value, uint16_t * const accumulator);

/**
 * @brief Initialises the targeted timebase and configures its underlying timer without starting it.
 * Note: the application must call the matching timer_*_start() after a successful initialisation to start tick generation.
 * Note: validation errors before timer setup preserve the previous instance; setup failures leave it uninitialised.
 * Note: after a setup failure, the application must stop or reconfigure the underlying timer directly before retrying.
 * @param[in] id     :  index of timebase module to be initialised
 * @return
 *          TIMEBASE_ERROR_OK                   :   operation succeeded
 *          TIMEBASE_ERROR_INVALID_INDEX        :   given module id is out of bounds
 *          TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE : targeted timescale is not supported
 *          TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE : targeted timer type does not exist
 *          TIMEBASE_ERROR_TIMER_UNINITIALISED  :   underlying timer is not initialised
 *          TIMEBASE_ERROR_TIMER_ERROR          :   underlying timer setup failed
*/
timebase_error_t timebase_init(const uint8_t id);


/**
 * @brief Checks whether selected timebase instance has been initialised or not
 * @param[in]   id          :   selected timebase instance index
 * @param[out]  initialised :   probes for initialisation
 * @return
 *          TIMEBASE_ERROR_OK               :   operation succeeded
 *          TIMEBASE_ERROR_NULL_POINTER     :   given parameter is uninitialised
 *          TIMEBASE_ERROR_INVALID_INDEX    :   given module id is out of bounds
*/
timebase_error_t timebase_is_initialised(const uint8_t id, bool * const initialised);

/**
 * @brief Deinitialises the targeted timebase, disables its compare A interrupt and stops the underlying timer without deinitialising it.
 * Note: if stopping fails after the interrupt was disabled, the module remains initialised so deinit can be retried.
 * @param[in] id    :   targeted timebase module index
 * @return
 *          TIMEBASE_ERROR_OK                   :   operation succeeded
 *          TIMEBASE_ERROR_INVALID_INDEX        :   given module id is out of bounds
 *          TIMEBASE_ERROR_UNINITIALISED        :   cannot deinit a module which has not been initialised yet
 *          TIMEBASE_ERROR_UNSUPPORTED_TIMER_TYPE : targeted timer type does not exist
 *          TIMEBASE_ERROR_TIMER_ERROR          :   disabling the interrupt or stopping the underlying timer failed
*/
timebase_error_t timebase_deinit(const uint8_t id);

/**
 * @brief Reads the current tick from underlying timer/accumulator
 * @param[in]   id      : index of targeted timebase module
 * @param[out]  tick    : output tick read from underlying timer/accumulator
 * @return
 *          TIMEBASE_ERROR_OK               :   operation succeeded
 *          TIMEBASE_ERROR_NULL_POINTER     :   given parameter is uninitialised
 *          TIMEBASE_ERROR_INVALID_INDEX    :   given module id is out of bounds
 *          TIMEBASE_ERROR_UNINITIALISED    :   selected module has not been initialised (meaning underlying timer is not configured)
*/
timebase_error_t timebase_get_tick(const uint8_t id, uint16_t * const tick);

/**
 * @brief Computes a duration using two reference ticks, assuming the interval is shorter than 65536 ticks.
 * Note: two 16-bit snapshots cannot distinguish multiple wraps; longer intervals produce an ambiguous duration.
 * @param[in]  reference : input reference tick (used as a 'start' time)
 * @param[in]  new_tick  : tick to be compared against the reference
 * @param[out] duration  : calculated duration
 * @return
 *          TIMEBASE_ERROR_OK               :   operation succeeded
 *          TIMEBASE_ERROR_NULL_POINTER     :   given parameter is uninitialised
*/
timebase_error_t timebase_get_duration(uint16_t const * const reference, uint16_t const * const new_tick, uint16_t * const duration);

/**
 * @brief Computes the duration between a reference tick and now, assuming the interval is shorter than 65536 ticks.
 * Note: two 16-bit snapshots cannot distinguish multiple wraps; longer intervals produce an ambiguous duration.
 * @param[in]  id          : index of targeted timebase module
 * @param[in]  reference   : input reference tick (used as a 'start' time)
 * @param[out] duration    : calculated duration
 * @return
 *          TIMEBASE_ERROR_OK               :   operation succeeded
 *          TIMEBASE_ERROR_NULL_POINTER     :   given parameter is uninitialised
 *          TIMEBASE_ERROR_INVALID_INDEX    :   given module id is out of bounds
 *          TIMEBASE_ERROR_UNINITIALISED    :   selected module has not been initialised (meaning underlying timer is not configured)
*/
timebase_error_t timebase_get_duration_now(const uint8_t id, uint16_t const * const reference, uint16_t * const duration);

/**
 * @brief Handles time increment from the timer ISR when the targeted timebase is initialised.
 * Note: invalid ids and uninitialised instances are ignored.
 * @param[in]  id : index of targeted timebase module
*/
void timebase_interrupt_callback(const uint8_t id);

/**
 * @brief Computes a time period (in ticks) for a specific instance of Timebase, using the desired frequency parameter as
 * the main input.
 *
 * @param[in] id         : id of the targeted timebase instance (holds the information about its own timepace)
 * @param[in] frequency  : input absolute frequency to be converted into an amount of ticks from that timebase
 * @param[in] funit      : unit of the input frequency (either Hz or milli-Hz, to support sub-Hz frequencies)
 * @param[out] period    : output period calculated in ticks of this specific timebase instance
 * Note: error precedence is invalid index, NULL pointers, unsupported timescale, then frequency range checks.
 * @return
 *          TIMEBASE_ERROR_OK               :   operation succeeded
 *          TIMEBASE_ERROR_INVALID_INDEX    :   given module id is out of bounds
 *          TIMEBASE_ERROR_NULL_POINTER     :   frequency or period pointer is NULL
 *          TIMEBASE_ERROR_FREQUENCY_TOO_HIGH :   requested frequency produces a period lower than two ticks
 *          TIMEBASE_ERROR_FREQUENCY_TOO_LOW  :   frequency is zero or requested period exceeds 65535 ticks
 *          TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE : targeted timebase instance has no valid timescale
 */
timebase_error_t timebase_compute_period_from_frequency(const uint8_t id, uint32_t const * const frequency, const timebase_frequency_t funit, uint16_t * const period);

/**
 * @brief Computes an output frequency (in the given unit) which matches the given period, expressed in ticks
 * of the targeted timebase instance. This is the reverse operation of @see timebase_compute_period_from_frequency.
 *
 * @param[in] id         : id of the targeted timebase instance (holds the information about its own timepace)
 * @param[in] period     : input period, expressed in ticks of the targeted timebase instance
 * @param[in] funit      : unit of the output frequency (either Hz or milli-Hz, to support sub-Hz frequencies)
 * @param[out] frequency : output frequency which best matches the input period, given the timebase timescale
 * Note: error precedence is invalid index, NULL pointers, zero period, unsupported timescale, then output range checks.
 * @return
 *          TIMEBASE_ERROR_OK                :   operation succeeded
 *          TIMEBASE_ERROR_INVALID_INDEX     :   given module id is out of bounds
 *          TIMEBASE_ERROR_NULL_POINTER      :   period or frequency pointer is NULL
 *          TIMEBASE_ERROR_FREQUENCY_TOO_HIGH :  input period is zero or computed frequency exceeds 32 bits
 *          TIMEBASE_ERROR_FREQUENCY_TOO_LOW  :  computed frequency rounds to zero
 *          TIMEBASE_ERROR_UNSUPPORTED_TIMESCALE : targeted timebase instance has no valid timescale
 */
timebase_error_t timebase_compute_frequency_from_period(const uint8_t id, const uint16_t * const period, const timebase_frequency_t funit, uint32_t * const frequency);

/**
 * @brief Encodes the static configuration used by this module
 * Each slot of this array codes for a single timebase instance, based on a single individual hardware timer
 */
extern timebase_config_t timebase_static_config[TIMEBASE_MAX_MODULES];

#ifdef __cplusplus
}
#endif

#endif /* TIMEBASE_HEADER */