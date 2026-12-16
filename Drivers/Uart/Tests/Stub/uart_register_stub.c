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

#include "uart_register_stub.h"

#include <string.h>

uart_register_stub_t uart_register_stub[UART_DEVICES_COUNT];

void uart_register_stub_erase(const uint8_t id)
{
    if (id < UART_DEVICES_COUNT)
    {
        memset((void *)&uart_register_stub[id], 0, sizeof(uart_register_stub_t));
    }
}

void uart_register_stub_init_handle(const uint8_t id, uart_handle_t * handle)
{
    if ((id < UART_DEVICES_COUNT) && (handle != NULL))
    {
        handle->UCSRA = &uart_register_stub[id].ucsra_reg;
        handle->UCSRB = &uart_register_stub[id].ucsrb_reg;
        handle->UCSRC = &uart_register_stub[id].ucsrc_reg;
        handle->UBRRH = &uart_register_stub[id].ubrrh_reg;
        handle->UBRRL = &uart_register_stub[id].ubrrl_reg;
        handle->UDR   = &uart_register_stub[id].udr_reg;
    }
}
