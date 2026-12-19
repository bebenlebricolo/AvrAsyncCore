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

#ifndef TIMEBASE_INTERNAL_HEADER
#define TIMEBASE_INTERNAL_HEADER

#ifdef __cplusplus
extern "C"
{
#endif

#include "config.h"
#include "timebase.h"

typedef struct
{
    timer_arch_t arch;
    uint8_t timer_id;
    struct
    {
        volatile uint16_t programmed;   /**< Accumulator limit shared with the timer ISR */
        volatile uint16_t running;      /**< Running accumulator shared with the timer ISR */
    } accumulator;
    volatile uint16_t tick;             /**< Tick counter shared with the timer ISR */
    volatile bool initialised;          /**< Single-byte lifecycle gate shared with the timer ISR */
} timebase_internal_config_t;

extern timebase_internal_config_t timebase_internal_config[TIMEBASE_MAX_MODULES];

#ifdef __cplusplus
}
#endif

#endif /* TIMEBASE_INTERNAL_HEADER */