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

#ifndef TIMER_16_BIT_STUB_HEADER
#define TIMER_16_BIT_STUB_HEADER

#ifdef __cplusplus
extern "C"
{
#endif

#include "timer_16_bit.h"
#define TIMER_16_BIT_STUB_MAX_INSTANCES (1U)

void timer_16_bit_stub_set_next_parameters(const timer_16_bit_prescaler_selection_t prescaler, const uint16_t ocra, const uint32_t accumulator);
void timer_16_bit_stub_set_initialised(const bool initialised);
void timer_16_bit_stub_set_compute_error(const timer_error_t error);
void timer_16_bit_stub_set_stop_error(const timer_error_t error);
uint8_t timer_16_bit_stub_get_stop_count(void);
void timer_16_bit_stub_reset(void);
#ifdef __cplusplus
}
#endif


#endif /* TIMER_16_BIT_STUB_HEADER */