#ifndef PWM_HEADER
#define PWM_HEADER

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

#include "io.h"
#include "config.h"
#include "timer_generic.h"

#ifndef PWM_MAX_SOFT_INSTANCES
#define PWM_MAX_SOFT_INSTANCES 1U
#warning "PWM_MAX_SOFT_INSTANCES macro not defined in config.h, fallsback to 1U by default"
#endif

#ifndef PWM_MAX_HARD_INSTANCES
#define PWM_MAX_HARD_INSTANCES 1U
#warning "PWM_MAX_HARD_INSTANCES macro not defined in config.h, fallsback to 1U by default"
#endif

#define MHz * 1000000UL
#define kHz * 1000U

#define COUNTER_MAX_VALUE_8_BIT     255U
#define COUNTER_MAX_VALUE_9_BIT     511U
#define COUNTER_MAX_VALUE_10_BIT    1023U
#define COUNTER_MAX_VALUE_16_BIT    65535U

/**
 * @brief PWM module error types used to inform caller how operations performed.
*/
typedef enum
{
    PWM_ERROR_OK = 0,               /**< Operation succeeded, no issues                 */
    PWM_ERROR_CONFIG,               /**< Something is wrong with the configuration      */
    PWM_ERROR_IO_ISSUE,             /**< Error caught when communicating with IO driver */
    PWM_ERROR_TIMER_ISSUE,          /**< Timer drivers encountered some errors          */
    PWM_ERROR_TIMEBASE_ISSUE,       /**< Software timebase has encountered some errors  */
    PWM_ERROR_INDEX_OUT_OF_RANGE,   /**< Given pwm instance index is out of range       */
    PWM_ERROR_NULL_POINTER,         /**< A NULL pointer was given where a valid pointer is required */
} pwm_error_t;

/**
 * @brief Encodes the two kinds of hardware unit (slices?) of avr timers.
 * There are usually two of them, units A and B, using the same counter and master settings, but using different OCRxx values
 */
typedef enum
{
    PWM_HARD_TIMER_UNIT_UNDEFINED,  /**< Default value, no unit selected */
    PWM_HARD_TIMER_UNIT_A,          /**< Hardware timer unit A           */
    PWM_HARD_TIMER_UNIT_B,          /**< Hardware timer unit B           */
} pwm_hard_timer_unit_t;

/**
 * @brief Encodes the two kinds of PWM this driver handles (either software based or hardware based PWMs)
 */
typedef enum
{
    PWM_TYPE_UNKNOWN,  /**< Default configuration for PWM type enum                                                                     */
    PWM_TYPE_SOFTWARE, /**< Software based PWM, software wrapper will be used to toggle discrete IOs                                    */
    PWM_TYPE_HARDWARE  /**< Hardware based PWM, used to get the maximum speed, reliability and accuracy straight from hardware timers   */
} pwm_type_t;

typedef enum
{
    PWM_POLARITY_NORMAL,    /**< PWM signal starts at the HIGH state (output pin is set to VCC when counter reaches TOP) */
    PWM_POLARITY_INVERTED,  /**< PWM signal starts at the LOW state (output pin is set to GND when counter reaches TOP)  */
} pwm_polarity_t;

// ################################################################################################
// ############################ Compile time static configuration #################################
// ################################################################################################

/**
 * @brief Compile-time configuration used to configure this Pwm module.
 * Note that a union is used, so soft and hard configurations occupy the same memory space.
*/
typedef struct
{
    timer_arch_t arch;          /**< Tells which kind of timer is targeted by this PWM instance */
    uint8_t timer_index;              /**< Tells which timer we need to use for this PWM instance     */
    pwm_hard_timer_unit_t unit; /**< Gives the unit kind of this PWM instance                   */
} pwm_hard_static_config_t;

/**
 * @brief Compile-time configuration used to configure this Pwm module.
*/
typedef struct
{
    uint8_t     io_index;           /**< IO index from the Io lookup table @see static io configuration                                                          */
    uint8_t     timebase_index;     /**< Timebase index used to look at the watch                                                                                */
    io_state_t  safe_state;         /**< Safe io state used by the driver when initialising and when stopped to configure the targeted pin to a known safe state */
} pwm_soft_static_config_t;

/**
 * @brief Packs the two kinds of PWM configurations (either software or hardware configs)
 * Note that both configurations are exposed as separate arrays, so software and hardware based
 * PWM instances are addressed using their own index space.
*/
typedef struct
{
    pwm_hard_static_config_t hard[PWM_MAX_HARD_INSTANCES];  /**< Encodes the hardware static configuration */
    pwm_soft_static_config_t soft[PWM_MAX_SOFT_INSTANCES];  /**< Encodes the software static configuration */
} pwm_static_config_t;


// ################################################################################################
// ########################### Software based PWM event generation#################################
// ################################################################################################

typedef void (*pwm_soft_event_callback_t)(void);

/**
 * @brief Describes the various events supported by the software based PWM generation mode
 */
typedef enum
{
    PWM_SOFT_EVENT_RISING_EDGE, /**< Event is generated when PWM signal goes from low state to high state (rising edge)     */
    PWM_SOFT_EVENT_FALLING_EDGE,/**< Event is generated when PWM signal goes from high state to low state (falling edge)    */
    PWM_SOFT_EVENT_RESET,       /**< Event is generated when a single PWM period is achieved (when the PWM resets)          */
    PWM_SOFT_EVENT_TOGGLED,     /**< Event is generated when PWM signal changes states (either Falling/Rising edge), covers the 3 above cases. */
} pwm_soft_event_t;

/**
 * @brief Encodes the various kind of TOP value used by a hardware timer counter to set the resolution (impacts frequency as well)
 * They are essentially used by this PWM driver to configure Timer registers when configuring resolution and frequency.
 * As TOP value varies depending on Timer waveform generation modes,
 * we shall take this into account and update the right register accordingly
 */
typedef enum
{
    PWM_HARD_TIMER_TOP_UNDEFINED,   /**< Default value, no top value selected                                       */
    PWM_HARD_TIMER_TOP_MAX_RES,     /**< Counter will reach max value permitted by WG mode (see datasheet for that) */
    PWM_HARD_TIMER_TOP_OCR,         /**< Counter will go until the OCRx1 value before starting over                 */
    PWM_HARD_TIMER_TOP_ICR,         /**< Counter will go until the ICRx1 value before starting over                 */
} pwm_hard_timer_top_t;

// ################################################################################################
// ################################ PWM signal characterisation ###################################
// ################################################################################################

/**
 * @brief PWM intrinsic properties. Used to describe and characterise a single PWM signal
 */
typedef struct
{
    uint32_t frequency;  /**< Desired frequency of the timer counter     */
    uint8_t duty_cycle;  /**< Desired duty cycle, ranging from 0 to 100  */
    pwm_polarity_t pol;  /**< Desired start polarity on the targeted pin */
} pwm_props_t;

/**
 * @brief Hardware PWM complementary configuration structure
 * Used to produce alternating patterns of PWM for a single Timer unit.
 * Note that it only works with double slope configurations such as :
 *  - TIMER8BIT_WG_PWM_PHASE_CORRECT_XXX             => Timer 8 bit phase correct setting
 *  - TIMER16BIT_WG_PWM_PHASE_CORRECT_XXX            => Timer 16 bit phase correct setting
 *  - TIMER16BIT_WG_PWM_PHASE_AND_FREQ_CORRECT_XXX   => Timer 16 bit phase and frequency correct setting
 *  - TIMER8BIT_ASYNC_WG_PWM_PHASE_CORRECT_XXX       => Timer 8 bit async phase correct setting
 *
 * @details This structure configures the drivers to produce such patterns :
 * time  |start ----------restart------------>
 *       |───┐    ┊    ┌───┊───┐    ┊    ┌───|
 * OCRnA |   └────┊────┘   ┊   └────┊────┘   |   There is a dead time being generated when OCRnA or OCRnB is pulled down, so both lines are down for some time
 *       |    ┌───┊───┐    ┊    ┌───┊───┐    |   before the other is switched on again.
 * OCRnB |────┘   ┊   └────┊────┘   ┊   └────|   Here, OCRnA is approx 40% duty cycle and OCRnB is approx 50%
 *       |        ^        ┊        ^        |
 *                ╵                 ╵
 *      BTM      TOP               TOP      BTM    BTM : timer's counter reached BOTTOM value and starts counting up again (ascending slope)
 *                                                 TOP : timer's counter reached TOP value and starts counting down (descending slope)
 *
 * @note The generated dead time is symmetric : both switching edges of the complementary pattern are shifted by the same amount,
 * because a single OCRnB register drives the whole B unit pattern.
 * Half-bridge designs usually require an asymmetric dead time, mainly because MOSFETs turn off slower than they turn on
 * (gate charge storage), so this driver cannot compensate for such asymmetries on its own.
 */
typedef struct
{
    pwm_props_t properties;     /**< PWM intrinsic properties                                               */
    uint8_t timer_index;        /**< Timer index as registered in pwm config structure                      */
    int8_t dead_time;           /**< Dead time generation feature, ranging from [ -duty_cycle, (100 - duty_cycle) ]
                                     Note : dead time can be negative (we want some overlap).
                                     Dead time is used to generate complementary PWM that do not overlap
                                     It basically provides a time when none of the PWM is turned ON, which is
                                     useful to counteract inductive/capacitive parasitic coupling and gives
                                     enough time for a mosfet to fully turn off, for instance.
                                     Note that the generated dead time is symmetric : both switching edges of
                                     the complementary pattern are shifted by the same amount, so asymmetric
                                     dead times (often needed by half-bridge designs) are not supported     */
} pwm_hard_compl_config_t;

// ################################################################################################
// ####################################### API definition #########################################
// ################################################################################################

/**
 * @brief initialises this pwm driver using the static configuration written in config.c
 * Note : this functions does not take care about initialising other modules it depends on, this
 * should be handled by application software before this function is called.
 * @warning Pwm driver does not alter Timer's hardware configuration, so in order for this driver to work properly,
 * you must ensure Timer drivers are initialised properly with the right settings !
 * This is done like so because it's quite difficult, from the PWM driver's point of view, to know exactly what the user wants.
 * So instead of providing a complete frontend (i.e : another wrapping api) to the Timer's stack, its easier and clearer to rely on proper
 * timer initialisation instead.
 * @note Every hardware instance is processed. Any failure is reported as PWM_ERROR_CONFIG.
 * @return pwm_error_t:
 *      PWM_ERROR_OK      : all hardware instances initialised successfully
 *      PWM_ERROR_CONFIG  : at least one hardware instance is invalid or its timer is not initialised
*/
pwm_error_t pwm_init(void);

/**
 * @brief Processes data for the PWM module, essentially used for software PWM.
 * @note Every started software instance is processed, and the first encountered error is returned.
 * @return pwm_error_t:
 *      PWM_ERROR_OK             : all started instances processed successfully
 *      PWM_ERROR_TIMEBASE_ISSUE : timebase interaction failed
 *      PWM_ERROR_IO_ISSUE       : software PWM pin write failed
*/
pwm_error_t pwm_process(void);

/**
 * @brief Starts a single PWM. A software PWM shall be configured before starting.
 * @note Calling start on an already started software PWM resets its reference tick.
 * @param index : index of targeted PWM instance within configuration structure @see pwm_config.
 * @param type  : states the type of PWM, either software or hardware.
 *                This is needed because configurations are separated in two different configuration arrays
 * @return pwm_error_t:
 *      PWM_ERROR_OK               : operation succeeded
 *      PWM_ERROR_INDEX_OUT_OF_RANGE : given PWM instance index is out of range
 *      PWM_ERROR_CONFIG           : invalid PWM type or hardware architecture, or software PWM has a zero period
 *      PWM_ERROR_IO_ISSUE         : software PWM pin write failed
 *      PWM_ERROR_TIMEBASE_ISSUE   : software timebase interaction failed
 *      PWM_ERROR_TIMER_ISSUE      : hardware timer start failed
*/
pwm_error_t pwm_start(const uint8_t index, const pwm_type_t type);

/**
 * @brief Starts all registered PWMs in a row
 * @note Every single PWM instance is processed, even if some of them fail to start.
 * The first encountered error is then brought back to the caller for diagnosis purposes.
 * @return pwm_error_t:
 *      PWM_ERROR_OK             : all instances started successfully
 *      PWM_ERROR_CONFIG         : invalid PWM type or hardware configuration
 *      PWM_ERROR_IO_ISSUE       : software PWM pin write failed
 *      PWM_ERROR_TIMEBASE_ISSUE : software timebase interaction failed
 *      PWM_ERROR_TIMER_ISSUE    : hardware timer start failed
*/
pwm_error_t pwm_start_all(void);

/**
 * @brief Stops a single PWM and drives a software PWM pin back to its safe state.
 * @param index : index of targeted PWM instance within configuration structure @see pwm_config.
 * @param type  : states the type of PWM, either software or hardware.
 * @return pwm_error_t:
 *      PWM_ERROR_OK               : operation succeeded
 *      PWM_ERROR_INDEX_OUT_OF_RANGE : given PWM instance index is out of range
 *      PWM_ERROR_CONFIG           : invalid PWM type or hardware architecture
 *      PWM_ERROR_IO_ISSUE         : software PWM pin write failed
 *      PWM_ERROR_TIMER_ISSUE      : hardware timer stop failed
*/
pwm_error_t pwm_stop(const uint8_t index, const pwm_type_t type);

/**
 * @brief Stops all registered PWM instances in a row.
 * @note Every single PWM instance is processed, even if some of them fail to stop.
 * The first encountered error is then brought back to the caller for diagnosis purposes.
 * @return pwm_error_t:
 *      PWM_ERROR_OK             : all instances stopped successfully
 *      PWM_ERROR_CONFIG         : invalid PWM type or hardware configuration
 *      PWM_ERROR_IO_ISSUE       : software PWM pin write failed
 *      PWM_ERROR_TIMER_ISSUE    : hardware timer stop failed
*/
pwm_error_t pwm_stop_all(void);

/**
 * @brief Configures a single PWM instance (either software based or hardware based) and tries to achieve given pwm characteristics.
 * @note Depending on the underlying selected hardware timer, some limitations might be encountered such as :
 *  - Dual pwm channel on 8 bit timers are only available with a frequency fixed by the prescaler (TOP value of counter is always 0xFF)
 *    -> duty cycle has a fine control over the full range 0 - 255
 *    -> Output frequency is limit to a few frequencies as per this relation : F_CPU/(prescaler*TOP) ; where TOP = 0xFF
 *       which for a CPU frequency of 16 MHz gives : | prescaler       |   1   |   8  |  64  | 256 | 1024 |
 *                                                   | Frequency (Hz)  | 62500 | 7812 | 976  | 244 |  61  |
 *  - Single pwm channel on 8 bit timers need to sacrifice the unit A in order to get full control over B unit's frequency AND duty cycle alltogether.
 *    -> This is achieve through the use of WG FAST PWM OCRA MAX mode and WG PHASE CORRECT OCRA MAX modes
 * This driver checks the actual values of TCCRxx, looking for WG modes and COMxA/B modes.
 * Those values will then be taken into account in order to configure the timer accordingly, but this function will not configure WG and COM modes for
 * you, this is the responsibility of the Timer initialisation steps.
 *
 * @note This function might not, under some circumstances, achieve the desired output frequency or desired duty cycle, because of underlying hardware timers limitations.
 * The properties parameters is used as an output and will reflect the 'real' achieved PWM characteristics, as per configured in Timer's hardware registers.
 * @warning Reconfiguring a running PWM is not glitch free : timer's registers are not double buffered as a whole, so the currently
 * running period might be truncated or stretched. It is recommended to stop the targeted PWM before reconfiguring it, then start it over.
 * Only the duty cycle can be updated on the fly using @see pwm_hard_update_duty, which is glitch free on 16 bit timers.
 * @note type shall be PWM_TYPE_SOFTWARE or PWM_TYPE_HARDWARE.
 * @note Error precedence is type, index, NULL pointers, then configuration values.
 * @note frequency and clock_freq shall be non-zero, duty_cycle shall not exceed 100, and a software PWM period shall be non-zero.
 * @note Configurations outside achievable ranges return PWM_ERROR_CONFIG instead of programming a truncated value.
 * @param[in]       index        : pwm instance index as per given in config.c file
 * @param[in]       type         : kind of PWM driver used (either software based or hardware based)
 * @param[in]       clock_freq   : current CPU frequency (note that if CPU frequency changes, output PWM will be off as well)
 * @param[in,out]   properties   : [in] : gives the desired output PWM characteristics, [out] : carries the actual frequency and duty cycle as per configured by this function
 * @return pwm_error_t:
 *      PWM_ERROR_OK               : operation succeeded
 *      PWM_ERROR_INDEX_OUT_OF_RANGE : given pwm instance index is out of range
 *      PWM_ERROR_NULL_POINTER     : given properties or clock_freq pointer is NULL
 *      PWM_ERROR_TIMER_ISSUE      : operation did not succeed because of timer drivers errors
 *      PWM_ERROR_CONFIG           : PWM configuration error, driver or dependencies were not configured correctly
 *                                   (software PWM timebase failures are mapped to this code)
*/
pwm_error_t pwm_config_single(const uint8_t index, const pwm_type_t type, pwm_props_t * const properties, const uint32_t * clock_freq);

/**
 * @brief probes actual configuration of a single PWM instance.
 * This function can be used to determine actual pwm frequency and duty cycle, accounting underlying hardware/software limitations.
 * Its functionality is already covered by the @see pwm_config_single function, which returns the actual current properties of a targeted PWM instance,
 * but this one is read-only and does not write into Timer's registers.
 *
 * @note The reported duty cycle gives the amount of time the output signal spends at its starting state within a single period,
 * whereas the reported polarity tells which state the period starts from (either the safe state for software based PWMs,
 * or the state driven by the compare output mode for hardware based ones).
 * Those probed properties can then be fed back to @see pwm_config_single to reproduce the very same configuration.
 * @note type shall be PWM_TYPE_SOFTWARE or PWM_TYPE_HARDWARE.
 * @note Error precedence is type, index, NULL pointers, then configuration values.
 * @note The underlying timer prescaler shall map to a non-zero value.
 * @note Phase-correct probes also require a non-zero TOP value.
 *
 * @param[in]  index        : index of the targeted PWM instance within the configuration structure @see pwm_config
 * @param[in]  type         : kind of PWM driver used (either software based or hardware based)
 * @param[out] properties   : actual properties of the targeted PWM instance, as per currently configured in Timer's registers
 * @param[in]  clock_freq   : current CPU frequency
 * @return pwm_error_t:
 *      PWM_ERROR_OK                   : operation succeeded
 *      PWM_ERROR_INDEX_OUT_OF_RANGE   : given index is out of range
 *      PWM_ERROR_CONFIG               : targeted instance is not configured as a valid PWM
 *      PWM_ERROR_TIMER_ISSUE          : encountered issues when reading underlying timer's registers
 *      PWM_ERROR_TIMEBASE_ISSUE       : encountered issues when interacting with the timebase module (software PWMs)
 *      PWM_ERROR_NULL_POINTER         : given properties or clock_freq pointer is NULL
 */
pwm_error_t pwm_probe_config(const uint8_t index, const pwm_type_t type, pwm_props_t * const properties, const uint32_t * clock_freq);

/**
 * @brief Configures a particular timer to output complementary PWM with dead time generation.
 * It uses the Phase correct and phase and frequency correct modes in order to achieve proper dead time generation
 * and symmetrical PWM output signals.
 * @see pwm_hard_compl_config_t structure for more details.
 * @warning The generated dead time is symmetric : both switching edges of the complementary pattern are equally delayed.
 *          Half-bridge designs usually require an asymmetric dead time to compensate the slower turn-off of MOSFETs
 *          (gate charge storage), which this driver cannot generate on its own.
 * @note frequency and clock_freq shall be non-zero, and duty_cycle shall not exceed 100.
 * @param config        : input configuration structure
 * @param clock_freq      : current CPU frequency, used to calculate timer's configuration parameters
 * @return pwm_error_t:
 *      PWM_ERROR_OK              : operation succeeded
 *      PWM_ERROR_INDEX_OUT_OF_RANGE : given timer index is out of range
 *      PWM_ERROR_CONFIG          : invalid frequency, clock, duty cycle, dead time or timer configuration
 *      PWM_ERROR_TIMER_ISSUE     : operation did not succeed because of timer drivers errors
 */
pwm_error_t pwm_hard_config_complementary(pwm_hard_compl_config_t const * const config, const uint32_t * clock_freq );

/**
 * @brief Updates the duty cycle of a single hardware based PWM instance, without touching its base configuration.
 * This is the only glitch free way of changing the duty cycle of a running PWM, as it only rewrites the OCR register which drives the output pin.
 *
 * @note As per datasheet, 16 bit timers double buffer their OCR registers in PWM modes, so the new duty cycle is seamlessly
 * applied when the counter reaches its TOP value. 8 bit timers do not provide such a buffering mechanism, so the new duty
 * cycle is applied as soon as the register is written, which can glitch the currently running period.
 * @warning This function shall not be used on timers configured for complementary PWM generation, as it would break the dead time pattern.
 * @warning Unit A driven in toggle mode (using the OCRA register as the counter's TOP value) generates a fixed 50% duty cycle,
 * which cannot be updated : this function rejects such configurations.
 *
 * @param[in] index        : index of targeted PWM instance within the configuration structure @see pwm_config.
 * @param[in] duty_cycle   : new duty cycle, ranging from 0 to 100
 * @return pwm_error_t:
 *      PWM_ERROR_OK                    : operation succeeded
 *      PWM_ERROR_INDEX_OUT_OF_RANGE  : given pwm instance index is out of range
 *      PWM_ERROR_CONFIG              : duty cycle is out of range, or underlying timer is not configured as a valid single PWM
 *      PWM_ERROR_TIMER_ISSUE         : encountered issues when reading or writing underlying timer's registers
 */
pwm_error_t pwm_hard_update_duty(const uint8_t index, const uint8_t duty_cycle);

/**
 * @brief Updates the duty cycle of a single hardware based PWM instance using a raw timer compare value.
 * This is the finest grained duty cycle control this driver provides : the given value is written as is into the
 * OCR register which drives the output pin, so it allows to exploit every single counter tick (unlike @see pwm_hard_update_duty,
 * which quantises the duty cycle into 100 steps). This makes it the entry point of choice for duty cycle dithering patterns,
 * where the effective resolution is enhanced by oscillating between two adjacent raw compare values across several periods.
 *
 * @note As per datasheet, 16 bit timers double buffer their OCR registers in PWM modes, so the new compare value is
 * seamlessly applied when the counter reaches its TOP value, never in the middle of a running period.
 * 8 bit timers do not provide such a buffering mechanism, so the new compare value is applied as soon as the register
 * is written, which can glitch the currently running period.
 * @note The given compare value is validated against the counter's TOP value : a compare value above the TOP would
 * drive the output pin to a permanent state, so such requests are rejected.
 * @warning This function shall not be used on timers configured for complementary PWM generation, as it would break the dead time pattern.
 * @warning Unit A driven in toggle mode (using the OCRA register as the counter's TOP value) generates a fixed 50% duty cycle,
 * which cannot be updated : this function rejects such configurations.
 *
 * @param[in] index        : index of targeted PWM instance within the configuration structure @see pwm_config.
 * @param[in] ocr_value    : new raw compare value, which shall not exceed the counter's TOP value
 * @return pwm_error_t:
 *      PWM_ERROR_OK                    : operation succeeded
 *      PWM_ERROR_INDEX_OUT_OF_RANGE  : given pwm instance index is out of range
 *      PWM_ERROR_CONFIG              : compare value is out of the counter's range, or underlying timer is not configured as a valid single PWM
 *      PWM_ERROR_TIMER_ISSUE         : encountered issues when reading or writing underlying timer's registers
 */
pwm_error_t pwm_hard_update_ocr(const uint8_t index, const uint16_t ocr_value);

/**
 * @brief Configures a single event for the targeted software PWM
 *
 * @param[in] index     : index of targeted software PWM as per configured in static configuration (@see pwm_config.soft)
 * @param[in] callback  : callback function which will be called when the event is reached
 * @param[in] when      : on what kind of event the callback should be registered
 * @return pwm_error_t
 *      PWM_ERROR_OK                      : operation succeeded
 *      PWM_ERROR_CONFIG                : input do not make sense (probably and issue with the "when" parameter)
 *      PWM_ERROR_INDEX_OUT_OF_RANGE    : targeted index is out of range
 */
pwm_error_t pwm_soft_register_event(const uint8_t index, const pwm_soft_event_callback_t callback, const pwm_soft_event_t when);

/**
 * @brief Pops a single event from a software pwm instance
 *
 * @param index : index of targeted software PWM as per configured in static configuration (@see pwm_config.soft)
 * @param when  : what kind of event should be cleared
 * @return pwm_error_t
 *      PWM_ERROR_OK                      : operation succeeded
 *      PWM_ERROR_INDEX_OUT_OF_RANGE    : targeted index is out of range
 *      PWM_ERROR_CONFIG                : input do not make sense (probably and issue with the "when" parameter)
 */
pwm_error_t pwm_soft_remove_event(const uint8_t index, const pwm_soft_event_t when);

/**
 * @brief Removes all events at once for a single software PWM instance
 *
 * @param index
 * @return pwm_error_t
 *      PWM_ERROR_OK                      : operation succeeded
 *      PWM_ERROR_INDEX_OUT_OF_RANGE    : targeted index is out of range
 */
pwm_error_t pwm_soft_clear_all_events(const uint8_t index);

#ifdef UNIT_TESTING
/** @brief Resets the internal software PWM state for host-side tests. */
void pwm_soft_reset_state_for_tests(void);
#endif

// Static configuration for both software based and hardware based pwms
extern pwm_static_config_t pwm_config; /** Static compile-time configuration used by this driver (needs to be implemented in config.c)*/


#ifdef __cplusplus
}
#endif

#endif /* PWM_HEADER */