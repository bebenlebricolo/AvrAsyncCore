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
#include "timer_8_bit.h"
#include "timer_generic.h"

#ifdef UNIT_TESTING
    #define ISR
#else
    #include <avr/interrupt.h>
#endif

#include <stddef.h>
#include <string.h>

#ifndef TIMER_8_BIT_COUNT
    #error "TIMER_8_BIT_COUNT is not defined. Please add #define TIMER_8_BIT_COUNT in config.h to use this timer"
#elif TIMER_8_BIT_COUNT == 0
    #warning "TIMER_8_BIT_COUNT is set to 0. If you don't project to use this timer, refer to not compile this file instead of setting this define to 0"
#endif

static struct
{
    timer_8_bit_prescaler_selection_t prescaler;
    bool is_initialised;
} internal_config[TIMER_8_BIT_COUNT] = {0};

const timer_generic_prescaler_pair_t timer_8_bit_prescaler_table[TIMER_8_BIT_MAX_PRESCALER_COUNT] =
{
    {.value = 1U,       .type = (uint8_t) TIMER8BIT_CLK_PRESCALER_1     },
    {.value = 8U,       .type = (uint8_t) TIMER8BIT_CLK_PRESCALER_8     },
    {.value = 64U,      .type = (uint8_t) TIMER8BIT_CLK_PRESCALER_64    },
    {.value = 256U,     .type = (uint8_t) TIMER8BIT_CLK_PRESCALER_256   },
    {.value = 1024U,    .type = (uint8_t) TIMER8BIT_CLK_PRESCALER_1024  },
};

timer_8_bit_prescaler_selection_t timer_8_bit_prescaler_from_value(uint16_t const * const input_prescaler)
{
    if (NULL == input_prescaler)
    {
        return TIMER8BIT_CLK_NO_CLOCK;
    }
    for (uint8_t i = 0 ; i < TIMER_8_BIT_MAX_PRESCALER_COUNT ; i++)
    {
        if (*input_prescaler == timer_8_bit_prescaler_table[i].value)
        {
            return (timer_8_bit_prescaler_selection_t) timer_8_bit_prescaler_table[i].type;
        }
    }
    return TIMER8BIT_CLK_NO_CLOCK;
}

uint16_t timer_8_bit_prescaler_to_value(const timer_8_bit_prescaler_selection_t prescaler)
{
    for (uint8_t i = 0 ; i < TIMER_8_BIT_MAX_PRESCALER_COUNT ; i++)
    {
        if (prescaler == timer_8_bit_prescaler_table[i].type)
        {
            return timer_8_bit_prescaler_table[i].value;
        }
    }
    return 0;
}

timer_error_t timer_8_bit_compute_matching_parameters(const uint32_t * const clock_freq,
                                             const uint32_t * const target_freq,
                                             timer_8_bit_prescaler_selection_t * const prescaler,
                                             uint8_t * const ocr,
                                             uint16_t * const accumulator)
{
    if ((NULL == clock_freq) || (NULL == target_freq) || (NULL == prescaler) ||
        (NULL == ocr) || (NULL == accumulator))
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
            .prescaler_lookup_array.array = timer_8_bit_prescaler_table,
            .prescaler_lookup_array.size = TIMER_8_BIT_MAX_PRESCALER_COUNT,
        },
    };
    if(TIMER_ERROR_OK != timer_generic_compute_parameters(&parameters))
    {
        return TIMER_ERROR_CONFIG;
    }

    *prescaler = timer_8_bit_prescaler_from_value(&parameters.output.prescaler);
    *ocr = (uint8_t) parameters.output.ocr;
    *accumulator = parameters.output.accumulator;
    return TIMER_ERROR_OK;
}

timer_error_t timer_8_bit_compute_closest_prescaler(const uint32_t * const clock_freq,
                                                    const uint32_t * const target_freq,
                                                    timer_8_bit_prescaler_selection_t * const prescaler)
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
            .prescaler_lookup_array.array = timer_8_bit_prescaler_table,
            .prescaler_lookup_array.size = TIMER_8_BIT_MAX_PRESCALER_COUNT,
        },
    };
    if(TIMER_ERROR_OK != timer_generic_find_closest_prescaler(&parameters))
    {
        return TIMER_ERROR_CONFIG;
    }
    *prescaler = timer_8_bit_prescaler_from_value(&parameters.output.prescaler);

    return TIMER_ERROR_OK;
}

static inline timer_error_t check_id(uint8_t id)
{
    if (id >= TIMER_8_BIT_COUNT)
    {
        return TIMER_ERROR_UNKNOWN_TIMER;
    }
    return TIMER_ERROR_OK;
}

static inline timer_error_t check_handle(const timer_8_bit_handle_t * const handle)
{
    if ((NULL == handle->TCCRA) || (NULL == handle->TCCRB) || (NULL == handle->TCNT) ||
        (NULL == handle->OCRA)  || (NULL == handle->OCRB)  || (NULL == handle->TIMSK) ||
        (NULL == handle->TIFR))
    {
        return TIMER_ERROR_NULL_HANDLE;
    }
    return TIMER_ERROR_OK;
}

timer_error_t timer_8_bit_get_default_config(timer_8_bit_config_t * config)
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
    config->timing_config.prescaler = TIMER8BIT_CLK_NO_CLOCK;
    config->timing_config.waveform_mode = TIMER8BIT_WG_NORMAL;
    config->timing_config.comp_mode_a = TIMER8BIT_CMOD_NORMAL;
    config->timing_config.comp_mode_b = TIMER8BIT_CMOD_NORMAL;

    config->force_compare.force_comp_match_a = false;
    config->force_compare.force_comp_match_b = false;

    return ret;
}

timer_error_t timer_8_bit_set_force_compare_config(uint8_t id, timer_8_bit_force_compare_config_t * const force_comp_config)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    if (NULL == force_comp_config)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* Handles force output compare A flags */
    if (true == force_comp_config->force_comp_match_a)
    {
        *(handle->TCCRB) |= (1U << FOCA_BIT) ;
    }
    else
    {
        *(handle->TCCRB) &=  ~(1U << FOCA_BIT) ;
    }

    /* Handles force output compare A flags */
    if (true == force_comp_config->force_comp_match_b)
    {
        *(handle->TCCRB) |= (1U << FOCB_BIT) ;
    }
    else
    {
        *(handle->TCCRB) &=  ~(1U << FOCB_BIT) ;
    }
    return ret;
}

timer_error_t timer_8_bit_get_force_compare_config(uint8_t id, timer_8_bit_force_compare_config_t * force_comp_config)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    if (NULL == force_comp_config)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* Handles Force Compare Output A flag */
    if (0U == (*(handle->TCCRB) & FOCA_MSK))
    {
        force_comp_config->force_comp_match_a = false;
    }
    else
    {
        force_comp_config->force_comp_match_a = true;
    }

    /* Handles Force Compare Output B flag */
    if (0U == (*(handle->TCCRB) & FOCB_MSK))
    {
        force_comp_config->force_comp_match_b = false;
    }
    else
    {
        force_comp_config->force_comp_match_b = true;
    }
    return ret;
}

timer_error_t timer_8_bit_set_interrupt_config(uint8_t id, timer_8_bit_interrupt_config_t * const it_config)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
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
        *(handle->TIMSK) |= 1U << OCIEA_BIT;
    }
    else
    {
        *(handle->TIMSK) &= ~(1U << OCIEA_BIT);
    }

    if (true == it_config->it_comp_match_b)
    {
        *(handle->TIMSK) |= 1U << OCIEB_BIT;
    }
    else
    {
        *(handle->TIMSK) &= ~(1U << OCIEB_BIT);
    }

    /* TOIE interrupt flag is the first bit, no need to bitshift it */
    if (true == it_config->it_timer_overflow)
    {
        *(handle->TIMSK) |= 1U;
    }
    else
    {
        *(handle->TIMSK) &= ~1U;
    }
    return ret;
}


timer_error_t timer_8_bit_get_interrupt_config(uint8_t id, timer_8_bit_interrupt_config_t * it_config)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == it_config)
    {
        return TIMER_ERROR_NULL_POINTER;
    }



    /* Output Compare Match A Interrupt Flag */
    if (0U == (*(handle->TIMSK) & OCIEA_MSK))
    {
        it_config->it_comp_match_a = false;
    }
    else
    {
        it_config->it_comp_match_a = true;
    }

    /* Output Compare Match B Interrupt Flag */
    if (0U == (*(handle->TIMSK) & OCIEB_MSK))
    {
        it_config->it_comp_match_b = false;
    }
    else
    {
        it_config->it_comp_match_b = true;
    }

    /* Timer Overflow Interrupt Flag */
    if (0U == (*(handle->TIMSK) & 1U))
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
timer_error_t timer_8_bit_get_interrupt_flags(uint8_t id, timer_8_bit_interrupt_config_t * it_flags)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == it_flags)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* Output Compare Match A Interrupt Flag */
    if (0U == (*(handle->TIFR) & OCIEA_MSK))
    {
        it_flags->it_comp_match_a = false;
    }
    else
    {
        it_flags->it_comp_match_a = true;
    }

    /* Output Compare Match B Interrupt Flag */
    if (0U == (*(handle->TIFR) & OCIEB_MSK))
    {
        it_flags->it_comp_match_b = false;
    }
    else
    {
        it_flags->it_comp_match_b = true;
    }

    /* Timer Overflow Interrupt Flag */
    if (0U == (*(handle->TIFR) & 1U))
    {
        it_flags->it_timer_overflow = false;
    }
    else
    {
        it_flags->it_timer_overflow = true;
    }

    return ret;
}

void timer_8_bit_clear_init_states(void)
{
    for (uint8_t i = 0 ; i < TIMER_8_BIT_COUNT ; i++)
    {
        internal_config[i].is_initialised = false;
    }
}
#endif



timer_error_t timer_8_bit_set_prescaler(uint8_t id, const timer_8_bit_prescaler_selection_t prescaler)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(handle->TCCRB) = (*(handle->TCCRB) & ~CS_MSK) | prescaler;
    return ret;
}

timer_error_t timer_8_bit_get_prescaler(uint8_t id, timer_8_bit_prescaler_selection_t * prescaler)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == prescaler)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    *prescaler = (*(handle->TCCRB) & CS_MSK);
    return ret;
}

timer_error_t timer_8_bit_set_compare_match_A(uint8_t id, const timer_8_bit_compare_output_mode_t compA)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(handle->TCCRA) = (*(handle->TCCRA) & ~COMA_MSK) | (compA << COMA_BIT);
    return ret;
}

timer_error_t timer_8_bit_get_compare_match_A(uint8_t id, timer_8_bit_compare_output_mode_t * compA)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == compA)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    *compA = ((*(handle->TCCRA) & COMA_MSK) >> COMA_BIT);
    return ret;
}

timer_error_t timer_8_bit_set_compare_match_B(uint8_t id, timer_8_bit_compare_output_mode_t compB)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(handle->TCCRA) = (*(handle->TCCRA) & ~COMB_MSK) | (compB << COMB_BIT);
    return ret;
}

timer_error_t timer_8_bit_get_compare_match_B(uint8_t id, timer_8_bit_compare_output_mode_t * compB)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == compB)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    *compB = ((*(handle->TCCRA) & COMB_MSK) >> COMB_BIT);
    return ret;
}

timer_error_t timer_8_bit_set_waveform_generation(uint8_t id, const timer_8_bit_waveform_generation_t waveform)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *(handle->TCCRA) = (*(handle->TCCRA) & ~(WGM0_MSK | WGM1_MSK)) | (waveform & (WGM0_MSK | WGM1_MSK));
    /* Select bit index 2 of waveform mode (matches datasheet bit mapping) and store it to bit index 3 of TCCRB with one more bitshift */
    *(handle->TCCRB) = (*(handle->TCCRB) & ~WGM2_MSK) | ((waveform & (1U << 2U)) << 1U);
    return ret;
}

timer_error_t timer_8_bit_get_waveform_generation(uint8_t id, timer_8_bit_waveform_generation_t * waveform)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (NULL == waveform)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    *waveform = (timer_8_bit_waveform_generation_t)(0U);
    *waveform |= (*(handle->TCCRA) & (WGM0_MSK | WGM1_MSK));
    *waveform |= (*(handle->TCCRB) & (WGM2_MSK)) >> 1U;
    return ret;
}

timer_error_t timer_8_bit_set_counter_value(uint8_t id, const uint8_t ticks)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* Write new value to internal timer/counter register */
    *(handle->TCNT) = ticks;
    return ret;
}

timer_error_t timer_8_bit_get_counter_value(uint8_t id, uint8_t * ticks)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if ( NULL == ticks)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    /* Transfer data from internal device's timer/count main register */
    *ticks = *handle->TCNT;
    return ret;
}

timer_error_t timer_8_bit_set_ocra_register_value(uint8_t id, uint8_t ocra)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *handle->OCRA = ocra;
    return ret;
}

timer_error_t timer_8_bit_get_ocra_register_value(uint8_t id, uint8_t * ocra)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if ( NULL == ocra)
    {
        return TIMER_ERROR_NULL_POINTER;
    }


    *ocra = *handle->OCRA;
    return ret;
}

timer_error_t timer_8_bit_set_ocrb_register_value(uint8_t id, uint8_t ocrb)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    *handle->OCRB = ocrb;
    return ret;
}

timer_error_t timer_8_bit_get_ocrb_register_value(uint8_t id, uint8_t * ocrb)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if ( NULL == ocrb)
    {
        return TIMER_ERROR_NULL_POINTER;
    }

    *ocrb = *handle->OCRB;
    return ret;
}

static timer_error_t timer_8_bit_write_config(uint8_t id, timer_8_bit_config_t * const config)
{
    timer_error_t ret = check_handle(&timer_8_bit_static_handle[id]);
    const timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];
    if (TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    internal_config[id].prescaler = config->timing_config.prescaler;

    /* Initialise counter as well */
    *(handle->TCNT) = config->timing_config.counter;

    /* Clear all pending interrupt flags : TIFR flags are write-1-to-clear */
    *(handle->TIFR) = TOV_MSK | OCFA_MSK | OCFB_MSK;

	/* Clear TCCRA register first, otherwise we can't reconfigure the OCRA/OCRB regs!*/
	*(handle->TCCRA) = 0;

    /* TCCRA register */
    *(handle->OCRA) = config->timing_config.ocra_val;
    *(handle->OCRB) = config->timing_config.ocrb_val;
    *(handle->TCCRA) = (*(handle->TCCRA) & ~COMA_MSK) | (config->timing_config.comp_mode_a << COMA_BIT);
    *(handle->TCCRA) = (*(handle->TCCRA) & ~COMB_MSK) | (config->timing_config.comp_mode_b << COMB_BIT);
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

    /* NOTE : Do not handle prescaler until timer is manually started using timer_8_bit_start(id)*/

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

timer_error_t timer_8_bit_init(uint8_t id, timer_8_bit_config_t * const config)
{
    timer_error_t ret = check_id(id);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    ret = check_handle(&timer_8_bit_static_handle[id]);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    // Prevents multiple initialisations (misuse of the driver)
    if (true == internal_config[id].is_initialised)
    {
        return TIMER_ERROR_ALREADY_INITIALISED;
    }

    ret = timer_8_bit_reconfigure(id, config);
    return ret;
}

timer_error_t timer_8_bit_reconfigure(uint8_t id, timer_8_bit_config_t * const config)
{
    timer_error_t ret = check_id(id);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    ret = check_handle(&timer_8_bit_static_handle[id]);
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
		ret = timer_8_bit_stop(id);
		if (TIMER_ERROR_OK != ret)
		{
			return ret;
		}
	}

    ret = timer_8_bit_write_config(id,config);
    if (TIMER_ERROR_OK == ret)
    {
        internal_config[id].is_initialised = true;
    }
    return ret;

}

timer_error_t timer_8_bit_deinit(uint8_t id)
{
    timer_error_t ret = check_id(id);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    ret = check_handle(&timer_8_bit_static_handle[id]);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    /* Retrieve a config object to write back default configuration into timer registers */
    timer_8_bit_config_t config;
    ret = timer_8_bit_stop(id);
    if (TIMER_ERROR_OK == ret)
    {
        ret = timer_8_bit_get_default_config(&config);
    }
    if (TIMER_ERROR_OK == ret)
    {
        ret = timer_8_bit_write_config(id, &config);
        if (TIMER_ERROR_OK == ret)
        {
            internal_config[id].is_initialised = false;
        }
    }
    return ret;
}


timer_error_t timer_8_bit_start(uint8_t id)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (false == internal_config[id].is_initialised)
    {
        return TIMER_ERROR_NOT_INITIALISED;
    }

    /* This time, set the prescaler to start the timer, unless prescaler is set to NO_CLOCK source */
    *(handle->TCCRB) = (*(handle->TCCRB) & ~CS_MSK) | internal_config[id].prescaler;
    return ret;
}

timer_error_t timer_8_bit_stop(uint8_t id)
{
    timer_error_t ret = check_id(id);
    timer_8_bit_handle_t * handle = &timer_8_bit_static_handle[id];

    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }
    ret = check_handle(handle);
    if(TIMER_ERROR_OK != ret)
    {
        return ret;
    }

    if (false == internal_config[id].is_initialised)
    {
        return TIMER_ERROR_NOT_INITIALISED;
    }

    /* Reset prescaler to NO_CLOCK*/
    *(handle->TCCRB) = (*(handle->TCCRB) & ~CS_MSK) | TIMER8BIT_CLK_NO_CLOCK;
    return ret;
}

timer_error_t timer_8_bit_is_initialised(const uint8_t id, bool * const initialised)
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
