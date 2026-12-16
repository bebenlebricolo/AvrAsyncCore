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

/**
 * @brief Asynchronous, cooperative UART/USART driver for ATmega328PB (datasheet §24).
 * @details This file currently implements the configuration and lifecycle API (handle management,
 * unitary set/get, init/reconfigure/deinit). The non-blocking transfer state machine (uart_write/uart_read,
 * uart_process and ISR handlers) is built on top of this base.
*/

#include "uart.h"
#include "uart_private.h"

#include <string.h>

/* Default configuration values */
#define UART_DEFAULT_BAUDRATE   9600UL

/* Baud rate generator divisor depends on the double speed mode (datasheet §24.4) */
#define UART_BAUD_DIVIDER_NORMAL        16UL
#define UART_BAUD_DIVIDER_DOUBLE_SPEED  8UL

uart_internal_state_t uart_internal_state[UART_DEVICES_COUNT] = {0};

/* #############################################################################################
   ######################################## Local helpers ######################################
   ############################################################################################# */

static inline bool is_valid_id(const uint8_t id)
{
    return id < UART_DEVICES_COUNT;
}

static inline bool is_handle_initialised(const uart_handle_t * const handle)
{
    return (handle->UCSRA != 0) && (handle->UCSRB != 0) && (handle->UCSRC != 0)
        && (handle->UBRRH != 0) && (handle->UBRRL != 0) && (handle->UDR != 0);
}

/**
 * @brief computes the 12-bit UBRR value for a given baud rate (datasheet §24.4, internal clock generation)
 * UBRR = fOSC / (divisor * BAUD) - 1, with divisor = 16 (normal) or 8 (double speed U2Xn = 1)
*/
static uart_error_t uart_compute_ubrr(const uint32_t baudrate, const bool double_speed, uint16_t * const ubrr)
{
    if (baudrate == 0U)
    {
        return UART_ERROR_INVALID_CONFIG;
    }

    const uint32_t divisor = double_speed ? UART_BAUD_DIVIDER_DOUBLE_SPEED : UART_BAUD_DIVIDER_NORMAL;
    const uint32_t raw = F_CPU / (divisor * baudrate);

    /* raw == 0 means the requested baud rate is higher than what the hardware can generate */
    if ((raw == 0U) || (raw > (UART_UBRR_MAX + 1U)))
    {
        return UART_ERROR_INVALID_CONFIG;
    }

    *ubrr = (uint16_t)(raw - 1U);
    return UART_ERROR_OK;
}

static void uart_write_ubrr(const uart_handle_t * const handle, const uint16_t ubrr)
{
    *handle->UBRRH = (uint8_t)(ubrr >> 8U);
    *handle->UBRRL = (uint8_t)(ubrr & 0xFFU);
}

static void uart_reset_ring_buffers(const uint8_t id)
{
#ifdef UART_IMPLEM_RX
    memset((void *)&uart_internal_state[id].rx_buffer, 0, sizeof(uart_rx_ring_buffer_t));
#endif
#ifdef UART_IMPLEM_TX
    memset((void *)&uart_internal_state[id].tx_buffer, 0, sizeof(uart_tx_ring_buffer_t));
#endif
}

/* #############################################################################################
   ######################################## Configuration API ##################################
   ############################################################################################# */

uart_error_t uart_get_default_config(uart_config_t * const config)
{
    if (config == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }

    config->baudrate          = UART_DEFAULT_BAUDRATE;
    config->char_size         = UART_CHAR_SIZE_8_BIT;
    config->parity            = UART_PARITY_NONE;
    config->stop_bits         = UART_STOP_BITS_1;
    config->double_speed      = false;
    config->interrupt_enabled = false;
    memset(&config->handle, 0, sizeof(uart_handle_t));

    return UART_ERROR_OK;
}

uart_error_t uart_set_handle(const uint8_t id, uart_handle_t const * const handle)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (handle == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    uart_internal_state[id].config.handle = *handle;
    return UART_ERROR_OK;
}

uart_error_t uart_get_handle(const uint8_t id, uart_handle_t * const handle)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (handle == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }

    *handle = uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    return UART_ERROR_OK;
}

/* #############################################################################################
   ######################################## Single shot registers manipulators #################
   ############################################################################################# */

uart_error_t uart_set_baudrate(const uint8_t id, const uint32_t baudrate)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }

    uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    /* UBRR depends on the current U2Xn setting : read it back from hardware */
    const bool double_speed = (*handle->UCSRA & U2X_MSK) != 0U;

    uint16_t ubrr = 0U;
    const uart_error_t error = uart_compute_ubrr(baudrate, double_speed, &ubrr);
    if (error != UART_ERROR_OK)
    {
        return error;
    }

    uart_write_ubrr(handle, ubrr);
    uart_internal_state[id].config.baudrate = baudrate;

    return UART_ERROR_OK;
}

uart_error_t uart_get_baudrate(const uint8_t id, uint32_t * const baudrate)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (baudrate == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }

    const uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    /* Recompute the effective baud rate from the programmed UBRR and U2Xn (datasheet §24.4) */
    const uint16_t ubrr = (uint16_t)(((*handle->UBRRH & 0x0FU) << 8U) | *handle->UBRRL);
    const uint32_t divisor = ((*handle->UCSRA & U2X_MSK) != 0U) ? UART_BAUD_DIVIDER_DOUBLE_SPEED
                                                                : UART_BAUD_DIVIDER_NORMAL;
    *baudrate = F_CPU / (divisor * ((uint32_t)ubrr + 1U));

    return UART_ERROR_OK;
}

uart_error_t uart_set_character_size(const uint8_t id, const uart_char_size_t char_size)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }

    uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    /* UCSZn[2:0] is split across UCSRnB.UCSZn2 (bit 2) and UCSRnC.UCSZn[1:0] (bits 2:1) */
    const uint8_t ucsz = (uint8_t)char_size & 0x7U;

    *handle->UCSRC = (uint8_t)((*handle->UCSRC & (uint8_t)~UCSZ_MSK) | ((ucsz & 0x3U) << UCSZ0_BIT));
    if ((ucsz & 0x4U) != 0U)
    {
        *handle->UCSRB |= UCSZ2_MSK;
    }
    else
    {
        *handle->UCSRB &= (uint8_t)~UCSZ2_MSK;
    }

    uart_internal_state[id].config.char_size = char_size;
    return UART_ERROR_OK;
}

uart_error_t uart_get_character_size(const uint8_t id, uart_char_size_t * const char_size)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (char_size == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }

    const uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    const uint8_t ucsz = (uint8_t)(((*handle->UCSRC & UCSZ_MSK) >> UCSZ0_BIT)
                                 | ((*handle->UCSRB & UCSZ2_MSK) != 0U ? 0x4U : 0x0U));
    *char_size = (uart_char_size_t)ucsz;

    return UART_ERROR_OK;
}

uart_error_t uart_set_parity(const uint8_t id, const uart_parity_t parity)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }

    uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    *handle->UCSRC = (uint8_t)((*handle->UCSRC & (uint8_t)~UPM_MSK) | (((uint8_t)parity << UPM0_BIT) & UPM_MSK));
    uart_internal_state[id].config.parity = parity;

    return UART_ERROR_OK;
}

uart_error_t uart_get_parity(const uint8_t id, uart_parity_t * const parity)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (parity == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }

    const uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    *parity = (uart_parity_t)((*handle->UCSRC & UPM_MSK) >> UPM0_BIT);
    return UART_ERROR_OK;
}

uart_error_t uart_set_stop_bits(const uint8_t id, const uart_stop_bits_t stop_bits)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }

    uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    if (stop_bits == UART_STOP_BITS_2)
    {
        *handle->UCSRC |= USBS_MSK;
    }
    else
    {
        *handle->UCSRC &= (uint8_t)~USBS_MSK;
    }

    uart_internal_state[id].config.stop_bits = stop_bits;
    return UART_ERROR_OK;
}

uart_error_t uart_get_stop_bits(const uint8_t id, uart_stop_bits_t * const stop_bits)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (stop_bits == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }

    const uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    *stop_bits = ((*handle->UCSRC & USBS_MSK) != 0U) ? UART_STOP_BITS_2 : UART_STOP_BITS_1;
    return UART_ERROR_OK;
}

uart_error_t uart_set_double_speed(const uint8_t id, const bool double_speed)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }

    uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    if (double_speed)
    {
        *handle->UCSRA |= U2X_MSK;
    }
    else
    {
        *handle->UCSRA &= (uint8_t)~U2X_MSK;
    }

    /* Changing U2Xn changes the effective baud rate for a given UBRR : recompute it from the stored baud rate */
    uint16_t ubrr = 0U;
    if (uart_compute_ubrr(uart_internal_state[id].config.baudrate, double_speed, &ubrr) == UART_ERROR_OK)
    {
        uart_write_ubrr(handle, ubrr);
    }

    uart_internal_state[id].config.double_speed = double_speed;
    return UART_ERROR_OK;
}

uart_error_t uart_get_double_speed(const uint8_t id, bool * const double_speed)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (double_speed == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }

    const uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    *double_speed = (*handle->UCSRA & U2X_MSK) != 0U;
    return UART_ERROR_OK;
}

uart_error_t uart_set_interrupt_mode(const uint8_t id, const bool use_interrupts)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }

    uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    if (use_interrupts)
    {
#ifdef UART_IMPLEM_RX
        *handle->UCSRB |= RXCIE_MSK;
#endif
#ifdef UART_IMPLEM_TX
        *handle->UCSRB |= UDRIE_MSK;
#endif
    }
    else
    {
        *handle->UCSRB &= (uint8_t)~(RXCIE_MSK | UDRIE_MSK | TXCIE_MSK);
    }

    uart_internal_state[id].config.interrupt_enabled = use_interrupts;
    return UART_ERROR_OK;
}

uart_error_t uart_get_interrupt_mode(const uint8_t id, bool * const use_interrupts)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (use_interrupts == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }

    const uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    *use_interrupts = (*handle->UCSRB & (RXCIE_MSK | UDRIE_MSK)) != 0U;
    return UART_ERROR_OK;
}

/* #############################################################################################
   ######################################## General API ########################################
   ############################################################################################# */

static uart_error_t uart_apply_config(const uint8_t id, const uart_config_t * const config)
{
    uart_handle_t * const handle = &uart_internal_state[id].config.handle;

    /* Frame format : asynchronous USART mode (UMSELn = 00, MSPIM out of scope), no clock polarity */
    uint8_t ucsrc = (uint8_t)(((uint8_t)config->char_size & 0x3U) << UCSZ0_BIT)
                  | (uint8_t)(((uint8_t)config->parity << UPM0_BIT) & UPM_MSK)
                  | (config->stop_bits == UART_STOP_BITS_2 ? USBS_MSK : 0U);
    *handle->UCSRC = ucsrc;

    /* Character size MSB (9-bit frames) */
    if (((uint8_t)config->char_size & 0x4U) != 0U)
    {
        *handle->UCSRB |= UCSZ2_MSK;
    }
    else
    {
        *handle->UCSRB &= (uint8_t)~UCSZ2_MSK;
    }

    /* Status register A : only U2Xn is configurable here, MPCM stays off */
    *handle->UCSRA = config->double_speed ? U2X_MSK : 0U;

    /* Baud rate */
    uint16_t ubrr = 0U;
    const uart_error_t ubrr_error = uart_compute_ubrr(config->baudrate, config->double_speed, &ubrr);
    if (ubrr_error != UART_ERROR_OK)
    {
        return ubrr_error;
    }
    uart_write_ubrr(handle, ubrr);

    /* Control register B : enable receiver + transmitter, then interrupt sources if requested */
    uint8_t ucsrb = RXEN_MSK | TXEN_MSK;
    if (config->interrupt_enabled)
    {
#ifdef UART_IMPLEM_RX
        ucsrb |= RXCIE_MSK;
#endif
#ifdef UART_IMPLEM_TX
        ucsrb |= UDRIE_MSK;
#endif
    }
    *handle->UCSRB = ucsrb;

    uart_internal_state[id].config = *config;
    uart_internal_state[id].state = UART_STATE_READY;
    return UART_ERROR_OK;
}

uart_error_t uart_init(const uint8_t id, const uart_config_t * const config)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (config == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_ALREADY_INITIALISED;
    }
    if (!is_handle_initialised(&config->handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    /* Take ownership of the provided handle before applying the rest of the configuration */
    uart_internal_state[id].config.handle = config->handle;

    const uart_error_t error = uart_apply_config(id, config);
    if (error != UART_ERROR_OK)
    {
        return error;
    }

    uart_reset_ring_buffers(id);
    uart_internal_state[id].is_initialised = true;
    return UART_ERROR_OK;
}

uart_error_t uart_reconfigure(const uint8_t id, const uart_config_t * const config)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (config == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }
    if (!is_handle_initialised(&config->handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    uart_internal_state[id].config.handle = config->handle;
    return uart_apply_config(id, config);
}

uart_error_t uart_deinit(const uint8_t id)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }

    uart_handle_t * const handle = &uart_internal_state[id].config.handle;
    if (!is_handle_initialised(handle))
    {
        return UART_ERROR_NULL_HANDLE;
    }

    /* Disable receiver, transmitter and all interrupt sources */
    *handle->UCSRB = 0U;
    *handle->UCSRA = 0U;

    uart_reset_ring_buffers(id);
    uart_internal_state[id].is_initialised = false;
    uart_internal_state[id].state = UART_STATE_NOT_INITIALISED;
    uart_internal_state[id].tx_complete_callback = 0;

    return UART_ERROR_OK;
}

uart_error_t uart_get_state(const uint8_t id, uart_state_t * const state)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (state == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }

    *state = uart_internal_state[id].is_initialised ? uart_internal_state[id].state
                                                    : UART_STATE_NOT_INITIALISED;
    return UART_ERROR_OK;
}

uart_error_t uart_set_tx_complete_callback(const uint8_t id, uart_tx_complete_callback_t callback)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }

    uart_internal_state[id].tx_complete_callback = callback;
    return UART_ERROR_OK;
}

#ifdef UNIT_TESTING
void uart_driver_reset_memory(void)
{
    memset((void *)uart_internal_state, 0, sizeof(uart_internal_state));
}
#endif /* UNIT_TESTING */
