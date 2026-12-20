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
 * @brief UART driver internal data structures.
 * @warning This header is NOT meant to be used by application code. It exposes the driver's
 * internal state so that host-side unit tests (UNIT_TESTING) can inspect it down to register level.
*/
#ifndef UART_PRIVATE_HEADER
#define UART_PRIVATE_HEADER

#include "uart.h"

/* Expose this API to C++ code without name mangling */
#ifdef __cplusplus
extern "C"
{
#endif /* __cplusplus */

/* Per-byte latched reception error flags (packed in one uint8_t, aligned with the RX ring buffer) */
#define UART_RX_FLAG_FE   0x01U    /**< Frame error (UCSRnA.FE)    */
#define UART_RX_FLAG_DOR  0x02U    /**< Data overrun (UCSRnA.DOR)  */
#define UART_RX_FLAG_UPE  0x04U    /**< Parity error (UCSRnA.UPE)  */

/**
 * @brief internal receive ring buffer : filled by RX ISR/uart_process(), drained by application
*/
typedef struct
{
    uint8_t buffer[UART_RX_BUFFER_SIZE];        /**< storage                                        */
    uint8_t error_flags[UART_RX_BUFFER_SIZE];   /**< FE/DOR/UPE flags latched per received byte     */
    volatile uint16_t head;                     /**< index of the next byte to be written (producer) */
    volatile uint16_t tail;                     /**< index of the next byte to be read (consumer)   */
    volatile uint16_t count;                    /**< number of bytes currently held in the buffer   */
} uart_rx_ring_buffer_t;

/**
 * @brief internal transmit ring buffer : filled by uart_write(), drained by UDRE ISR/uart_process()
*/
typedef struct
{
    uint8_t buffer[UART_TX_BUFFER_SIZE];    /**< storage                                        */
    volatile uint16_t head;                 /**< index of the next byte to be written (producer) */
    volatile uint16_t tail;                 /**< index of the next byte to be read (consumer)   */
    volatile uint16_t count;                /**< number of bytes currently held in the buffer   */
} uart_tx_ring_buffer_t;

/**
 * @brief per-instance internal state of the UART driver
*/
typedef struct
{
    volatile bool is_initialised;   /**< Determines whether this instance has been initialised or not         */
    volatile uint8_t state;         /**< UART_STATE_* value, byte-wide for atomic AVR reads/writes            */
    uart_config_t config;           /**< Copy of the configuration last applied to this instance               */
    uart_tx_complete_callback_t volatile tx_complete_callback; /**< Application callback fired when a transmission completes  */
#ifdef UART_IMPLEM_RX
    uart_rx_ring_buffer_t rx_buffer;    /**< Receive ring buffer                                           */
    volatile bool rx_overflow;          /**< Set when a received byte was dropped because the ring was full */
#endif
#ifdef UART_IMPLEM_TX
    uart_tx_ring_buffer_t tx_buffer;    /**< Transmit ring buffer                                          */
    volatile bool tx_complete_pending;  /**< Completion notification waiting for main-context uart_process() */
#endif
} uart_internal_state_t;

extern uart_internal_state_t uart_internal_state[UART_DEVICES_COUNT];

#ifdef UNIT_TESTING
/**
 * @brief resets the whole driver internal memory (test-dedicated function)
*/
void uart_driver_reset_memory(void);
#endif /* UNIT_TESTING */

/* Expose this API to C++ code without name mangling */
#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* UART_PRIVATE_HEADER */
