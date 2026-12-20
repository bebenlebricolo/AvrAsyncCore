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
 * @details Configuration and lifecycle API (handle management, unitary set/get, init/reconfigure/deinit)
 * plus the non-blocking transfer layer : uart_write() copies the payload into the internal TX ring buffer
 * which is drained one byte per uart_process() call (polling) or per UDRE interrupt; received bytes are
 * pushed one by one into the RX ring buffer by uart_process() or the RX interrupt and pulled by the
 * application with uart_read()/uart_read_byte().
*/

#include "uart.h"
#include "uart_private.h"

#include <string.h>

#ifdef UNIT_TESTING
    /* Host tests are single-threaded and do not simulate interrupt exclusion. */
    #define UART_ATOMIC_BLOCK(...)
    #define UART_ATOMIC_RESTORESTATE 0U
#else
    #include <util/atomic.h>
    #define UART_ATOMIC_BLOCK ATOMIC_BLOCK
    #define UART_ATOMIC_RESTORESTATE ATOMIC_RESTORESTATE
#endif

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

static inline bool is_tx_active(const uint8_t id)
{
#ifdef UART_IMPLEM_TX
    const uart_internal_state_t * const state = &uart_internal_state[id];
    return (state->state == UART_STATE_TX_BUSY) || (state->tx_buffer.count > 0U);
#else
    (void) id;
    return false;
#endif
}

static inline bool is_char_size_supported(const uart_char_size_t char_size)
{
    switch (char_size)
    {
        case UART_CHAR_SIZE_5_BIT:
        case UART_CHAR_SIZE_6_BIT:
        case UART_CHAR_SIZE_7_BIT:
        case UART_CHAR_SIZE_8_BIT:
            return true;

        default:
            /* 9-bit frames and MPCM need payload support this API does not expose. */
            return false;
    }
}

static inline bool is_parity_supported(const uart_parity_t parity)
{
    return (parity == UART_PARITY_NONE) || (parity == UART_PARITY_EVEN) || (parity == UART_PARITY_ODD);
}

static inline bool is_stop_bits_supported(const uart_stop_bits_t stop_bits)
{
    return (stop_bits == UART_STOP_BITS_1) || (stop_bits == UART_STOP_BITS_2);
}

static inline bool is_config_supported(const uart_config_t * const config)
{
    return is_char_size_supported(config->char_size)
        && is_parity_supported(config->parity)
        && is_stop_bits_supported(config->stop_bits);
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
    /* Divide sequentially : divisor * baudrate could overflow uint32_t and wrap to zero. */
    const uint32_t raw = (F_CPU / divisor) / baudrate;

    /* raw == 0 means the requested baud rate is higher than what the hardware can generate */
    if ((raw == 0U) || (raw > (UART_UBRR_MAX + 1U)))
    {
        return UART_ERROR_INVALID_CONFIG;
    }

    *ubrr = (uint16_t)(raw - 1U);
    return UART_ERROR_OK;
}

static inline bool uart_handles_equal(const uart_handle_t * const first,
                                      const uart_handle_t * const second)
{
    return (first->UCSRA == second->UCSRA) && (first->UCSRB == second->UCSRB)
        && (first->UCSRC == second->UCSRC) && (first->UBRRH == second->UBRRH)
        && (first->UBRRL == second->UBRRL) && (first->UDR == second->UDR);
}

static void uart_write_ubrr(const uart_handle_t * const handle, const uint16_t ubrr)
{
    *handle->UBRRH = (uint8_t)(ubrr >> 8U);
    *handle->UBRRL = (uint8_t)(ubrr & 0xFFU);
}

static uint16_t uart_read_ubrr(const uart_handle_t * const handle)
{
    /* Datasheet 16-bit access rule: reading the low byte first latches the
     * high byte into TEMP; reading high first would return an unrelated TEMP. */
    const uint8_t low = *handle->UBRRL;
    const uint8_t high = *handle->UBRRH & 0x0FU;
    return (uint16_t)(((uint16_t)high << 8U) | low);
}

static void uart_clear_tx_complete(const uart_handle_t * const handle)
{
#ifdef UNIT_TESTING
    /* Flat host registers model the write-1-to-clear flag by clearing the bit. */
    *handle->UCSRA &= (uint8_t)~TXC_MSK;
#else
    *handle->UCSRA |= TXC_MSK;
#endif
}

static void uart_reset_ring_buffers(const uint8_t id)
{
#ifdef UART_IMPLEM_RX
    memset((void *)&uart_internal_state[id].rx_buffer, 0, sizeof(uart_rx_ring_buffer_t));
    uart_internal_state[id].rx_overflow = false;
#endif
#ifdef UART_IMPLEM_TX
    memset((void *)&uart_internal_state[id].tx_buffer, 0, sizeof(uart_tx_ring_buffer_t));
    uart_internal_state[id].tx_complete_pending = false;
#endif
}

#ifdef UART_IMPLEM_TX
/**
 * @brief pushes at most one pending TX byte into UDRn if the data register is empty (UDREn set).
 * When the last byte is handed over to the hardware, UDRIE is disabled. Legacy mode returns to
 * READY immediately; wait_for_txc mode arms TXCIE and waits for the complete frame shift-out.
*/
static void uart_tx_step(const uint8_t id)
{
    uart_internal_state_t * const state = &uart_internal_state[id];
    uart_handle_t * const handle = &state->config.handle;

    if ((state->state == UART_STATE_TX_BUSY) && (state->tx_buffer.count > 0U)
        && ((*handle->UCSRA & UDRE_MSK) != 0U))
    {
        *handle->UDR = state->tx_buffer.buffer[state->tx_buffer.tail];
        if (state->config.wait_for_txc)
        {
            /* Writing UDR does not clear TXC on hardware : discard any stale
             * mid-transfer latch before checking for the final frame completion. */
            uart_clear_tx_complete(handle);
        }
        state->tx_buffer.tail = (uint16_t)((state->tx_buffer.tail + 1U) % UART_TX_BUFFER_SIZE);
        state->tx_buffer.count--;

        if (state->tx_buffer.count == 0U)
        {
            if (state->config.interrupt_enabled)
            {
                *handle->UCSRB &= (uint8_t)~UDRIE_MSK;
            }

            if (state->config.wait_for_txc)
            {
                if (state->config.interrupt_enabled)
                {
                    *handle->UCSRB |= TXCIE_MSK;
                }
                /* Accurate mode stays TX_BUSY until the complete frame shifts out. */
            }
            else
            {
                /* Legacy mode completes when the last byte is loaded into UDR. */
                if (state->tx_complete_callback != 0)
                {
                    state->tx_complete_pending = true;
                }
                state->state = UART_STATE_READY;
            }
        }
    }
}

static void uart_tx_complete_step(const uint8_t id)
{
    uart_internal_state_t * const state = &uart_internal_state[id];
    uart_handle_t * const handle = &state->config.handle;

    if (!state->config.wait_for_txc)
    {
        return;
    }

    if ((state->state == UART_STATE_TX_BUSY) && (state->tx_buffer.count == 0U)
        && ((*handle->UCSRA & TXC_MSK) != 0U))
    {
        uart_clear_tx_complete(handle);
        if (state->config.interrupt_enabled)
        {
            *handle->UCSRB &= (uint8_t)~TXCIE_MSK;
        }
        if (state->tx_complete_callback != 0)
        {
            state->tx_complete_pending = true;
        }
        state->state = UART_STATE_READY;
    }
}
#endif /* UART_IMPLEM_TX */

#ifdef UART_IMPLEM_RX
/**
 * @brief pulls one received byte from UDRn into the RX ring buffer if RXCn is set.
 * Per datasheet §24, the error flags (FE/DOR/UPE) live in UCSRnA and are latched here before
 * reading UDRn (reading UDRn clears RXCn). If the ring is full, the byte is dropped and
 * rx_overflow is set.
*/
static void uart_rx_step(const uint8_t id)
{
    uart_internal_state_t * const state = &uart_internal_state[id];
    uart_handle_t * const handle = &state->config.handle;

    if ((*handle->UCSRA & RXC_MSK) != 0U)
    {
        const uint8_t ucsra = *handle->UCSRA;
        uint8_t flags = 0U;
        if ((ucsra & FE_MSK) != 0U)  { flags |= UART_RX_FLAG_FE;  }
        if ((ucsra & DOR_MSK) != 0U) { flags |= UART_RX_FLAG_DOR; }
        if ((ucsra & UPE_MSK) != 0U) { flags |= UART_RX_FLAG_UPE; }

        const uint8_t byte = *handle->UDR;  /* reading UDRn clears RXCn on real hardware */

        /* Critical: protect the full check and 16-bit head/count updates from
         * the main-context consumer without holding interrupts during UDR access. */
        UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
        {
            if (state->rx_buffer.count < UART_RX_BUFFER_SIZE)
            {
                state->rx_buffer.buffer[state->rx_buffer.head] = byte;
                state->rx_buffer.error_flags[state->rx_buffer.head] = flags;
                state->rx_buffer.head = (uint16_t)((state->rx_buffer.head + 1U) % UART_RX_BUFFER_SIZE);
                state->rx_buffer.count++;
            }
            else
            {
                state->rx_overflow = true;
            }
        }
    }
}
#endif /* UART_IMPLEM_RX */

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
    config->wait_for_txc      = false;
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
    if (is_tx_active(id))
    {
        return UART_ERROR_BUSY;
    }
    if (uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_ALREADY_INITIALISED;
    }

    /* Critical: prevent an ISR from reading a partially copied register handle. */
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        uart_internal_state[id].config.handle = *handle;
    }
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

    if (is_tx_active(id))
    {
        return UART_ERROR_BUSY;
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
    const uint16_t ubrr = uart_read_ubrr(handle);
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

    if (is_tx_active(id))
    {
        return UART_ERROR_BUSY;
    }
    if (!is_char_size_supported(char_size))
    {
        return UART_ERROR_INVALID_CONFIG;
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

    if (is_tx_active(id))
    {
        return UART_ERROR_BUSY;
    }
    if (!is_parity_supported(parity))
    {
        return UART_ERROR_INVALID_CONFIG;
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

    if (is_tx_active(id))
    {
        return UART_ERROR_BUSY;
    }
    if (!is_stop_bits_supported(stop_bits))
    {
        return UART_ERROR_INVALID_CONFIG;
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

    if (is_tx_active(id))
    {
        return UART_ERROR_BUSY;
    }

    /* Changing U2Xn changes the effective baud rate for a given UBRR : validate
     * the new mode before changing hardware or publishing the configuration. */
    uint16_t ubrr = 0U;
    const uart_error_t error = uart_compute_ubrr(uart_internal_state[id].config.baudrate, double_speed, &ubrr);
    if (error != UART_ERROR_OK)
    {
        return error;
    }

    if (double_speed)
    {
        *handle->UCSRA |= U2X_MSK;
    }
    else
    {
        *handle->UCSRA &= (uint8_t)~U2X_MSK;
    }
    uart_write_ubrr(handle, ubrr);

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

    if (is_tx_active(id))
    {
        return UART_ERROR_BUSY;
    }

    if (use_interrupts)
    {
#ifdef UART_IMPLEM_RX
        *handle->UCSRB |= RXCIE_MSK;
#endif
        /* UDRIE and TXCIE are managed dynamically by the TX state machine. */
#ifdef UART_IMPLEM_TX
        *handle->UCSRB &= (uint8_t)~(UDRIE_MSK | TXCIE_MSK);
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

    *use_interrupts = uart_internal_state[id].config.interrupt_enabled;
    return UART_ERROR_OK;
}

/* #############################################################################################
   ######################################## General API ########################################
   ############################################################################################# */

static uart_error_t uart_apply_config(const uint8_t id, const uart_config_t * const config)
{
    const uart_handle_t * const handle = &config->handle;

    /* Validate everything before touching hardware or publishing internal state. */
    if (!is_config_supported(config))
    {
        return UART_ERROR_INVALID_CONFIG;
    }

    uint16_t ubrr = 0U;
    const uart_error_t ubrr_error = uart_compute_ubrr(config->baudrate, config->double_speed, &ubrr);
    if (ubrr_error != UART_ERROR_OK)
    {
        return ubrr_error;
    }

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
    if (config->wait_for_txc)
    {
        uart_clear_tx_complete(handle);
    }
    uart_write_ubrr(handle, ubrr);

    /* Control register B : enable receiver + transmitter, then RX interrupt if requested.
       UDRIE and TXCIE stay off until a transmission needs them. */
    uint8_t ucsrb = RXEN_MSK | TXEN_MSK;
    if (config->interrupt_enabled)
    {
#ifdef UART_IMPLEM_RX
        ucsrb |= RXCIE_MSK;
#endif
    }
    *handle->UCSRB = ucsrb;

    /* Critical: publish the complete configuration and handle as one coherent
     * state against RX/TX interrupts. */
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        uart_internal_state[id].config = *config;
        uart_internal_state[id].state = UART_STATE_READY;
    }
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
    if (!uart_handles_equal(&config->handle, &uart_internal_state[id].config.handle))
    {
        return UART_ERROR_INVALID_CONFIG;
    }
    if (is_tx_active(id))
    {
        return UART_ERROR_BUSY;
    }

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
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }

    /* Disable receiver, transmitter and all interrupt sources */
    *handle->UCSRB = 0U;
    uart_clear_tx_complete(handle);
    *handle->UCSRA = 0U;

    uart_reset_ring_buffers(id);
    /* Critical: publish the deinitialised state and callback removal coherently. */
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        uart_internal_state[id].is_initialised = false;
        uart_internal_state[id].state = UART_STATE_NOT_INITIALISED;
        uart_internal_state[id].tx_complete_callback = 0;
    }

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

    *state = uart_internal_state[id].is_initialised ? (uart_state_t)uart_internal_state[id].state
                                                    : UART_STATE_NOT_INITIALISED;
    return UART_ERROR_OK;
}

uart_error_t uart_set_tx_complete_callback(const uint8_t id, uart_tx_complete_callback_t callback)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }

    /* Critical: keep the function-pointer write atomic against the completion ISR. */
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        uart_internal_state[id].tx_complete_callback = callback;
    }
    return UART_ERROR_OK;
}

#ifdef UART_IMPLEM_TX
static void uart_process_tx_complete(const uint8_t id)
{
    uart_internal_state_t * const state = &uart_internal_state[id];
    uart_tx_complete_callback_t callback = 0;

    /* Critical: consume the pending flag and callback pointer atomically against
     * the completion ISR. The application callback itself runs outside this block. */
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        if (state->tx_complete_pending)
        {
            state->tx_complete_pending = false;
            callback = state->tx_complete_callback;
        }
    }

    if (callback != 0)
    {
        callback();
    }
}
#endif /* UART_IMPLEM_TX */

/* #############################################################################################
   ######################################## Transfer API #######################################
   ############################################################################################# */

uart_error_t uart_process(const uint8_t id)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }

    if (!uart_internal_state[id].config.interrupt_enabled)
    {
#ifdef UART_IMPLEM_RX
        uart_rx_step(id);
#endif
#ifdef UART_IMPLEM_TX
        uart_tx_step(id);
        uart_tx_complete_step(id);
#endif
    }

#ifdef UART_IMPLEM_TX
    /* Interrupt mode only pumps deferred callbacks; polling also advances RX/TX and checks TXC. */
    uart_process_tx_complete(id);
#endif

    return UART_ERROR_OK;
}

#ifdef UART_IMPLEM_TX
uart_error_t uart_write(const uint8_t id, const uint8_t * const buffer, const uint16_t length)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (buffer == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }
    if ((length == 0U) || (length > UART_TX_BUFFER_SIZE))
    {
        return UART_ERROR_INVALID_CONFIG;
    }
    if (is_tx_active(id))
    {
        return UART_ERROR_BUSY;
    }

    uart_internal_state_t * const state = &uart_internal_state[id];

    /* Disable stale completion sources before reusing the ring. */
    *state->config.handle.UCSRB &= (uint8_t)~(UDRIE_MSK | TXCIE_MSK);
    if (state->config.wait_for_txc)
    {
        uart_clear_tx_complete(&state->config.handle);
    }

    /* Copy the payload into the internal TX ring buffer (previous transfer is over, ring is empty) */
    state->tx_buffer.head = 0U;
    state->tx_buffer.tail = 0U;
    state->tx_buffer.count = length;
    memcpy(state->tx_buffer.buffer, buffer, length);
    state->state = UART_STATE_TX_BUSY;

    if (state->config.interrupt_enabled)
    {
        /* The UDRE ISR is the only TX consumer after this re-arm. Calling
         * uart_tx_step here as well could advance the ring twice on stale UDRE. */
        *state->config.handle.UCSRB |= UDRIE_MSK;
    }
    else
    {
        /* Polling context kicks the first byte itself. */
        uart_tx_step(id);
    }

    return UART_ERROR_OK;
}

uart_error_t uart_is_tx_busy(const uint8_t id, bool * const busy)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (busy == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }

    *busy = (uart_internal_state[id].state == UART_STATE_TX_BUSY);
    return UART_ERROR_OK;
}
#endif /* UART_IMPLEM_TX */

#ifdef UART_IMPLEM_RX
static bool uart_rx_consume_byte(const uint8_t id, uint8_t * const byte)
{
    uart_internal_state_t * const state = &uart_internal_state[id];
    bool available = false;

    /* Critical: keep the tail/count RMW coherent with the RX producer. */
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        if (state->rx_buffer.count > 0U)
        {
            *byte = state->rx_buffer.buffer[state->rx_buffer.tail];
            state->rx_buffer.tail = (uint16_t)((state->rx_buffer.tail + 1U) % UART_RX_BUFFER_SIZE);
            state->rx_buffer.count--;
            available = true;
        }
    }

    return available;
}

uart_error_t uart_read(const uint8_t id, uint8_t * const buffer, const uint16_t max_length, uint16_t * const read_count)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if ((buffer == NULL) || (read_count == NULL))
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }

    uart_internal_state_t * const state = &uart_internal_state[id];

    uint16_t n = 0U;
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        n = state->rx_buffer.count;
    }
    if (n > max_length)
    {
        n = max_length;
    }

    for (uint16_t i = 0U; i < n; i++)
    {
        (void) uart_rx_consume_byte(id, &buffer[i]);
    }
    *read_count = n;

    return UART_ERROR_OK;
}

uart_error_t uart_read_byte(const uint8_t id, uint8_t * const byte)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (byte == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }

    if (!uart_rx_consume_byte(id, byte))
    {
        return UART_ERROR_NO_DATA;
    }

    return UART_ERROR_OK;
}

uart_error_t uart_rx_available(const uint8_t id, uint16_t * const count)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (count == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }

    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        *count = uart_internal_state[id].rx_buffer.count;
    }
    return UART_ERROR_OK;
}

uart_error_t uart_flush_rx(const uint8_t id)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }

    uart_internal_state_t * const state = &uart_internal_state[id];
    /* Critical: reset all consumer/producer indices and the overflow latch as
     * one coherent state against a pending RX interrupt. */
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        state->rx_buffer.head = 0U;
        state->rx_buffer.tail = 0U;
        state->rx_buffer.count = 0U;
        state->rx_overflow = false;
    }

    return UART_ERROR_OK;
}

uart_error_t uart_get_rx_error_flags(const uint8_t id, uart_rx_error_flags_t * const flags)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (flags == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }

    const uart_internal_state_t * const state = &uart_internal_state[id];
    bool available = false;
    uint8_t raw = 0U;

    /* Critical: keep the empty check and oldest-flag lookup coherent with RX. */
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        if (state->rx_buffer.count > 0U)
        {
            raw = state->rx_buffer.error_flags[state->rx_buffer.tail];
            available = true;
        }
    }

    if (!available)
    {
        return UART_ERROR_NO_DATA;
    }

    /* Flags latched with the oldest byte still held in the ring buffer */
    flags->frame_error  = (raw & UART_RX_FLAG_FE)  != 0U;
    flags->data_overrun = (raw & UART_RX_FLAG_DOR) != 0U;
    flags->parity_error = (raw & UART_RX_FLAG_UPE) != 0U;

    return UART_ERROR_OK;
}

uart_error_t uart_get_rx_overflow(const uint8_t id, bool * const overflowed)
{
    if (!is_valid_id(id))
    {
        return UART_ERROR_DEVICE_NOT_FOUND;
    }
    if (overflowed == NULL)
    {
        return UART_ERROR_NULL_POINTER;
    }
    if (!uart_internal_state[id].is_initialised)
    {
        return UART_ERROR_NOT_INITIALISED;
    }

    const uart_internal_state_t * const state = &uart_internal_state[id];
    bool overflow = false;
    UART_ATOMIC_BLOCK(UART_ATOMIC_RESTORESTATE)
    {
        overflow = state->rx_overflow;
    }

    *overflowed = overflow;
    return overflow ? UART_ERROR_BUFFER_FULL : UART_ERROR_OK;
}
#endif /* UART_IMPLEM_RX */

/* #############################################################################################
   ######################################## ISR handlers #######################################
   ############################################################################################# */

void uart_isr_rx_handler(const uint8_t id)
{
    if (is_valid_id(id) && uart_internal_state[id].is_initialised)
    {
#ifdef UART_IMPLEM_RX
        uart_rx_step(id);
#endif
    }
}

void uart_isr_udre_handler(const uint8_t id)
{
    if (is_valid_id(id) && uart_internal_state[id].is_initialised)
    {
#ifdef UART_IMPLEM_TX
        uart_tx_step(id);
#endif
    }
}

void uart_isr_tx_handler(const uint8_t id)
{
    if (is_valid_id(id) && uart_internal_state[id].is_initialised)
    {
#ifdef UART_IMPLEM_TX
        uart_tx_complete_step(id);
#endif
    }
}

#ifdef UNIT_TESTING
void uart_driver_reset_memory(void)
{
    memset((void *)uart_internal_state, 0, sizeof(uart_internal_state));
}
#endif /* UNIT_TESTING */
