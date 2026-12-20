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
 * @details Supports both hardware instances (USART0 / USART1) through the same handle-based pattern as Drivers/I2c.
 * Transfers are non-blocking : transmit relies on an internal buffer drained either by uart_process()
 * (polling workflow) or by the UDRE interrupt (interrupt workflow), receive relies on a ring buffer
 * filled either by uart_isr_rx_handler() or by uart_process() and drained by the application.
 * MSPIM mode (datasheet §25) and 9-bit/MPCM frames are out of scope. Configurations requesting
 * 9-bit frames are rejected with UART_ERROR_INVALID_CONFIG because the payload API transports 8-bit bytes.
*/
#ifndef UART_HEADER
#define UART_HEADER

#include <stdint.h>
#include <stdbool.h>
#include "uart_reg.h"
#include "config.h"

/* Expose this API to C++ code without name mangling */
#ifdef __cplusplus
extern "C"
{
#endif /* __cplusplus */

/* Number of USART instances handled by this driver. ATmega328PB provides two (USART0, USART1) */
#ifndef UART_DEVICES_COUNT
    #warning "UART_DEVICES_COUNT is not defined, defaulting to 2 (USART0 + USART1 of ATmega328PB). Please add #define UART_DEVICES_COUNT in config.h"
    #define UART_DEVICES_COUNT 2U
#endif

/* CPU clock is required to compute UBRR from the requested baud rate (datasheet §24.4) */
#ifndef F_CPU
    #warning "F_CPU is not defined, defaulting to 8MHz. Please define F_CPU (e.g. via CMake add_compile_definitions) to get accurate baud rates"
    #define F_CPU (8000000UL)
#endif

/* Size of the internal receive ring buffer, in bytes (filled by RX interrupt/process, drained by application) */
#ifndef UART_RX_BUFFER_SIZE
    #define UART_RX_BUFFER_SIZE (32U)
#endif

/* Size of the internal transmit buffer, in bytes (filled by uart_write, drained by UDRE interrupt/process) */
#ifndef UART_TX_BUFFER_SIZE
    #define UART_TX_BUFFER_SIZE (32U)
#endif

// Available compilation defines to help reduce driver size :
// UART_IMPLEM_FULL_DRIVER   /**< Implements the whole driver (tx + rx)  */
// UART_IMPLEM_TX            /**< Implements only the transmit half      */
// UART_IMPLEM_RX            /**< Implements only the receive half       */

// Checks if no implementation is selected and in case not, defaults to full implementation
#if !defined(UART_IMPLEM_FULL_DRIVER) && !defined(UART_IMPLEM_TX) && !defined(UART_IMPLEM_RX)
#pragma message("No implementation for the UART driver was specified, defaults to Full implementation (see uart.h file)")
#define UART_IMPLEM_FULL_DRIVER
#endif

// Sets all implementation preprocessor flags
#ifdef UART_IMPLEM_FULL_DRIVER
#define UART_IMPLEM_TX
#define UART_IMPLEM_RX
#endif

/* #############################################################################################
   ######################################## Data types #########################################
   ############################################################################################# */

/**
 * @brief generic structure used to handle common UART functions returned
*/
typedef enum
{
    UART_ERROR_OK,                  /**< Operation is successful                                                        */
    UART_ERROR_IMPLEM_DISABLED,     /**< This function is not compiled in (see UART_IMPLEM_* defines)                  */
    UART_ERROR_NULL_POINTER,        /**< One or more input pointer is set to NULL                                       */
    UART_ERROR_NULL_HANDLE,         /**< Given handle is not initialised with real register addresses                   */
    UART_ERROR_DEVICE_NOT_FOUND,    /**< Given instance id is out of range (>= UART_DEVICES_COUNT)                      */
    UART_ERROR_NOT_INITIALISED,     /**< Driver instance is not initialised, call uart_init() first                     */
    UART_ERROR_ALREADY_INITIALISED, /**< Driver instance is already initialised, use uart_reconfigure() instead         */
    UART_ERROR_INVALID_CONFIG,      /**< Given configuration is not applicable (e.g. baud rate out of UBRR range)      */
    UART_ERROR_BUSY,                /**< A transmit operation is ongoing on this instance, retry later                  */
    UART_ERROR_NO_DATA,             /**< No data available in the receive ring buffer                                    */
    UART_ERROR_BUFFER_FULL,         /**< Internal buffer is full, data was dropped                                       */
} uart_error_t;

/**
 * @brief number of data bits per frame (datasheet §24, UCSZn[2:0])
 * @details Values map directly onto the UCSZn[1:0] bit field of UCSRnC, the 9-bit mode sets UCSZn2 in UCSRnB
*/
typedef enum
{
    UART_CHAR_SIZE_5_BIT = 0x0, /**< 5 data bits  (UCSZn = 000) */
    UART_CHAR_SIZE_6_BIT = 0x1, /**< 6 data bits  (UCSZn = 001) */
    UART_CHAR_SIZE_7_BIT = 0x2, /**< 7 data bits  (UCSZn = 010) */
    UART_CHAR_SIZE_8_BIT = 0x3, /**< 8 data bits  (UCSZn = 011) */
    UART_CHAR_SIZE_9_BIT = 0x7, /**< 9 data bits (UCSZn = 111), rejected as unsupported by this payload API */
} uart_char_size_t;

/**
 * @brief parity mode (datasheet §24, UPMn[1:0])
 * @details Values map directly onto the UPMn[1:0] bit field of UCSRnC (01 is reserved by hardware)
*/
typedef enum
{
    UART_PARITY_NONE = 0x0, /**< Parity disabled (UPMn = 00) */
    UART_PARITY_EVEN = 0x2, /**< Even parity     (UPMn = 10) */
    UART_PARITY_ODD  = 0x3, /**< Odd parity      (UPMn = 11) */
} uart_parity_t;

/**
 * @brief number of stop bits per frame (datasheet §24, USBSn)
 * @details Values map directly onto the USBSn bit of UCSRnC
*/
typedef enum
{
    UART_STOP_BITS_1 = 0x0, /**< 1 stop bit (USBSn = 0) */
    UART_STOP_BITS_2 = 0x1, /**< 2 stop bits (USBSn = 1) */
} uart_stop_bits_t;

/**
 * @brief basic UART peripheral state
*/
typedef enum
{
    UART_STATE_NOT_INITIALISED, /**< Driver instance is not initialised                       */
    UART_STATE_READY,           /**< Initialised, enabled and idle (no transmission ongoing) */
    UART_STATE_TX_BUSY,         /**< A non-blocking transmission is ongoing                   */
} uart_state_t;

/**
 * @brief reception error flags, as reported by UCSRnA (FE / DOR / UPE).
 * @details Per datasheet §24, those flags must be read from UCSRnA before reading UDRn,
 * the driver samples them together with each received byte.
*/
typedef struct
{
    bool frame_error;   /**< FE  : stop bit of received frame was read as 0            */
    bool data_overrun;  /**< DOR : UDRn was not read before the next frame completed   */
    bool parity_error;  /**< UPE : received frame had a parity error                   */
} uart_rx_error_flags_t;

/**
 * @brief gives exhaustive configuration needed by UART driver
*/
typedef struct
{
    uint32_t baudrate;          /**< Baud rate in bits per second, converted to UBRR using F_CPU (datasheet §24.4) */
    uart_char_size_t char_size; /**< Number of data bits per frame (5 to 8 supported; 9-bit rejected)          */
    uart_parity_t parity;       /**< Parity mode                                                               */
    uart_stop_bits_t stop_bits; /**< Number of stop bits                                                       */
    bool double_speed;          /**< Sets U2Xn : doubles the baud rate for a given UBRR (async mode only)      */
    bool interrupt_enabled;     /**< Use the interrupt-based workflow (RX ISR always, UDRE ISR while transmitting)
                                     or polling via uart_process(). UDRIE is managed dynamically by the driver
                                     and only enabled while a transmission is ongoing */
    uart_handle_t handle;       /**< Handle which will be used to effectively interact with peripheral         */
    bool wait_for_txc;          /**< false: legacy READY after the last UDR load; true: wait for TXC frame completion.
                                     True requires ISR(USARTn_TX_vect) in interrupt mode and uart_process() for callbacks.
                                     Trailing field preserves positional initializers of earlier config versions. */
} uart_config_t;

/**
 * @brief callback fired when a non-blocking transmission (uart_write) completes.
 * @details Registered per instance with uart_set_tx_complete_callback(). The callback is always
 * invoked by uart_process() in main-loop context, never by an ISR or inside uart_write(). It may
 * call uart_write() to chain another transfer, but must not call uart_process() recursively.
 * Notifications coalesce if a new transfer completes before the application pumps the previous one.
*/
typedef void (*uart_tx_complete_callback_t)(void);

/* #############################################################################################
   ######################################## Configuration API ##################################
   ############################################################################################# */

/**
 * @brief gets a default configuration for UART driver (9600 bauds, 8 data bits, no parity, 1 stop bit,
 * normal speed, polling mode), with non initialised handle (you have to manually input right register addresses)
 * @param[out]  config  : default configuration output
 * @return uart_error_t :
 *      UART_ERROR_OK           : Operation succeeded
 *      UART_ERROR_NULL_POINTER : Uninitialised pointer parameter
*/
uart_error_t uart_get_default_config(uart_config_t * const config);

/**
 * @brief sets the selected instance USART registers handle
 * @param[in]   id      : selected UART driver instance to be configured
 * @param[in]   handle  : contains pointers to hardware registers
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE      : Given handle is not initialised with real addresses
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_BUSY             : A transmission is ongoing, configuration is locked
 *      UART_ERROR_ALREADY_INITIALISED : Handle is wired; deinit before replacing it
*/
uart_error_t uart_set_handle(const uint8_t id, uart_handle_t const * const handle);

/**
 * @brief copies internal handle to given output object
 * @param[in]   id      : selected UART driver instance to be configured
 * @param[out]  handle  : contains pointers to hardware registers
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
*/
uart_error_t uart_get_handle(const uint8_t id, uart_handle_t * const handle);

/* #############################################################################################
   ######################################## Single shot registers manipulators #################
   ############################################################################################# */

/**
 * @brief sets the baud rate of selected UART instance (converted to UBRRn using F_CPU and the current double speed setting)
 * @note UBRR is truncated toward zero; use uart_get_baudrate() to inspect the effective rate and its error.
 * @param[in]   id       : selected UART driver instance to be configured
 * @param[in]   baudrate : baud rate in bits per second
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_BUSY             : A transmission is ongoing, configuration is locked
 *      UART_ERROR_INVALID_CONFIG   : Given baud rate cannot be represented with a 12-bit UBRR at F_CPU
*/
uart_error_t uart_set_baudrate(const uint8_t id, const uint32_t baudrate);

/**
 * @brief reads the configured baud rate of selected UART instance (in bits per second)
 * @param[in]    id       : selected UART driver instance to be configured
 * @param[out]   baudrate : baud rate in bits per second
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
*/
uart_error_t uart_get_baudrate(const uint8_t id, uint32_t * const baudrate);

/**
 * @brief sets the character size (number of data bits per frame) of selected UART instance
 * @param[in]   id        : selected UART driver instance to be configured
 * @param[in]   char_size : number of data bits per frame (5 to 8; 9-bit and unknown values are rejected)
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_BUSY             : A transmission is ongoing, configuration is locked
 *      UART_ERROR_INVALID_CONFIG   : Unsupported or unknown character size
*/
uart_error_t uart_set_character_size(const uint8_t id, const uart_char_size_t char_size);

/**
 * @brief reads the character size of selected UART instance from hardware registers
 * @param[in]    id        : selected UART driver instance to be configured
 * @param[out]   char_size : number of data bits per frame
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
*/
uart_error_t uart_get_character_size(const uint8_t id, uart_char_size_t * const char_size);

/**
 * @brief sets the parity mode of selected UART instance
 * @param[in]   id     : selected UART driver instance to be configured
 * @param[in]   parity : parity mode (none / even / odd)
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_BUSY             : A transmission is ongoing, configuration is locked
 *      UART_ERROR_INVALID_CONFIG   : Unknown parity mode
*/
uart_error_t uart_set_parity(const uint8_t id, const uart_parity_t parity);

/**
 * @brief reads the parity mode of selected UART instance from hardware registers
 * @param[in]    id     : selected UART driver instance to be configured
 * @param[out]   parity : parity mode
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
*/
uart_error_t uart_get_parity(const uint8_t id, uart_parity_t * const parity);

/**
 * @brief sets the number of stop bits of selected UART instance
 * @param[in]   id        : selected UART driver instance to be configured
 * @param[in]   stop_bits : number of stop bits (1 or 2)
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_BUSY             : A transmission is ongoing, configuration is locked
 *      UART_ERROR_INVALID_CONFIG   : Unknown stop-bit configuration
*/
uart_error_t uart_set_stop_bits(const uint8_t id, const uart_stop_bits_t stop_bits);

/**
 * @brief reads the number of stop bits of selected UART instance from hardware registers
 * @param[in]    id        : selected UART driver instance to be configured
 * @param[out]   stop_bits : number of stop bits
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
*/
uart_error_t uart_get_stop_bits(const uint8_t id, uart_stop_bits_t * const stop_bits);

/**
 * @brief sets the double speed (U2Xn) bit of selected UART instance
 * @param[in]   id            : selected UART driver instance to be configured
 * @param[in]   double_speed  : true to enable double speed asynchronous mode
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_BUSY             : A transmission is ongoing, configuration is locked
 *      UART_ERROR_INVALID_CONFIG   : Stored baud rate cannot be represented in the requested speed mode
*/
uart_error_t uart_set_double_speed(const uint8_t id, const bool double_speed);

/**
 * @brief reads the double speed (U2Xn) bit of selected UART instance from hardware registers
 * @param[in]    id            : selected UART driver instance to be configured
 * @param[out]   double_speed  : true if double speed asynchronous mode is enabled
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
*/
uart_error_t uart_get_double_speed(const uint8_t id, bool * const double_speed);

/**
 * @brief configure selected instance processing mode : either interrupt-based or polling-based
 * Note : in polling mode, one will need to call uart_process() regularly in the main loop
 * @param[in]   id             : selected UART driver instance to be configured
 * @param[in]   use_interrupts : tells whether driver is used in interrupt-based processing mode or polling mode
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_BUSY             : A transmission is ongoing, mode cannot change mid-transfer
*/
uart_error_t uart_set_interrupt_mode(const uint8_t id, const bool use_interrupts);

/**
 * @brief reads selected instance processing mode : either interrupt-based or polling-based
 * @note Returns the configured mode, including in TX-only builds where RXCIE is not implemented.
 * @param[in]    id             : selected UART driver instance to be configured
 * @param[out]   use_interrupts : tells whether driver is used in interrupt-based processing mode or polling mode
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object (could not access to device's registers)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
*/
uart_error_t uart_get_interrupt_mode(const uint8_t id, bool * const use_interrupts);

/* #############################################################################################
   ######################################## General API ########################################
   ############################################################################################# */

/**
 * @brief initialises targeted instance of UART driver with provided configuration object and enables the peripheral.
 * Note that handle field of the config object has to be initialised beforehand to prevent
 * getting an error about uninitialised handle.
 * @param[in]   id      : selected UART driver instance to be configured
 * @param[in]   config  : configuration representation used to configure physical USART peripheral
 * @return uart_error_t :
 *      UART_ERROR_OK                   : Operation succeeded
 *      UART_ERROR_NULL_POINTER         : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE          : Uninitialised handle in config object
 *      UART_ERROR_DEVICE_NOT_FOUND     : Selected instance id does not exist in available instances
 *      UART_ERROR_ALREADY_INITIALISED  : Instance already initialised, use uart_reconfigure() instead
 *      UART_ERROR_INVALID_CONFIG       : Invalid baud/frame format, including unsupported 9-bit/MPCM mode
*/
uart_error_t uart_init(const uint8_t id, const uart_config_t * const config);

/**
 * @brief reconfigures an already initialised instance with a new configuration object (peripheral is kept enabled)
 * @note The register handle must match the current one; deinit before changing peripherals.
 *       The RX ring and overflow latch are preserved; call uart_flush_rx() to discard old-frame data.
 * @param[in]   id      : selected UART driver instance to be configured
 * @param[in]   config  : configuration representation used to configure physical USART peripheral
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised, use uart_init() instead
 *      UART_ERROR_BUSY             : A transmission is ongoing, configuration is locked
 *      UART_ERROR_INVALID_CONFIG   : Invalid baud/frame format, unsupported 9-bit/MPCM mode, or handle mismatch
*/
uart_error_t uart_reconfigure(const uint8_t id, const uart_config_t * const config);

/**
 * @brief restores selected peripheral's configuration back to default and disables it
 * @note Any ongoing transmission is cancelled, its buffer is reset and no completion callback is fired.
 * @param[in]   id      : selected UART driver instance to be configured
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_HANDLE      : Uninitialised handle in config object
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised
*/
uart_error_t uart_deinit(const uint8_t id);

/**
 * @brief returns selected driver instance's current state
 * @param[in]   id    : selected UART driver instance
 * @param[out]  state : current internal state of selected instance
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
*/
uart_error_t uart_get_state(const uint8_t id, uart_state_t * const state);

/**
 * @brief registers a callback fired each time a non-blocking transmission (uart_write) completes on selected instance
 * @note The callback is deferred to uart_process() in main-loop context, including in interrupt mode.
 * Registration is allowed before uart_init() because it only stores the function pointer.
 * @param[in]   id       : selected UART driver instance
 * @param[in]   callback : callback to be called on transmission completion (may be NULL to unregister)
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
*/
uart_error_t uart_set_tx_complete_callback(const uint8_t id, uart_tx_complete_callback_t callback);

/* #############################################################################################
   ######################################## Transfer API #######################################
   ############################################################################################# */

/**
 * @brief advances the selected instance state machine by one step. To be called regularly in the main loop
 * when the polling workflow is used (interrupt_enabled = false). Pushes at most one pending TX byte into
 * UDRn when UDRE is set and/or pulls one received byte from UDRn into the RX ring buffer when RXC is set.
 * In interrupt-based workflow the ISR handlers advance RX/TX and this function only pumps deferred
 * TX complete callbacks. In polling workflow it also advances the RX/TX state machines and checks TXC
 * when wait_for_txc is enabled.
 * @param[in]   id  : selected UART driver instance
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded (or nothing to do)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised, operation was aborted
*/
uart_error_t uart_process(const uint8_t id);

#ifdef UART_IMPLEM_TX
/**
 * @brief starts a non-blocking transmission of the given buffer on selected instance.
 * @details The buffer is copied into the internal TX buffer; bytes are then pushed to UDRn one by one,
 * either by uart_process() (polling) or by the UDRE interrupt (interrupt mode). With wait_for_txc=false
 * (default), the driver returns to READY after the last UDR load, preserving the legacy contract. With
 * wait_for_txc=true, it waits for TXC indicating the complete frame shifted out. In both modes the
 * completion notification is deferred to uart_process().
 * @param[in]   id     : selected UART driver instance
 * @param[in]   buffer : pointer to the payload to be sent
 * @param[in]   length : number of bytes to send (shall be <= UART_TX_BUFFER_SIZE)
 * @return uart_error_t :
 *      UART_ERROR_OK               : Transmission started, follow it with uart_get_state()/callback
 *      UART_ERROR_IMPLEM_DISABLED  : TX half was stripped at compile time (UART_IMPLEM_TX not defined)
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised, operation was aborted
 *      UART_ERROR_BUSY             : A transmission is already ongoing on this instance
 *      UART_ERROR_INVALID_CONFIG   : Given length is 0 or greater than UART_TX_BUFFER_SIZE
*/
uart_error_t uart_write(const uint8_t id, const uint8_t * const buffer, const uint16_t length);

/**
 * @brief tells whether a non-blocking transmission started with uart_write() is still ongoing
 * @param[in]   id   : selected UART driver instance
 * @param[out]  busy : true while a transfer is ongoing; in wait_for_txc mode, until the complete frame shifts out
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_IMPLEM_DISABLED  : TX half was stripped at compile time (UART_IMPLEM_TX not defined)
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised
*/
uart_error_t uart_is_tx_busy(const uint8_t id, bool * const busy);
#endif /* UART_IMPLEM_TX */

#ifdef UART_IMPLEM_RX
/**
 * @brief pulls received bytes from the internal RX ring buffer into the given buffer (non-blocking)
 * @param[in]   id         : selected UART driver instance
 * @param[out]  buffer     : destination buffer filled with received bytes
 * @param[in]   max_length : maximum number of bytes to pull (shall not exceed buffer's actual size)
 * @param[out]  read_count : actual number of bytes copied into buffer (may be 0)
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded (read_count may be 0 if no data available)
 *      UART_ERROR_IMPLEM_DISABLED  : RX half was stripped at compile time (UART_IMPLEM_RX not defined)
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised, operation was aborted
*/
uart_error_t uart_read(const uint8_t id, uint8_t * const buffer, const uint16_t max_length, uint16_t * const read_count);

/**
 * @brief reads a single byte from the internal RX ring buffer (non-blocking)
 * @param[in]   id   : selected UART driver instance
 * @param[out]  byte : received byte
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_IMPLEM_DISABLED  : RX half was stripped at compile time (UART_IMPLEM_RX not defined)
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised, operation was aborted
 *      UART_ERROR_NO_DATA          : RX ring buffer is empty
*/
uart_error_t uart_read_byte(const uint8_t id, uint8_t * const byte);

/**
 * @brief returns the number of bytes currently available in the internal RX ring buffer
 * @param[in]   id    : selected UART driver instance
 * @param[out]  count : number of bytes waiting to be read
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_IMPLEM_DISABLED  : RX half was stripped at compile time (UART_IMPLEM_RX not defined)
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised
*/
uart_error_t uart_rx_available(const uint8_t id, uint16_t * const count);

/**
 * @brief discards all bytes currently held in the internal RX ring buffer
 * @note Also clears the latched RX overflow reported by uart_get_rx_overflow().
 * @param[in]   id  : selected UART driver instance
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_IMPLEM_DISABLED  : RX half was stripped at compile time (UART_IMPLEM_RX not defined)
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised
*/
uart_error_t uart_flush_rx(const uint8_t id);

/**
 * @brief reads the error flags (FE/DOR/UPE) sampled together with the oldest byte still held in the RX ring buffer.
 * @details Per datasheet §24, those flags live in UCSRnA and are cleared when UDRn is read ; the driver
 * latches them alongside each received byte so that uart_read()/uart_read_byte() can report them.
 * @param[in]   id    : selected UART driver instance
 * @param[out]  flags : latched reception error flags
 * @return uart_error_t :
 *      UART_ERROR_OK               : Operation succeeded
 *      UART_ERROR_IMPLEM_DISABLED  : RX half was stripped at compile time (UART_IMPLEM_RX not defined)
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised
 *      UART_ERROR_NO_DATA          : RX ring buffer is empty, no flags latched
*/
uart_error_t uart_get_rx_error_flags(const uint8_t id, uart_rx_error_flags_t * const flags);

/**
 * @brief returns whether a received byte was dropped because the RX ring buffer was full
 * @details The overflow latch is set by the RX ISR/process and cleared by uart_flush_rx() or a
 * lifecycle reset. This query does not clear it.
 * @param[in]   id         : selected UART driver instance
 * @param[out]  overflowed : true when at least one byte was dropped since the last clear
 * @return uart_error_t :
 *      UART_ERROR_OK               : No overflow is latched, overflowed is false
 *      UART_ERROR_IMPLEM_DISABLED  : RX half was stripped at compile time (UART_IMPLEM_RX not defined)
 *      UART_ERROR_NULL_POINTER     : Uninitialised pointer parameter
 *      UART_ERROR_DEVICE_NOT_FOUND : Selected instance id does not exist in available instances
 *      UART_ERROR_NOT_INITIALISED  : Instance is not initialised
 *      UART_ERROR_BUFFER_FULL      : Overflow is latched, overflowed is true
*/
uart_error_t uart_get_rx_overflow(const uint8_t id, bool * const overflowed);
#endif /* UART_IMPLEM_RX */

/* #############################################################################################
   ######################################## ISR handlers #######################################
   ############################################################################################# */

/**
 * @brief RX complete interrupt handler, to be called from ISR(USARTn_RX_vect) of the matching instance.
 * Pushes the received byte (and its error flags) into the internal RX ring buffer. Never blocks.
 * @param[in]   id  : selected UART driver instance (0 for USART0, 1 for USART1)
*/
void uart_isr_rx_handler(const uint8_t id);

/**
 * @brief data register empty interrupt handler, to be called from ISR(USARTn_UDRE_vect) of the matching instance.
 * Pushes the next pending TX byte into UDRn. After the last byte, disables UDRIE. In wait_for_txc
 * mode it also arms TXCIE for the TXC handler; legacy mode completes immediately without TXCIE.
 * Never blocks; the application callback is deferred to uart_process().
 * @param[in]   id  : selected UART driver instance (0 for USART0, 1 for USART1)
*/
void uart_isr_udre_handler(const uint8_t id);

/**
 * @brief transmit complete interrupt handler, to be called from ISR(USARTn_TX_vect) of the matching instance
 * when wait_for_txc is enabled. Consumes TXC after the complete frame has shifted out, returns the instance
 * to READY and queues the main-context completion notification. Never blocks.
 * @param[in]   id  : selected UART driver instance (0 for USART0, 1 for USART1)
*/
void uart_isr_tx_handler(const uint8_t id);

/* Expose this API to C++ code without name mangling */
#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* UART_HEADER */
