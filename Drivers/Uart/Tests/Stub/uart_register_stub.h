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

#ifndef UART_REGISTER_STUB_HEADER
#define UART_REGISTER_STUB_HEADER

#include "config.h"
#include <stddef.h>
#include <stdint.h>
#include "uart_reg.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief mimics one USART peripheral registers (USART0 or USART1)
*/
typedef struct
{
    volatile uint8_t ucsra_reg; /**< USART Control and Status Register A  */
    volatile uint8_t ucsrb_reg; /**< USART Control and Status Register B  */
    volatile uint8_t ucsrc_reg; /**< USART Control and Status Register C  */
    volatile uint8_t ubrrh_reg; /**< USART Baud Rate Register, high part  */
    volatile uint8_t ubrrl_reg; /**< USART Baud Rate Register, low part   */
    volatile uint8_t udr_reg;   /**< USART Data Register                  */
} uart_register_stub_t;

/* Implemented in source file */
extern uart_register_stub_t uart_register_stub[UART_DEVICES_COUNT];

/**
 * @brief resets the entire structure, just like a memset
 * @param[in]   id : index of targeted element
*/
void uart_register_stub_erase(const uint8_t id);

/**
 * @brief initialises given handle to point to actual registers which are stubbed ones
 * @param[in]   id     : index of targeted element
 * @param[out]  handle : handle to be initialised
*/
void uart_register_stub_init_handle(const uint8_t id, uart_handle_t * handle);

#ifdef __cplusplus
}
#endif

#endif /* UART_REGISTER_STUB_HEADER */
