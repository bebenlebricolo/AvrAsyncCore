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

#include "config.h"
#include "timer_8_bit_async.h"

#include <stddef.h>
#include <string.h>

#ifndef TIMER_8_BIT_ASYNC_COUNT
    #error "TIMER_8_BIT_ASYNC_COUNT is not defined. Please add #define TIMER_8_BIT_ASYNC_COUNT in config.h to use this timer"
#elif TIMER_8_BIT_ASYNC_COUNT == 0
    #warning "TIMER_8_BIT_ASYNC_COUNT is set to 0. If you don't project to use this timer, refer to not compile this file instead of setting this define to 0"
#endif

static struct
{
    timer_8_bit_async_prescaler_selection_t prescaler;
    bool is_initialised;
} internal_config[TIMER_8_BIT_ASYNC_COUNT] = {0};


const timer_generic_prescaler_pair_t timer_8_bit_async_prescaler_table[TIMER_8_BIT_ASYNC_MAX_PRESCALER_COUNT] =
{
    {.value = 1,    .type = (uint8_t) TIMER8BIT_ASYNC_CLK_PRESCALER_1      },
    {.value = 8,    .type = (uint8_t) TIMER8BIT_ASYNC_CLK_PRESCALER_8      },
    {.value = 32,   .type = (uint8_t) TIMER8BIT_ASYNC_CLK_PRESCALER_32     },
    {.value = 64,   .type = (uint8_t) TIMER8BIT_ASYNC_CLK_PRESCALER_64     },
    {.value = 128,  .type = (uint8_t) TIMER8BIT_ASYNC_CLK_PRESCALER_128    },
    {.value = 256,  .type = (uint8_t) TIMER8BIT_ASYNC_CLK_PRESCALER_256    },
    {.value = 1024, .type = (uint8_t) TIMER8BIT_ASYNC_CLK_PRESCALER_1024   },
};

timer_8_bit_async_prescaler_selection_t timer_8_bit_async_prescaler_from_value(uint16_t const * const input_prescaler)
{
    if (NULL == input_prescaler)
    {
        return TIMER8BIT_ASYNC_CLK_NO_CLOCK;
    }
    for (uint8_t i = 0 ; i < TIMER_8_BIT_ASYNC_MAX_PRESCALER_COUNT ; i++)
    {
        if (*input_prescaler == timer_8_bit_async_prescaler_table[i].value)
        {
            return (timer_8_bit_async_prescaler_selection_t) timer_8_bit_async_prescaler_table[i].type;
        }
    }
    return TIMER8BIT_ASYNC_CLK_NO_CLOCK;
}

uint16_t timer_8_bit_async_prescaler_to_value(const timer_8_bit_async_prescaler_selection_t prescaler)
{
    for (uint8_t i = 0 ; i < TIMER_8_BIT_ASYNC_MAX_PRESCALER_COUNT ; i++)
    {
        if (prescaler == timer_8_bit_async_prescaler_table[i].type)
        {
            return timer_8_bit_async_prescaler_table[i].value;
        }
    }
    return 0;
}

timer_error_t timer_8_bit_async_compute_matching_parameters(const uint32_t * const clock_freq,
                                                            const uint32_t * const target_freq,
                                                            timer_8_bit_async_prescaler_selection_t * const prescaler,
                                                            uint8_t * const ocra,
                                                            uint16_t * const accumulator)
{
    if ((NULL == clock_freq) || (NULL == target_freq) || (NULL == prescaler) ||
        (NULL == ocra) || (NULL == accumulator))
    {
        return TIMER_ERROR_NULL_POINTER;
    }
    if ((0U == *clock_freq) || (0U == *target_freq))
    {
        return TIMER_ERROR_CONFIG;
    }

    timer_generic_parameters_t parameters =
    {
        .input =
        {
            .clock_freq = *clock_freq,
            .target_frequency = *target_freq,
            .resolution = TIMER_GENERIC_RESOLUTION_8_BIT,
            .prescaler_lookup_array.array = timer_8_bit_async_prescaler_table,
            .prescaler_lookup_array.size = TIMER_8_BIT_ASYNC_MAX_PRESCALER_COUNT,
        },
    };
    if(TIMER_ERROR_OK != timer_generic_compute_parameters(&parameters))
    {
        return TIMER_ERROR_CONFIG;
    }
    *prescaler = timer_8_bit_async_prescaler_from_value(&parameters.output.prescaler);
    *ocra = (uint8_t) parameters.output.ocr;
    *accumulator = parameters.output.accumulator;
    return TIMER_ERROR_OK;
}

timer_error_t timer_8_bit_async_compute_closest_prescaler(const uint32_t * const clock_freq,
                                                          const uint32_t * const target_freq,
                                                          timer_8_bit_async_prescaler_selection_t * const prescaler)
{
    if ((NULL == clock_freq) || (NULL == target_freq) || (NULL == prescaler))
    {
        return TIMER_ERROR_NULL_POINTER;
    }
    if ((0U == *clock_freq) || (0U == *target_freq))
    {
        return TIMER_ERROR_CONFIG;
    }

    timer_generic_parameters_t parameters =
    {
        .input =
        {
            .clock_freq = *clock_freq,
            .target_frequency = *target_freq,
            .resolution = TIMER_GENERIC_RESOLUTION_8_BIT,
            .prescaler_lookup_array.array = timer_8_bit_async_prescaler_table,
            .prescaler_lookup_array.size = TIMER_8_BIT_ASYNC_MAX_PRESCALER_COUNT,
        },
    };
    if(TIMER_ERROR_OK != timer_generic_find_closest_prescaler(&parameters))
    {
        return TIMER_ERROR_CONFIG;
    }
    *prescaler = timer_8_bit_async_prescaler_from_value(&parameters.output.prescaler);

    return TIMER_ERROR_OK;
}

static inline timer_error_t check_id(uint8_t id)
{
    if (id >= TIMER_8_BIT_ASYNC_COUNT)
    {
        return TIMER_ERROR_UNKNOWN_TIMER;
    }
    return TIMER_ERROR_OK;
}

static inline timer_error_t check_handle(const timer_8_bit_async_handle_t * const handle)
{
    if ((NULL == handle->TCCRA) || (NULL == handle->TCCRB) || (NULL == handle->TCNT) ||
        (NULL == handle->OCRA)  || (NULL == handle->OCRB)  || (NULL == handle->TIMSK) ||
        (NULL == handle->TIFR)  || (NULL == handle->ASSR_REG))
    {
        return TIMER_ERROR_NULL_HANDLE;
    }
    return TIMER_ERROR_OK;
}

static inline timer_error_t check_reg_busy(uint8_t id, uint8_t mask)
{
    if (0 != (*(timer_8_bit_async_static_handle[id].ASSR_REG) & mask))
    {
        return TIMER_ERROR_REGISTER_IS_BUSY;
    }
    return TIMER_ERROR_OK;
}

timer_error_t timer_8_bit_async_get_default_config(timer_8_bit_async_config_t * config)
{
    timer_error_t ret = TIMER_ERROR_OK;
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == config)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* Resets everything */
    config->interrupt_config.it_comp_match_a = false;
    config->interrupt_config.it_comp_match_b = false;
    config->interrupt_config.it_timer_overflow = false;

    config->timing_config.counter = 0U;
    config->timing_config.ocra_val = 0U;
    config->timing_config.ocrb_val = 0U;
    config->timing_config.prescaler = TIMER8BIT_ASYNC_CLK_NO_CLOCK;
    config->timing_config.waveform_mode = TIMER8BIT_ASYNC_WG_NORMAL;
    config->timing_config.comp_match_a = TIMER8BIT_ASYNC_CMOD_NORMAL;
    config->timing_config.comp_match_b = TIMER8BIT_ASYNC_CMOD_NORMAL;
    config->timing_config.clock_source = TIMER8BIT_ASYNC_CLK_SOURCE_INTERNAL;

    config->force_compare.force_comp_match_a = false;
    config->force_compare.force_comp_match_b = false;

    return ret;
}

timer_error_t timer_8_bit_async_set_force_compare_config(uint8_t id, timer_8_bit_async_force_compare_config_t * const force_comp_config)
{
    timer_error_t ret = check_id(id);

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    if (NULL == force_comp_config)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
    will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* Handles force output compare A flags */
    if (true == force_comp_config->force_comp_match_a)
    {
        *(timer_8_bit_async_static_handle[id].TCCRB) |= (1U << FOCA_BIT) ;
    }
    else
    {
        *(timer_8_bit_async_static_handle[id].TCCRB) &=  ~(1U << FOCA_BIT) ;
    }

    /* Handles force output compare A flags */
    if (true == force_comp_config->force_comp_match_b)
    {
        *(timer_8_bit_async_static_handle[id].TCCRB) |= (1U << FOCB_BIT) ;
    }
    else
    {
        *(timer_8_bit_async_static_handle[id].TCCRB) &=  ~(1U << FOCB_BIT) ;
    }
    return ret;
}

timer_error_t timer_8_bit_async_get_force_compare_config(uint8_t id, timer_8_bit_async_force_compare_config_t * force_comp_config)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    if (NULL == force_comp_config)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    ret = check_reg_busy(id, TCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* Handles Force Compare Output A flag */
    if (0U == (*(timer_8_bit_async_static_handle[id].TCCRB) & FOCA_MSK))
    {
        force_comp_config->force_comp_match_a = false;
    }
    else
    {
        force_comp_config->force_comp_match_a = true;
    }

    /* Handles Force Compare Output B flag */
    if (0U == (*(timer_8_bit_async_static_handle[id].TCCRB) & FOCB_MSK))
    {
        force_comp_config->force_comp_match_b = false;
    }
    else
    {
        force_comp_config->force_comp_match_b = true;
    }
    return ret;
}

timer_error_t timer_8_bit_async_set_interrupt_config(uint8_t id, timer_8_bit_async_interrupt_config_t * const it_config)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == it_config)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* TIMSK register */
    if (true == it_config->it_comp_match_a)
    {
        *(timer_8_bit_async_static_handle[id].TIMSK) |= 1U << OCIEA_BIT;
    }
    else
    {
        *(timer_8_bit_async_static_handle[id].TIMSK) &= ~(1U << OCIEA_BIT);
    }

    if (true == it_config->it_comp_match_b)
    {
        *(timer_8_bit_async_static_handle[id].TIMSK) |= 1U << OCIEB_BIT;
    }
    else
    {
        *(timer_8_bit_async_static_handle[id].TIMSK) &= ~(1U << OCIEB_BIT);
    }

    /* TOIE interrupt flag is the first bit, no need to bitshift it */
    if (true == it_config->it_timer_overflow)
    {
        *(timer_8_bit_async_static_handle[id].TIMSK) |= 1U;
    }
    else
    {
        *(timer_8_bit_async_static_handle[id].TIMSK) &= ~1U;
    }
    return ret;
}


timer_error_t timer_8_bit_async_get_interrupt_config(uint8_t id, timer_8_bit_async_interrupt_config_t * it_config)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == it_config)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* Output Compare Match A Interrupt Flag */
    if (0U == (*(timer_8_bit_async_static_handle[id].TIMSK) & OCIEA_MSK))
    {
        it_config->it_comp_match_a = false;
    }
    else
    {
        it_config->it_comp_match_a = true;
    }

    /* Output Compare Match B Interrupt Flag */
    if (0U == (*(timer_8_bit_async_static_handle[id].TIMSK) & OCIEB_MSK))
    {
        it_config->it_comp_match_b = false;
    }
    else
    {
        it_config->it_comp_match_b = true;
    }

    /* Timer Overflow Interrupt Flag */
    if (0U == (*(timer_8_bit_async_static_handle[id].TIMSK) & 1U))
    {
        it_config->it_timer_overflow = false;
    }
    else
    {
        it_config->it_timer_overflow = true;
    }
    return ret;
}

#ifdef UNIT_TESTING
timer_error_t timer_8_bit_async_get_interrupt_flags(uint8_t id, timer_8_bit_async_interrupt_config_t * it_flags)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == it_flags)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* Output Compare Match A Interrupt Flag */
    if (0U == (*(timer_8_bit_async_static_handle[id].TIFR) & OCIEA_MSK))
    {
        it_flags->it_comp_match_a = false;
    }
    else
    {
        it_flags->it_comp_match_a = true;
    }

    /* Output Compare Match B Interrupt Flag */
    if (0U == (*(timer_8_bit_async_static_handle[id].TIFR) & OCIEB_MSK))
    {
        it_flags->it_comp_match_b = false;
    }
    else
    {
        it_flags->it_comp_match_b = true;
    }

    /* Timer Overflow Interrupt Flag */
    if (0U == (*(timer_8_bit_async_static_handle[id].TIFR) & 1U))
    {
        it_flags->it_timer_overflow = false;
    }
    else
    {
        it_flags->it_timer_overflow = true;
    }

    return ret;
}

void timer_8_bit_async_clear_init_states(void)
{
    for (uint8_t i = 0 ; i < TIMER_8_BIT_ASYNC_COUNT ; i++)
    {
        internal_config[i].is_initialised = false;
    }
}

#endif



timer_error_t timer_8_bit_async_set_prescaler(uint8_t id, const timer_8_bit_async_prescaler_selection_t prescaler)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
        will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(timer_8_bit_async_static_handle[id].TCCRB) = (*(timer_8_bit_async_static_handle[id].TCCRB) & ~CS_MSK) | prescaler;
    return ret;
}

timer_error_t timer_8_bit_async_get_prescaler(uint8_t id, timer_8_bit_async_prescaler_selection_t * prescaler)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == prescaler)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
        will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *prescaler = (*(timer_8_bit_async_static_handle[id].TCCRB) & CS_MSK);
    return ret;
}

timer_error_t timer_8_bit_async_set_compare_match_A(uint8_t id, const timer_8_bit_async_compare_output_mode_t compA)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
        will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCRAUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(timer_8_bit_async_static_handle[id].TCCRA) = (*(timer_8_bit_async_static_handle[id].TCCRA) & ~COMA_MSK) | (compA << COMA_BIT);
    return ret;
}

timer_error_t timer_8_bit_async_get_compare_match_A(uint8_t id, timer_8_bit_async_compare_output_mode_t * compA)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == compA)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
        will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCRAUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *compA = ((*(timer_8_bit_async_static_handle[id].TCCRA) & COMA_MSK) >> COMA_BIT);
    return ret;
}

timer_error_t timer_8_bit_async_set_compare_match_B(uint8_t id, timer_8_bit_async_compare_output_mode_t compB)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
    will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCRAUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(timer_8_bit_async_static_handle[id].TCCRA) = (*(timer_8_bit_async_static_handle[id].TCCRA) & ~COMB_MSK) | (compB << COMB_BIT);
    return ret;
}

timer_error_t timer_8_bit_async_get_compare_match_B(uint8_t id, timer_8_bit_async_compare_output_mode_t * compB)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == compB)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCRAUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *compB = ((*(timer_8_bit_async_static_handle[id].TCCRA) & COMB_MSK) >> COMB_BIT);
    return ret;
}

timer_error_t timer_8_bit_async_set_waveform_generation(uint8_t id, const timer_8_bit_async_waveform_generation_t waveform)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    ret = check_reg_busy(id, TCRAUB_MSK | TCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(timer_8_bit_async_static_handle[id].TCCRA) = (*(timer_8_bit_async_static_handle[id].TCCRA) & ~(WGM0_MSK | WGM1_MSK)) | (waveform & (WGM0_MSK | WGM1_MSK));
    /* Select bit index 2 of waveform mode (matches datasheet bit mapping) and store it to bit index 3 of TCCRB with one more bitshift */
    *(timer_8_bit_async_static_handle[id].TCCRB) = (*(timer_8_bit_async_static_handle[id].TCCRB) & ~WGM2_MSK) | ((waveform & (1U << 2U)) << 1U);
    return ret;
}

timer_error_t timer_8_bit_async_get_waveform_generation(uint8_t id, timer_8_bit_async_waveform_generation_t * const waveform)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == waveform)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    ret = check_reg_busy(id, TCRAUB_MSK | TCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *waveform = (timer_8_bit_async_waveform_generation_t)(0U);
    *waveform |= (*(timer_8_bit_async_static_handle[id].TCCRA) & (WGM0_MSK | WGM1_MSK));
    *waveform |= (*(timer_8_bit_async_static_handle[id].TCCRB) & (WGM2_MSK)) >> 1U;
    return ret;
}

timer_error_t timer_8_bit_async_set_counter_value(uint8_t id, const uint8_t ticks)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCNUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* Write new value to internal timer/counter register */
    *(timer_8_bit_async_static_handle[id].TCNT) = ticks;
    return ret;
}

timer_error_t timer_8_bit_async_get_counter_value(uint8_t id, uint8_t * ticks)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if ( NULL == ticks)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCNUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* Transfer data from internal device's timer/count main register */
    *ticks = *(timer_8_bit_async_static_handle[id].TCNT);
    return ret;
}

timer_error_t timer_8_bit_async_set_ocra_register_value(uint8_t id, uint8_t ocra)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, OCRAUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(timer_8_bit_async_static_handle[id].OCRA) = ocra;
    return ret;
}

timer_error_t timer_8_bit_async_get_ocra_register_value(uint8_t id, uint8_t * ocra)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if ( NULL == ocra)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, OCRAUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *ocra = *(timer_8_bit_async_static_handle[id].OCRA);
    return ret;
}

timer_error_t timer_8_bit_async_set_ocrb_register_value(uint8_t id, uint8_t ocrb)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, OCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(timer_8_bit_async_static_handle[id].OCRB) = ocrb;
    return ret;
}

timer_error_t timer_8_bit_async_get_ocrb_register_value(uint8_t id, uint8_t * ocrb)
{
    timer_error_t ret = check_id(id);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if ( NULL == ocrb)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, OCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *ocrb = *(timer_8_bit_async_static_handle[id].OCRB);
    return ret;
}

static timer_error_t timer_8_bit_async_write_config(uint8_t id, timer_8_bit_async_config_t * const config)
{
    timer_error_t ret = check_handle(&timer_8_bit_async_static_handle[id]);
    timer_8_bit_async_handle_t * handle = &timer_8_bit_async_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, (OCRBUB_MSK | OCRAUB_MSK | TCNUB_MSK | TCRBUB_MSK | TCRAUB_MSK));
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    internal_config[id].prescaler = config->timing_config.prescaler;

    /* ASSR register : clock source selection. If asynchronous mode is active, AS2 must be
     * cleared first so that EXCLK can be written, then AS2 is set again (datasheet sequence) */
    *(handle->ASSR_REG) &= ~AS2_MSK;
    if (TIMER8BIT_ASYNC_CLK_SOURCE_EXTERNAL == config->timing_config.clock_source)
    {
        *(handle->ASSR_REG) |= EXCLK_MSK | AS2_MSK;
    }
    else
    {
        *(handle->ASSR_REG) &= ~EXCLK_MSK;
    }

    /* Clear all pending interrupt flags : TIFR flags are write-1-to-clear */
    *(handle->TIFR) = TOV_MSK | OCFA_MSK | OCFB_MSK;

    /* Initialise counter as well */
    *(handle->TCNT) = config->timing_config.counter;

    /* Clear TCCRA register first, otherwise we can't reconfigure the OCRA/OCRB regs!*/
	*(handle->TCCRA) = 0;

	/* TCCRA register */
	*(handle->OCRA) = config->timing_config.ocra_val;
    *(handle->OCRB) = config->timing_config.ocrb_val;
    *(handle->TCCRA) = (*(handle->TCCRA) & ~COMA_MSK) | (config->timing_config.comp_match_a << COMA_BIT);
    *(handle->TCCRA) = (*(handle->TCCRA) & ~COMB_MSK) | (config->timing_config.comp_match_b << COMB_BIT);
    *(handle->TCCRA) = (*(handle->TCCRA) & ~(WGM0_MSK | WGM1_MSK)) | (config->timing_config.waveform_mode & (WGM0_MSK | WGM1_MSK));

    /* TCCRB register */
    /* Clear clock select bits so the timer does not start yet, even if it was already clocked before init */
    *(handle->TCCRB) &= ~CS_MSK;
    /* Select bit index 2 of waveform mode (matches datasheet bit mapping) and store it to bit index 3 of TCCRB with one more bitshift */
    *(handle->TCCRB) = (*(handle->TCCRB) & ~WGM2_MSK) | ((config->timing_config.waveform_mode & (1U << 2U)) << 1U);

    /* Handles force output compare A flags */
    if (true == config->force_compare.force_comp_match_a)
    {
        *(handle->TCCRB) |= (1 << FOCA_BIT) ;
    }
    else
    {
        *(handle->TCCRB) &=  ~(1 << FOCA_BIT) ;
    }

    /* Handles force output compare A flags */
    if (true == config->force_compare.force_comp_match_b)
    {
        *(handle->TCCRB) |= (1 << FOCB_BIT) ;
    }
    else
    {
        *(handle->TCCRB) &=  ~(1 << FOCB_BIT) ;
    }

    /* NOTE : Do not handle prescaler until timer is manually started using timer_8_bit_async_start(id)*/

    /* TIMSK register */
    if (true == config->interrupt_config.it_comp_match_a)
    {
        *(handle->TIMSK) |= 1U << OCIEA_BIT;
    }
    else
    {
        *(handle->TIMSK) &= ~(1U << OCIEA_BIT);
    }

    if (true == config->interrupt_config.it_comp_match_b)
    {
        *(handle->TIMSK) |= 1U << OCIEB_BIT;
    }
    else
    {
        *(handle->TIMSK) &= ~(1U << OCIEB_BIT);
    }

    /* TOIE interrupt flag is the first bit, no need to bitshift it */
    if (true == config->interrupt_config.it_timer_overflow)
    {
        *(handle->TIMSK) |= 1U;
    }
    else
    {
        *(handle->TIMSK) &= ~1U;
    }
    return ret;
}

timer_error_t timer_8_bit_async_is_initialised(const uint8_t id, bool * const initialised)
{
    timer_error_t ret = check_id(id);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == initialised)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    *initialised = internal_config[id].is_initialised;

    return ret;
}

timer_error_t timer_8_bit_async_init(uint8_t id, timer_8_bit_async_config_t * const config)
{
    timer_error_t ret = check_id(id);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    // Prevents multiple initialisations (misuse of the driver)
    if (true == internal_config[id].is_initialised)
    {
        return TIMER_ERROR_ALREADY_INITIALISED;
    }

    ret = timer_8_bit_async_reconfigure(id, config);
    return ret;
}

timer_error_t timer_8_bit_async_deinit(uint8_t id)
{
    timer_error_t ret = check_id(id);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* Retrieve a config object to write back default configuration into timer registers */
    timer_8_bit_async_config_t config;
    ret = timer_8_bit_async_stop(id);
    if (TIMER_ERROR_OK == ret)
    {
        ret = timer_8_bit_async_get_default_config(&config);
    }
    if (TIMER_ERROR_OK == ret)
    {
        ret = timer_8_bit_async_write_config(id, &config);
        if (TIMER_ERROR_OK == ret)
        {
            internal_config[id].is_initialised = false;
        }
    }
    return ret;
}

timer_error_t timer_8_bit_async_reconfigure(uint8_t id, timer_8_bit_async_config_t * const config)
{
    timer_error_t ret = check_id(id);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == config)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

	/* Stop the timer before reconfiguring it */
    if (true == internal_config[id].is_initialised)
	{
		ret = timer_8_bit_async_stop(id);
		if (TIMER_ERROR_OK != ret)
		{
			return ret;
		}
	}

	/* Reset the asynchronous prescaler so the new configuration applies from a clean state (GTCCR_REG is optional) */
	if (NULL != timer_8_bit_async_static_handle[id].GTCCR_REG)
	{
		*(timer_8_bit_async_static_handle[id].GTCCR_REG) = PSRASY_MSK;
	}

	/* Then rewrite its configuration */
    ret = timer_8_bit_async_write_config(id,config);
    if (TIMER_ERROR_OK == ret)
    {
        internal_config[id].is_initialised = true;
    }
    return ret;
}


timer_error_t timer_8_bit_async_start(uint8_t id)
{
    timer_error_t ret = check_id(id);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (false == internal_config[id].is_initialised)
    {
        return TIMER_ERROR_NOT_INITIALISED;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* This time, set the prescaler to start the timer, unless prescaler is set to NO_CLOCK source */
    *(timer_8_bit_async_static_handle[id].TCCRB) = (*(timer_8_bit_async_static_handle[id].TCCRB) & ~CS_MSK) | internal_config[id].prescaler;
    return ret;
}

timer_error_t timer_8_bit_async_stop(uint8_t id)
{
    timer_error_t ret = check_id(id);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(&timer_8_bit_async_static_handle[id]);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (false == internal_config[id].is_initialised)
    {
        return TIMER_ERROR_NOT_INITIALISED;
    }

    /* If register is asynchronously updated, it will be blocked by hardware and any read/write operation
     * will be discarded. See datasheet for further details */
    ret = check_reg_busy(id, TCRBUB_MSK);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* Reset prescaler to NO_CLOCK*/
    *(timer_8_bit_async_static_handle[id].TCCRB) = (*(timer_8_bit_async_static_handle[id].TCCRB) & ~CS_MSK) | TIMER8BIT_ASYNC_CLK_NO_CLOCK;
    return ret;
}
