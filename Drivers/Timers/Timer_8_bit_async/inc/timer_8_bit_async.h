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
    Description : The Avr Async Core provides a complete Hardware Abstraction
Layer (HAL), in pure C, supporting cooperative multitasking patterns.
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

#ifndef TIMER_8_BIT_ASYNC_HEADER
#define TIMER_8_BIT_ASYNC_HEADER

#include <stdint.h>

#include "config.h"
#include "timer_8_bit_async_reg.h"
#include "timer_generic.h"

#ifdef __cplusplus
extern "C" {
#endif

/* #########################################################################################
   ################################## Timer handle types
   ###################################
   #########################################################################################
 */

// clang-format off
/**
 * @brief handle for 8 bits timers with asynchronous functionalities
 */
typedef struct {
  volatile uint8_t* TCCRA;    /**< Timer/Counter control register A  */
  volatile uint8_t* TCCRB;    /**< Timer/Counter control register B  */
  volatile uint8_t* TCNT;     /**< Timer/Counter main register       */
  volatile uint8_t* OCRA;     /**< Output compare control register A */
  volatile uint8_t* OCRB;     /**< Output compare control register B */
  volatile uint8_t* TIMSK;    /**< Timer interrupt mask register     */
  volatile uint8_t* TIFR;     /**< Timer interrupt flags register    */
  volatile uint8_t* ASSR_REG; /**< Asynchronous status register      */
  volatile uint8_t* GTCCR_REG; /**< General timer/counter control register (async prescaler reset
                                   via PSRASY). Optional : may be left NULL. Named GTCCR_REG to
                                   avoid clashing with the GTCCR macro from <avr/io.h> */
} timer_8_bit_async_handle_t;
// clang-format on

/* #########################################################################################
   ############################## Timer configuration types
   ################################
   #########################################################################################
 */

typedef struct {
  uint8_t counter;  /**< Main Counter value used to start the timer */
  uint8_t ocra_val; /**< Value to be set inside OCRA register to control PWM for
                       instance       */
  uint8_t ocrb_val; /**< Value to be set inside OCRB register to control PWM for
                       instance       */
  timer_8_bit_async_compare_output_mode_t
      comp_match_a; /**< Equivalent to TCCRnA COMnA0 and COMnA1 bits */
  timer_8_bit_async_compare_output_mode_t
      comp_match_b; /**< Equivalent to TCCRnA COMnB0 and COMnB1 bits */
  timer_8_bit_async_waveform_generation_t
      waveform_mode; /**< Selects the right waveform mode and dispatch it to the
                        right registers */
  timer_8_bit_async_prescaler_selection_t
      prescaler; /**< Selects the right prescaler to be fed in the timer */
  timer_8_bit_async_clock_source_t
      clock_source; /**< Selects the clock source used to feed */
} timer_8_bit_async_timing_config_t;

/**
 * Generic structure to handle 8-bit atmel timers (might need additional
 * tweaking for special timers such as async-capable ones)
 */
typedef struct {
  timer_8_bit_async_timing_config_t
      timing_config; /**< Handles basic timing configuration for 8 bit timers */
  timer_8_bit_async_interrupt_config_t
      interrupt_config; /**< Handles interrupt configuraitons for 8 bit timers
                         */
  timer_8_bit_async_force_compare_config_t
      force_compare; /**< Handles force compare flags on output A and B, generic
                        configuration among timers  */
} timer_8_bit_async_config_t;

/* ##############################################################################################################
   ################################ Timer API definition - types manipulators
   ###################################
   ##############################################################################################################
 */

/* ################################ Global configuration
 * ############################### */

/**
 * @brief returns a default configuration for 8 bit timer
 * @param[in]   config  : container object which will receive internal device
 * configuration
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given config parameter points to NULL
 */
timer_error_t timer_8_bit_async_get_default_config(
    timer_8_bit_async_config_t* config);

/* ################################ Force compare flags configuration
 * ############################### */
/**
 * @brief sets the given force compare configuration object to targeted timer
 * @param[in]   id                  : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   force_comp_config   : container which holds the force compare
 * configuration
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given force_comp_config parameter points
 * to NULL
 */
timer_error_t timer_8_bit_async_set_force_compare_config(
    uint8_t id,
    timer_8_bit_async_force_compare_config_t* const force_comp_config);

/**
 * @brief gets force compare configuration object from timer internal
 * configuration
 * @param[in]   id                  : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   force_comp_config   : force compare configuration container
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given it_config parameter points to NULL
 */
timer_error_t timer_8_bit_async_get_force_compare_config(
    uint8_t id, timer_8_bit_async_force_compare_config_t* force_comp_config);

/* ################################ Interrupts configuration
 * ############################### */

/**
 * @brief sets the given interrupt flags configuration object to targeted timer
 * @param[in]   id          : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   it_config   : container which holds the interrupt configuration
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given it_config parameter points to NULL
 */
timer_error_t timer_8_bit_async_set_interrupt_config(
    uint8_t id, timer_8_bit_async_interrupt_config_t* const it_config);

/**
 * @brief reads the actual interrupt configuration from internal memory and
 * returns a copy of it
 * @param[in]   id          : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   it_config   : container which holds the interrupt configuration
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given it_config parameter points to NULL
 */
timer_error_t timer_8_bit_async_get_interrupt_config(
    uint8_t id, timer_8_bit_async_interrupt_config_t* it_config);

#ifdef UNIT_TESTING
/**
 * @brief reads the actual interrupt flags from internal memory and returns a
 * copy of it
 * @param[in]   id       : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   it_flags : container which holds the interrupt configuration
 * Note : this function reuses the interrupt configuration structure as it is
 * only relevant for debugging purposes and both interrupt enable flags and
 * raised interrupt flags share the same register layout
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given it_config parameter points to NULL
 */
timer_error_t timer_8_bit_async_get_interrupt_flags(
    uint8_t id, timer_8_bit_async_interrupt_config_t* it_flags);

/**
 * @brief Resets internal configuration of timer 8 bit async driver
 */
void timer_8_bit_async_clear_init_states(void);
#endif

/* ################################ Prescaler configuration
 * ############################### */

/**
 * @brief sets the targeted timer prescaler
 * @param[in]   id          : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   prescaler   : prescaler value to be set
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_set_prescaler(
    uint8_t id, const timer_8_bit_async_prescaler_selection_t prescaler);

/**
 * @brief reads targeted timer prescaler from internal configuration
 * @param[in]   id          : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   prescaler   : output value for prescaler
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given prescaler parameter points to NULL
 */
timer_error_t timer_8_bit_async_get_prescaler(
    uint8_t id, timer_8_bit_async_prescaler_selection_t* prescaler);

/* ################################ Compare output match configuration
 * ############################### */
/**
 * @brief sets the targeted timer compare output mode for A channel
 * @param[in]   id      : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   compA   : prescaler value to be set
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_set_compare_match_A(
    uint8_t id, const timer_8_bit_async_compare_output_mode_t compA);

/**
 * @brief reads targeted timer output compare configuration for channel A from
 * internal configuration
 * @param[in]   id      : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   compA   : output value for channel A output compare setting
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given compA parameter points to NULL
 */
timer_error_t timer_8_bit_async_get_compare_match_A(
    uint8_t id, timer_8_bit_async_compare_output_mode_t* compA);

/**
 * @brief sets the targeted timer compare output mode for B channel
 * @param[in]   id      : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   compB   : prescaler value to be set
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_set_compare_match_B(
    uint8_t id, timer_8_bit_async_compare_output_mode_t compB);

/**
 * @brief reads targeted timer output compare configuration for channel B from
 * internal configuration
 * @param[in]   id      : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   compB   : output value for channel A output compare setting
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given compB parameter points to NULL
 */
timer_error_t timer_8_bit_async_get_compare_match_B(
    uint8_t id, timer_8_bit_async_compare_output_mode_t* compB);

/* ################################ Waveform & timing configuration
 * ############################### */
/**
 * @brief sets the targeted timer waveform generation mode
 * @param[in]   id       : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   waveform : waveform generation mode input setting
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_set_waveform_generation(
    uint8_t id, const timer_8_bit_async_waveform_generation_t waveform);

/**
 * @brief reads targeted timer output compare configuration for channel B from
 * internal configuration
 * @param[in]   id       : targeted timer id (used to fetch internal
 * configuration based on ids)
 * @param[in]   waveform : waveform generation mode setting
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given waveform parameter points to NULL
 */
timer_error_t timer_8_bit_async_get_waveform_generation(
    uint8_t id, timer_8_bit_async_waveform_generation_t* const waveform);

/**
 * @brief sets the targeted timer Output Compare A register value
 * @param[in]   id    : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @param[in]   ocra  : actual OCRA value to be set
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_set_ocra_register_value(uint8_t id,
                                                        uint8_t ocra);

/**
 * @brief fetches given timer Output Compare A register value
 * @param[in]   id    : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @param[in]   ocra  : pointer to ocra value
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_get_ocra_register_value(uint8_t id,
                                                        uint8_t* ocra);

/**
 * @brief sets the targeted timer Output Compare B register value
 * @param[in]   id    : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @param[in]   ocrb  : actual OCRB value to be set
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_set_ocrb_register_value(uint8_t id,
                                                        uint8_t ocrb);

/**
 * @brief fetches the targeted timer Output Compare B register value
 * @param[in]   id    : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @param[in]   ocrb  : actual OCRB value to be fetched
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_get_ocrb_register_value(uint8_t id,
                                                        uint8_t* ocrb);

/* ################################ Counter register configuration
 * ############################### */

/**
 * @brief sets the targeted timer internal main counter
 * @param[in]   id    : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @param[in]   ticks : actual counter value to be set
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_set_counter_value(uint8_t id,
                                                  const uint8_t ticks);

/**
 * @brief gets the targeted timer internal main counter from internal registers
 * @param[in]   id    : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @param[in]   ticks : actual counter value from internal registers
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 */
timer_error_t timer_8_bit_async_get_counter_value(uint8_t id, uint8_t* ticks);

/* ##############################################################################################################
   ################################ Timer API definition - timer manipulators
   ###################################
   ##############################################################################################################
 */

/**
 * @brief simply checks whether selected timer is initialised or not
 * @param[in]  id             : selected timer registered id
 * @param[in]  initialised    : tells whether targeted timer is initialised or
 * not
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given pointer points to null
 */
timer_error_t timer_8_bit_async_is_initialised(const uint8_t id,
                                               bool* const initialised);

/**
 * @brief initialises targeted timer with the given configuration. Timer does
 * not start yet, but will be fully configured.
 * @param[in]   id     : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @param[in]   config : container holding timer configuration to be written
 * into its registers
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_HANDLE    :   targeted timer's handle is still NULL
 * (unitialised). Operation failed
 */
timer_error_t timer_8_bit_async_init(uint8_t id,
                                     timer_8_bit_async_config_t* const config);

/**
 * @brief stops selected timer and reset internal configuration back to default
 * @param[in]   id     : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_HANDLE    :   targeted timer's handle is still NULL
 * (unitialised). Operation failed
 */
timer_error_t timer_8_bit_async_deinit(uint8_t id);

/**
 * @brief Reconfigures the targeted timer with the given configuration. Previous
 * configuration will be overwritten.
 * @param[in]   id     : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @param[in]   config : container holding timer configuration to be written
 * into its registers
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_HANDLE    :   targeted timer's handle is still NULL
 * (unitialised). Operation failed
 */
timer_error_t timer_8_bit_async_reconfigure(
    uint8_t id, timer_8_bit_async_config_t* const config);

/**
 * @brief starts selected timer based on its internal configuration. Basically,
 * this function sets the adequate prescaler to internal registers to start it.
 * @param[in]   id     : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given config parameter points to NULL
 */
timer_error_t timer_8_bit_async_start(uint8_t id);

/**
 * @brief stops selected timer based on its internal configuration. Simply
 * resets prescaler register back to no clock source (to stop it) Note : timer
 * counter main register is not reset and still holds the value it had right
 * before the clock was disconnected
 * @param[in]   id     : targeted timer id (used to fetch internal configuration
 * based on ids)
 * @return
 *      TIMER_ERROR_OK             :   operation succeeded
 *      TIMER_ERROR_UNKNOWN_TIMER  :   given id is out of range
 *      TIMER_ERROR_NULL_POINTER   :   given config parameter points to NULL
 */
timer_error_t timer_8_bit_async_stop(uint8_t id);

/**
 * @brief Computes timing parameters such as prescaler, ocr value and
 * accumulator in order to satisfy the requested target frequency, using CPU
 * main clock frequency as the time constraint.
 *
 * @param[in] clock_freq     : current CPU main clock frequency
 * @param[in] target_freq  : desired output frequency of the timer (assuming ocr
 * is the top value)
 * @param[out] prescaler   : output prescaler parameter
 * @param[out] ocr         : output ocr value
 * @param[out] accumulator : output accumulator value ; used by the timebase
 * module for instance to count events and extend timer's counter capabilities
 * @return
 *      TIMER_ERROR_OK     : operation succeeded
 *      TIMER_ERROR_CONFIG : Something was wrong in the input configuration
 * (probably unachievable frequency parameters)
 */
timer_error_t timer_8_bit_async_compute_matching_parameters(
    const uint32_t* const clock_freq, const uint32_t* const target_freq,
    timer_8_bit_async_prescaler_selection_t* const prescaler,
    uint8_t* const ocra, uint16_t* const accumulator);

/**
 * @brief Computes timing parameters such as prescaler, ocr value and
 * accumulator in order to satisfy the requested target frequency, using CPU
 * main clock frequency as the time constraint.
 *
 * @param[in] clock_freq     : current CPU main clock frequency
 * @param[in] target_freq  : desired output frequency of the timer (assuming ocr
 * is the top value)
 * @param[out] prescaler   : output prescaler parameter
 * @return
 *      TIMER_ERROR_OK     : operation succeeded
 *      TIMER_ERROR_CONFIG : Something was wrong in the input configuration
 * (probably unachievable frequency parameters)
 */
timer_error_t timer_8_bit_async_compute_closest_prescaler(
    const uint32_t* const clock_freq, const uint32_t* const target_freq,
    timer_8_bit_async_prescaler_selection_t* const prescaler);

#define TIMER_8_BIT_ASYNC_MAX_PRESCALER_COUNT (7U)

/**
 * @brief Converts a single prescaler enum to its value-based counterpart.
 * Behaves as a lookup table
 * @param prescaler  : input prescaler
 * @return uint16_t  : returns the translated value (from 1 to 1024)
 */
uint16_t timer_8_bit_async_prescaler_to_value(
    const timer_8_bit_async_prescaler_selection_t prescaler);

/**
 * @brief Translates back a plain prescaler value to its enum counterpart.
 * If no direct equivalent is found, returns the TIMER8BIT_CLK_NO_CLOCK enum
 * value
 * @param input_prescaler  : input prescaler parameter
 * @return enum value
 */
timer_8_bit_async_prescaler_selection_t timer_8_bit_async_prescaler_from_value(
    uint16_t const* const input_prescaler);

/**
 * @brief this handle has to be declared somewhere and initialised appropriately
 */
extern timer_8_bit_async_handle_t
    timer_8_bit_async_static_handle[TIMER_8_BIT_ASYNC_COUNT];

#ifdef __cplusplus
}
#endif

#endif /* TIMER_8_BIT_ASYNC_HEADER */