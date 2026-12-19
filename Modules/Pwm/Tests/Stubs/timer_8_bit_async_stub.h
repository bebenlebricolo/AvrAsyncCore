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

#ifndef TIMER_8_BIT_ASYNC_STUB_HEADER
#define TIMER_8_BIT_ASYNC_STUB_HEADER

#ifdef __cplusplus
extern "C"
{
#endif

#include "timer_8_bit_async.h"
#define TIMER_8_BIT_ASYNC_STUB_MAX_INSTANCES (2U)

typedef struct
{
    bool initialised;
    bool started;
    uint8_t counter;
    uint8_t ocra;
    uint8_t ocrb;
    uint32_t accumulator;
    timer_8_bit_async_prescaler_selection_t prescaler;
    timer_8_bit_async_config_t driver_config;
    timer_8_bit_async_waveform_generation_t waveform;
    timer_8_bit_async_compare_output_mode_t compA;
    timer_8_bit_async_compare_output_mode_t compB;
    timer_8_bit_async_force_compare_config_t force_comp;
    timer_8_bit_async_interrupt_config_t it_config;
} timer_8_bit_async_stub_configuration_t;

void timer_8_bit_async_stub_set_next_parameters(const timer_8_bit_async_prescaler_selection_t prescaler, const uint8_t ocra, const uint32_t accumulator);
void timer_8_bit_async_stub_set_initialised(const bool initialised);
void timer_8_bit_async_stub_reset(void);
timer_8_bit_async_stub_configuration_t* timer_8_bit_async_stub_get_config(void);
timer_8_bit_async_stub_configuration_t* timer_8_bit_async_stub_get_config_for(const uint8_t id);

#ifdef __cplusplus
}
#endif


#endif /* TIMER_8_BIT_ASYNC_STUB_HEADER */