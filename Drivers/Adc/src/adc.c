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

#include "adc.h"
#include "adc_reg.h"
#include "adc_stack.h"

#include <string.h>
#include <stdbool.h>

#ifdef UNIT_TESTING
    /* Host tests are single-threaded and do not simulate interrupt exclusion. */
    #define ADC_ATOMIC_BLOCK(...)
    #define ADC_ATOMIC_RESTORESTATE 0U
#else
    #include <util/atomic.h>
    #define ADC_ATOMIC_BLOCK ATOMIC_BLOCK
    #define ADC_ATOMIC_RESTORESTATE ATOMIC_RESTORESTATE
#endif

/* 10 bits adc, full range */
#define ADC_MAX_VALUE       1024U
#define ADC_1V1_MILLIVOLT   1100U


/* Holds the current configuration of the ADC module.
 * Main-context updates are serialised against the ADC ISR by short atomic
 * sections; the ISR runs with global interrupts disabled by vector entry.
 */
static struct
{
    adc_config_hal_t base_config;
    volatile bool is_initialised;
} internal_configuration = {.base_config = {0},
                            .is_initialised = false};

/* In interrupt mode, main-context stack mutations are serialised against the
 * ISR. Polling mode has a single main-context writer. */
static volatile adc_stack_t registered_channels;

static inline bool is_handle_initialised(const adc_handle_t * const handle)
{
    return (NULL != handle)
        && (NULL != handle->mux_reg)
        && (NULL != handle->adcsra_reg)
        && (NULL != handle->adcsrb_reg)
        && (NULL != handle->readings.adclow_reg)
        && (NULL != handle->readings.adchigh_reg);
}

static inline uint16_t retrieve_result_from_registers(void);
static inline bool extract_data_from_adc_regs(void);
static inline bool process_helper_extract_data_from_adc_regs(void);
static inline adc_error_t process_helper_update_conversion(void);
static inline void clear_conversion_interrupt_flag(void);
static inline adc_error_t check_initialisation(void);

static inline uint16_t retrieve_result_from_registers(void)
{
    uint8_t low = *internal_configuration.base_config.handle.readings.adclow_reg;
    uint8_t high = *internal_configuration.base_config.handle.readings.adchigh_reg;
    uint16_t result = 0U;
    if (ADC_LEFT_ALIGNED_RESULT == internal_configuration.base_config.alignment)
    {
        result = ((uint16_t)high << 2U) | ((uint16_t)low >> 6U);
    }
    else
    {
        result = (uint16_t)low | ((uint16_t)(high & 0x03U) << 8U);
    }
    return result;
}

static inline adc_error_t set_mux_register(volatile adc_channel_pair_t * const pair)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (NULL == pair)
    {
        ret = ADC_ERROR_NULL_POINTER;
    }
    else
    {
        *internal_configuration.base_config.handle.mux_reg =  (*internal_configuration.base_config.handle.mux_reg & ~MUX_MSK) | pair->channel;
    }
    return ret;
}

/* The caller excludes the ADC ISR or runs in single-writer polling mode. */
static inline adc_stack_error_t select_current_channel(void)
{
    volatile adc_channel_pair_t * pair = NULL;
    adc_stack_error_t ret = adc_stack_get_current(&registered_channels, &pair);
    if (ADC_STACK_ERROR_OK == ret)
    {
        (void)set_mux_register(pair);
    }
    return ret;
}

adc_error_t adc_config_hal_copy(adc_config_hal_t * const dest, const adc_config_hal_t * const src)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (NULL == dest || NULL == src)
    {
        ret = ADC_ERROR_NULL_POINTER;
    }
    else
    {
        memcpy(dest,src,sizeof(adc_config_hal_t));
    }
    return ret;
}

adc_error_t adc_config_hal_reset(adc_config_hal_t * config)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (NULL == config)
    {
        ret = ADC_ERROR_NULL_POINTER;
    }
    else
    {
        adc_config_hal_get_default(config);
    }
    return ret;
}

adc_error_t adc_config_hal_get_default(adc_config_hal_t * config)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (NULL == config)
    {
        ret = ADC_ERROR_NULL_POINTER;
    }
    else
    {
        config->supply_voltage_mv = 0;
        config->prescaler = ADC_PRESCALER_DEFAULT_2;
        config->ref = ADC_VOLTAGE_REF_INTERNAL_1V1;
        config->alignment = ADC_RIGT_ALIGNED_RESULT;
        config->trigger_sources = ADC_TRIGGER_FREE_RUNNING;
        config->running_mode = ADC_RUNNING_MODE_SINGLE_SHOT;
        config->using_interrupt = false;
        adc_handle_reset(&config->handle);
    }
    return ret;
}


adc_error_t adc_handle_copy(adc_handle_t * const dest, const adc_handle_t * const src)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (NULL == dest || NULL == src)
    {
        ret = ADC_ERROR_NULL_POINTER;
    }
    else
    {
        memcpy(dest,src,sizeof(adc_handle_t));
    }
    return ret;
}

adc_error_t adc_handle_reset(adc_handle_t * const handle)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (NULL == handle)
    {
        ret = ADC_ERROR_NULL_POINTER;
    }
    else
    {
        handle->mux_reg = NULL;
        handle->adcsra_reg = NULL;
        handle->adcsrb_reg = NULL;
        handle->readings.adchigh_reg = NULL ;
        handle->readings.adclow_reg = NULL ;
    }
    return ret;
}

adc_error_t adc_base_init(adc_config_hal_t * const config)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (NULL == config)
    {
        ret = ADC_ERROR_NULL_POINTER;
    }
    else if (!is_handle_initialised(&config->handle))
    {
        ret = ADC_ERROR_NULL_HANDLE;
    }
    else
    {
        adc_handle_t * handle = &internal_configuration.base_config.handle;

        /* Critical: disable the previous ADC and clear its pending interrupt
         * before replacing the shared handle. The ISR must not dereference a
         * partially replaced handle during reinitialisation. */
        ADC_ATOMIC_BLOCK(ADC_ATOMIC_RESTORESTATE)
        {
            if (internal_configuration.is_initialised && (NULL != handle->adcsra_reg))
            {
                *handle->adcsra_reg &= ~(ADIE_MSK | ADEN_MSK | ADSC_MSK);
                clear_conversion_interrupt_flag();
            }
            internal_configuration.is_initialised = false;
        }

        /* The ISR gate is false and any previous ADC interrupt is disabled.
         * Rebuild shared state in main context; the new handle is cleared
         * below before it is published. */
        adc_stack_reset(&registered_channels);
        /* First, copy configuration data to the internal cache */
        adc_config_hal_copy(&(internal_configuration.base_config), config);
        handle = &internal_configuration.base_config.handle;
        *handle->adcsra_reg &= ~(ADIE_MSK | ADEN_MSK | ADSC_MSK);
        clear_conversion_interrupt_flag();
        *handle->mux_reg = (*handle->mux_reg & ~REF_MSK) | (config->ref << REFS0);            /* set reference voltage */
        *handle->mux_reg = (*handle->mux_reg & ~ADLAR_MSK) | (config->alignment << ADLAR);    /* set result adjustment */
        *handle->adcsra_reg = (*handle->adcsra_reg & ~ADPS_MSK) | (config->prescaler);        /* set precaler */
        *handle->adcsrb_reg = (*handle->adcsrb_reg & ~ADTS_MSK) | (config->trigger_sources & ADTS_MSK);
        if (internal_configuration.base_config.using_interrupt)
        {
            *handle->adcsra_reg |= (1 << ADIE);
        }
        if (ADC_RUNNING_MODE_SINGLE_SHOT == config->running_mode)
        {
            *handle->adcsra_reg &= ~(1 << ADATE);
        }
        else
        {
            *handle->adcsra_reg |= 1 << ADATE;
        }

        /* Critical publication: keep the configuration writes ordered before
         * the flag store and prevent the ISR from observing a partial config.
         * ADEN remains cleared until adc_start(). */
        ADC_ATOMIC_BLOCK(ADC_ATOMIC_RESTORESTATE)
        {
            internal_configuration.is_initialised = true;
        }
    }
    return ret;
}

adc_error_t adc_base_deinit(void)
{
    adc_error_t ret = check_initialisation();
    if (ADC_ERROR_OK == ret)
    {
        adc_handle_t * handle = &internal_configuration.base_config.handle;

        /* Critical: disable the ADC interrupt and conversion, clear ADIF and
         * lower the ISR gate before releasing the shared handle and stack. */
        ADC_ATOMIC_BLOCK(ADC_ATOMIC_RESTORESTATE)
        {
            if (NULL != handle->adcsra_reg)
            {
                *handle->adcsra_reg &= ~(ADIE_MSK | ADEN_MSK | ADSC_MSK);
                clear_conversion_interrupt_flag();
            }
            internal_configuration.is_initialised = false;
        }

        /* The ISR now exits at its initialisation guard. Release the hardware
         * registers and shared state without excluding unrelated interrupts. */
        if (is_handle_initialised(handle))
        {
            /* reset configured channels */
            *(handle->mux_reg) = 0;
            *(handle->adcsra_reg) = 0;
            *(handle->adcsrb_reg) = 0;
            *(handle->readings.adchigh_reg) = 0;
            *(handle->readings.adclow_reg) = 0;
        }
        adc_stack_reset(&registered_channels);
        adc_config_hal_reset(&internal_configuration.base_config);
    }
    return ret;
}


static inline adc_error_t check_initialisation(void)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (!internal_configuration.is_initialised)
    {
        ret = ADC_ERROR_NOT_INITIALISED;
    }
    else if (!is_handle_initialised(&internal_configuration.base_config.handle))
    {
        ret = ADC_ERROR_NULL_HANDLE;
    }
    return ret;
}

adc_error_t adc_start(void)
{
    adc_error_t ret = check_initialisation();
    if (ADC_ERROR_OK == ret)
    {
        /* Critical: keep the ISR from changing the scan index between channel
         * selection and ADSC, preserving ADMUX == current pair channel. */
        ADC_ATOMIC_BLOCK(ADC_ATOMIC_RESTORESTATE)
        {
            volatile uint8_t * reg = internal_configuration.base_config.handle.adcsra_reg;
            if (ADC_STACK_ERROR_OK == select_current_channel())
            {
                /* Select the channel before enabling and starting the ADC. */
                *reg |= (1 << ADEN) | (1 << ADSC);
            }
            else
            {
                ret = ADC_ERROR_CONFIG;
            }
        }
    }

    return ret;
}

adc_error_t adc_stop(void)
{
    adc_error_t ret = check_initialisation();
    if (ADC_ERROR_OK == ret)
    {
        /* Critical: make the peripheral stop and interrupt disable indivisible
         * so the ISR cannot extract a result or set ADSC again after stop.
         * Clearing ADIF here also prevents a pending ISR after stop returns. */
        ADC_ATOMIC_BLOCK(ADC_ATOMIC_RESTORESTATE)
        {
            volatile uint8_t * reg = internal_configuration.base_config.handle.adcsra_reg;
            /* Disable the ADC peripheral */
            *reg &= ~((1 << ADEN) | (1 << ADSC));
            /* Disable ADC interrupt mode */
            *reg &= ~(1 << ADIE);
            /* Stopping discards any pending conversion notification. */
            clear_conversion_interrupt_flag();
        }
    }

    return ret;
}

adc_error_t adc_register_channel(const adc_mux_t channel)
{
    adc_error_t ret = ADC_ERROR_OK;
    /* Critical: publish count and the new channel together. Otherwise the ISR
     * could advance the index onto an entry whose channel is not yet written. */
    ADC_ATOMIC_BLOCK(ADC_ATOMIC_RESTORESTATE)
    {
        adc_stack_error_t err = adc_stack_register_channel(&registered_channels, channel);
        if (ADC_STACK_ERROR_OK != err)
        {
            ret = ADC_ERROR_CONFIG;
        }
    }
    return ret;
}

adc_error_t adc_unregister_channel(const adc_mux_t channel)
{
    adc_error_t ret = ADC_ERROR_OK;
    /* Critical: the current-channel check, stack compaction, count/index repair
     * and mux realignment are one transaction. An ISR between these steps could
     * scan a shifted entry or observe inconsistent count/index/ADMUX state. */
    ADC_ATOMIC_BLOCK(ADC_ATOMIC_RESTORESTATE)
    {
        volatile adc_channel_pair_t * current_pair = NULL;
        adc_stack_error_t current_error = adc_stack_get_current(&registered_channels, &current_pair);
        bool removing_current = (ADC_STACK_ERROR_OK == current_error)
                             && (current_pair->channel == channel);
        bool can_access_registers = internal_configuration.is_initialised
                                 && is_handle_initialised(&internal_configuration.base_config.handle);
        if (removing_current && can_access_registers
            && (0 != (*internal_configuration.base_config.handle.adcsra_reg & ADEN_MSK)))
        {
            /* Stop before removing the channel used by an ongoing conversion. */
            ret = ADC_ERROR_CONFIG;
        }
        else
        {
            adc_stack_error_t err = adc_stack_unregister_channel(&registered_channels, channel);
            if (ADC_STACK_ERROR_OK != err)
            {
                ret = ADC_ERROR_CONFIG;
            }
            else if (removing_current && can_access_registers && (0U < registered_channels.count))
            {
                /* Realign the idle mux with the repaired scan index. */
                (void)select_current_channel();
            }
        }
    }
    return ret;
}

adc_error_t adc_read_raw(const adc_mux_t channel, adc_result_t * const result)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (NULL == result)
    {
        ret = ADC_ERROR_NULL_POINTER;
    }
    else
    {
        volatile adc_channel_pair_t * pair = NULL;
        /* The ISR writes only result and index, never count or channel entries.
         * Other stack writers are main-context and cannot run concurrently with
         * this lookup, so the search stays outside the critical section. */
        adc_stack_error_t find_error = adc_stack_find_channel(&registered_channels, channel, &pair);
        if (ADC_STACK_ERROR_OK == find_error)
        {
            if (internal_configuration.base_config.using_interrupt)
            {
                /* Critical: the ADC ISR writes pair->result as two bytes on AVR.
                 * Protect only this 16-bit copy against a torn read. */
                ADC_ATOMIC_BLOCK(ADC_ATOMIC_RESTORESTATE)
                {
                    *result = pair->result;
                }
            }
            else
            {
                /* Polling mode has one main-context writer: adc_process(). */
                *result = pair->result;
            }
        }
        else
        {
            ret = ADC_ERROR_CHANNEL_NOT_FOUND;
        }
    }
    return ret;
}

static inline bool conversion_is_finished(void)
{
    return (0 != (*internal_configuration.base_config.handle.adcsra_reg & ADIF_MSK));
}

static inline void clear_conversion_interrupt_flag(void)
{
    volatile uint8_t * reg = internal_configuration.base_config.handle.adcsra_reg;
    #ifdef UNIT_TESTING
        /* Flat host registers model the W1C clear by clearing the bit directly. */
        *reg &= ~ADIF_MSK;
    #else
        /* ADIF is write-1-to-clear on target. */
        *reg |= ADIF_MSK;
    #endif
}

/* The caller excludes the ADC ISR or runs in single-writer polling mode. */
static inline bool extract_data_from_adc_regs(void)
{
    volatile adc_channel_pair_t * pair = NULL;
    adc_stack_error_t stack_error = adc_stack_get_current(&registered_channels, &pair);
    bool extracted = false;
    if (ADC_STACK_ERROR_OK == stack_error)
    {
        uint16_t result = retrieve_result_from_registers();
        pair->result = result;
        extracted = true;

        stack_error = adc_stack_get_next(&registered_channels, &pair);
        if (ADC_STACK_ERROR_OK == stack_error)
        {
            set_mux_register(pair);
        }
    }
    return extracted;
}

static inline bool process_helper_extract_data_from_adc_regs(void)
{
    bool extracted = conversion_is_finished() && extract_data_from_adc_regs();
    if (extracted)
    {
        clear_conversion_interrupt_flag();
    }
    return extracted;
}

static inline adc_error_t process_helper_update_conversion(void)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (0U == registered_channels.count)
    {
        ret = ADC_ERROR_CONFIG;
    }
    else
    {
        bool extracted = process_helper_extract_data_from_adc_regs();
        volatile uint8_t * reg = internal_configuration.base_config.handle.adcsra_reg;
        if (!extracted && (0 == (*reg & ADSC_MSK)))
        {
            /* An idle conversion needs its channel selected before ADSC. */
            (void)select_current_channel();
        }
        /* Start next conversion */
        *reg |= 1U << ADSC ;
    }
    return ret;
}

adc_error_t adc_process(void)
{
    adc_error_t ret = check_initialisation();
    if (ADC_ERROR_OK == ret)
    {
        if (internal_configuration.base_config.using_interrupt)
        {
            /* Critical: keep result extraction, index/mux update and the next
             * ADSC in one transaction so the ISR cannot extract the same
             * conversion twice or advance the index between these steps. */
            ADC_ATOMIC_BLOCK(ADC_ATOMIC_RESTORESTATE)
            {
                ret = process_helper_update_conversion();
            }
        }
        else
        {
            /* Polling mode disables ADIE: this function is the single writer
             * for results and scan index, so no atomic section is required. */
            ret = process_helper_update_conversion();
        }
    }
    return ret;
}

adc_error_t adc_read_millivolt(const adc_mux_t channel, adc_millivolts_t * const reading)
{
    adc_error_t ret = ADC_ERROR_OK;
    if (NULL == reading )
    {
        ret = ADC_ERROR_NULL_POINTER;
    }
    else
    {
        adc_result_t result = 0;
        ret = adc_read_raw(channel, &result);
        if (ADC_ERROR_OK == ret)
        {
            switch (internal_configuration.base_config.ref)
            {
                case ADC_VOLTAGE_REF_INTERNAL_1V1:
                    *reading =  (uint16_t)(((uint32_t)result * (uint32_t)ADC_1V1_MILLIVOLT) / ADC_MAX_VALUE);
                    break;
                case ADC_VOLTAGE_REF_AREF_PIN:
                case ADC_VOLTAGE_REF_AVCC:
                    if (0U == internal_configuration.base_config.supply_voltage_mv)
                    {
                        *reading = 0U;
                        ret = ADC_ERROR_CONFIG;
                    }
                    else
                    {
                        *reading = (uint16_t)(((uint32_t)result * (uint32_t)internal_configuration.base_config.supply_voltage_mv) / ADC_MAX_VALUE);
                    }
                    break;
                default:
                    *reading = 0;
                    ret = ADC_ERROR_CONFIG;
                    break;
            }
        }

    }

    return ret;
}


#ifdef UNIT_TESTING
void adc_isr_handler(void)
{
    /* Host tests are single-threaded; model vector-entry ADIF clearing explicitly. */
    if (internal_configuration.is_initialised
        && internal_configuration.base_config.using_interrupt
        && is_handle_initialised(&internal_configuration.base_config.handle)
        && (0 != (*internal_configuration.base_config.handle.adcsra_reg & ADIE_MSK))
        && (0 != (*internal_configuration.base_config.handle.adcsra_reg & ADIF_MSK)))
    {
        /* Simulate the automatic ADIF clear on ADC vector entry. */
        clear_conversion_interrupt_flag();
        if (0U < registered_channels.count)
        {
            (void)extract_data_from_adc_regs();

            /* Start next conversion */
            (*internal_configuration.base_config.handle.adcsra_reg) |= 1U << ADSC ;
        }
    }
}
#else
void adc_isr_handler(void)
{
    /* Call only from ISR(ADC_vect) with global interrupts disabled by vector
     * entry. Main-context writers exclude this handler with their own atomic
     * sections; never call it from main, ISR_NOBLOCK or after sei(). */
    if (internal_configuration.is_initialised
        && internal_configuration.base_config.using_interrupt
        && is_handle_initialised(&internal_configuration.base_config.handle)
        && (0 != (*internal_configuration.base_config.handle.adcsra_reg & ADIE_MSK)))
    {
        /* ADC vector entry cleared ADIF and proves that a conversion completed. */
        if (0U < registered_channels.count)
        {
            (void)extract_data_from_adc_regs();
            /* Start next conversion */
            *(internal_configuration.base_config.handle.adcsra_reg) |= (1 << ADSC) ;
        }
    }
}
#endif
