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

#include "i2c.h"
#include "config.h"

#include <stddef.h>
#include <string.h>

#include "i2c_private.h"

#define I2C_MAX_ADDRESS 127U

#ifndef I2C_DEVICES_COUNT
    #error "I2C_DEVICES_COUNT is not defined. Please add #define I2C_DEVICES_COUNT in config.h to use this timer"
#elif I2C_DEVICES_COUNT == 0
    #warning "I2C_DEVICES_COUNT is set to 0. If you don't project to use this timer, prefer to not compile this file instead of setting this define to 0"
#endif

#ifdef UNIT_TESTING
    #include "test_isr_stub.h"
    #include "memutils.h"
    /* Host tests are single-threaded and do not simulate interrupt exclusion. */
    #define I2C_ATOMIC_BLOCK(...)
    #define I2C_ATOMIC_RESTORESTATE 0U
#else
    #include <avr/interrupt.h>
    #include <util/atomic.h>
    #define I2C_ATOMIC_BLOCK ATOMIC_BLOCK
    #define I2C_ATOMIC_RESTORESTATE ATOMIC_RESTORESTATE
#endif

/* Minimum buffer length is 1. Reads with an opcode require 2 bytes (opcode + payload),
   which is validated separately in i2c_read(). */
#define MINIMUM_REQUEST_SIZE (1U)

#ifndef I2C_IMPLEM_FULL_DRIVER
static i2c_error_t i2c_disabled_process(const uint8_t id)
{
    (void) id;
    return I2C_ERROR_IMPLEM_DISABLED;
}
#endif

typedef struct
{
    bool is_initialised;                        /**< Determines whether this instance has been initialised or not                                   */
    i2c_handle_t handle;                        /**< Stores a collection of pointers to the actual TWI peripheral registers                         */
    i2c_state_t state;                          /**< Internal state machine used to handle subsequent calls to the ISR or process routines          */
    i2c_request_t request_type;                 /**< Describes the type of request, either I2C_REQUEST_READ, I2C_REQUEST_WRITE or I2C_REQUEST_IDLE  */
    bool interrupt_enabled;                     /**< Selects ISR-owned hardware progress versus polling-owned progress                             */
    i2c_error_t pending_error;                  /**< First error latched by the ISR until i2c_process() collects it                               */
    struct
    {
        i2c_slave_data_handler_t data_handler;      /**< Pointer to a dedicated handler when this device is addressed in slave mode (its role is to
                                                     validate the incoming request and if valid, to initialise the i2c_buffer field of
                                                     internal_configuration structure. It essentially maps the i2c_buffer's fields according to the
                                                     registers and command sets exposed by this device as an I2C command API                        */
        i2c_slave_transmission_over_callback_t callback;
    } slave;
} i2c_internal_config_t;
static volatile i2c_internal_config_t internal_configuration[I2C_DEVICES_COUNT] = {0};

typedef struct
{
    uint8_t target_address;                     /**< Contains target slave address                                      */
    uint8_t command;                            /**< Contains target address + read/write bit                           */
    uint8_t index;                              /**< Increment used in Rx/Tx mode to iterate though the internal buffer */
    uint8_t retries;                            /**< Stores the maximum available retries                               */
    bool has_opcode;                             /**< Tells whether the current read request consumed an opcode byte (index starts at 1) or not */
    i2c_command_handling_buffers_t i2c_buffer;  /**< I2C buffer used to handle in/out data coming from I2C bus          */
} i2c_master_buffer_t;
/* volatile : shared between the main context (i2c_write/i2c_read) and the ISR
   (i2c_twi_isr_handler -> process_helper), so the compiler must not cache or
   reorder accesses to index/locked/data.
   Ownership invariant: main publishes a buffer only while READY inside a short
   atomic section; the selected process context (ISR or polling main) owns it
   during MASTER_* states. Public snapshots use the same atomic primitive. */
static volatile i2c_master_buffer_t master_buffer[I2C_DEVICES_COUNT] = {0};

/* Per-instance retry / progress counters used by the process helpers below.
   These used to be function-local statics, which would be shared between all
   instances when I2C_DEVICES_COUNT > 1 */
#ifdef I2C_IMPLEM_MASTER_TX
static volatile uint8_t master_tx_retries[I2C_DEVICES_COUNT] = {0};
#endif
#ifdef I2C_IMPLEM_MASTER_RX
static volatile uint8_t master_rx_retries[I2C_DEVICES_COUNT] = {0};
#endif
#ifdef I2C_IMPLEM_SLAVE_TX
static volatile uint8_t slave_tx_retries[I2C_DEVICES_COUNT] = {0};
#endif
#if defined(I2C_IMPLEM_SLAVE_RX)
static volatile uint8_t slave_rx_retries[I2C_DEVICES_COUNT] = {0};
static volatile uint8_t slave_rx_processed_bytes[I2C_DEVICES_COUNT] = {0};
#endif

#if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
static volatile uint8_t slave_received_bytes[I2C_DEVICES_COUNT] = {0};

typedef enum
{
    I2C_SLAVE_EVENT_NONE = 0,
    I2C_SLAVE_EVENT_TX_DATA,
    I2C_SLAVE_EVENT_TX_OVER,
    I2C_SLAVE_EVENT_RX_DATA,
    I2C_SLAVE_EVENT_RX_OVER
} i2c_slave_event_kind_t;

static volatile i2c_slave_event_kind_t slave_event_kinds[I2C_DEVICES_COUNT] = {0};
static volatile uint8_t slave_event_status[I2C_DEVICES_COUNT] = {0};
static volatile uint8_t slave_event_data[I2C_DEVICES_COUNT] = {0};
static volatile bool slave_event_servicing[I2C_DEVICES_COUNT] = {0};
#endif

static volatile bool i2c_in_isr = false;

static inline volatile uint8_t * get_current_master_buffer_byte(const uint8_t id)
{
    // Split variables to ease debugging
    uint8_t index = master_buffer[id].index;
    uint8_t * data = master_buffer[id].i2c_buffer.data;
    return &data[index];
}

/* TWINT is write-1-to-clear on hardware. Keep every TWCR write behind these
 * helpers so configuration writes preserve a pending flag and state-machine
 * writes clear it exactly once. The host stub models the same W1C semantics. */
static inline void write_TWCR_register(const uint8_t id, const uint8_t new_value)
{
    volatile uint8_t * const twcr = internal_configuration[id].handle._TWCR;
    #ifdef UNIT_TESTING
    const uint8_t twint = (0U != (new_value & TWINT_MSK)) ? 0U : (*twcr & TWINT_MSK);
    *twcr = (new_value & ~TWINT_MSK) | twint;
    #else
    *twcr = new_value;
    #endif
}

/**
 * @brief this function should be used whenever we want to set the TWCR register to a new value
 * @param[in] id        : driver id
 * @param[in] new_value : new value for TWCR
 * @example :
 * @note this function is required because TWCR register contains the TWINT flag which is of the Clear On Write type
 *  Hence, this kind of manipulations, despite being conceptually right clears the TWINT flag if it is already set within TWCR !
 *      TWCR |= TWSTA_MSK
 * is equivalent to :
 *      TWCR = TWCR | TWSTA_MSK
 * but as TWINT bit is a "Clear on write" bit, if TWINT bit is set while TWCR |= <mask> is written
 * then TWINT (=1) will be written over itself, clearing the flag in the same time and restarting TWI hardware
 *
 * So proper micro handling is required and TWCR should always be written with TWCR = (~TWINT_MSK | <new value>);
*/
static inline void set_TWCR_register(const uint8_t id, const uint8_t new_value)
{
    write_TWCR_register(id, new_value & ~TWINT_MSK);
}

static inline void remove_from_TWCR(const uint8_t id, const uint8_t mask)
{
    const uint8_t old_TWCR = *internal_configuration[id].handle._TWCR & ~TWINT_MSK;
    write_TWCR_register(id, old_TWCR & ~mask);
}

static inline void clear_twint(const uint8_t id)
{
    const uint8_t old_TWCR = *internal_configuration[id].handle._TWCR & ~TWINT_MSK;
    write_TWCR_register(id, old_TWCR | TWINT_MSK);
}

static inline void advance_TWCR(const uint8_t id, const uint8_t new_value)
{
    write_TWCR_register(id, (new_value & ~TWINT_MSK) | TWINT_MSK);
}

static inline void reset_i2c_master_buffer(const uint8_t id)
{
    master_buffer[id].i2c_buffer.data = NULL;
    master_buffer[id].i2c_buffer.length = 0;
    master_buffer[id].i2c_buffer.locked = false;
}

/**
 * @brief Copies the content of a static volatile handle a regular one
*/
static void i2c_handle_vcopy(i2c_handle_t * dest, volatile i2c_handle_t const * const src);
static void i2c_handle_copyv(volatile i2c_handle_t * dest, i2c_handle_t const * const src);


/* handlers used to process in/out data when TWI peripheral needs servicing */
static i2c_error_t i2c_master_tx_process(const uint8_t id);
static i2c_error_t i2c_master_rx_process(const uint8_t id);
static i2c_error_t i2c_slave_tx_process(const uint8_t id);
static i2c_error_t i2c_slave_rx_process(const uint8_t id);


/* In case no handler is given, simply discard incoming data */
static inline i2c_slave_handler_error_t default_command_handler(uint8_t * const data_byte, const i2c_request_t request)
{
    (void) data_byte;
    (void) request;
    return I2C_SLAVE_HANDLER_ERROR_NO_HANDLER_SPECIFIED;
}

static inline i2c_slave_handler_error_t default_transmission_over_callback(void)
{
    return I2C_SLAVE_HANDLER_ERROR_NO_HANDLER_SPECIFIED;
}

static inline bool is_slave_event_pending(const uint8_t id)
{
#if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
    return I2C_SLAVE_EVENT_NONE != slave_event_kinds[id];
#else
    (void) id;
    return false;
#endif
}

static inline bool is_slave_event_servicing(const uint8_t id)
{
#if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
    return slave_event_servicing[id];
#else
    (void) id;
    return false;
#endif
}

static inline bool is_slave_event_active(const uint8_t id)
{
    return is_slave_event_pending(id) || is_slave_event_servicing(id);
}

#if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
static inline i2c_error_t begin_slave_callback(const uint8_t id)
{
    i2c_error_t ret = I2C_ERROR_OK;
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        if (slave_event_servicing[id])
        {
            ret = I2C_ERROR_WRONG_STATE;
        }
        else
        {
            slave_event_servicing[id] = true;
        }
    }
    return ret;
}

static inline void end_slave_callback(const uint8_t id)
{
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        slave_event_servicing[id] = false;
    }
}

static inline void reset_slave_event(const uint8_t id)
{
    slave_event_kinds[id] = I2C_SLAVE_EVENT_NONE;
    slave_event_status[id] = 0U;
    slave_event_data[id] = 0U;
    slave_event_servicing[id] = false;
    slave_received_bytes[id] = 0U;
}

static inline void defer_slave_event(const uint8_t id, const i2c_slave_event_kind_t kind,
                                     const uint8_t status, const uint8_t data)
{
    slave_event_status[id] = status;
    slave_event_data[id] = data;
    /* Keep TWINT pending to stretch SCL, but mask TWIE so returning from the
       ISR cannot immediately re-enter it. Publish the event kind last. */
    set_TWCR_register(id, *internal_configuration[id].handle._TWCR & ~TWIE_MSK);
    slave_event_kinds[id] = kind;
}
#endif

static inline bool is_handle_initialised(const uint8_t id)
{
    bool out = true;
    out &= (NULL != internal_configuration[id].handle._TWCR);
    out &= (NULL != internal_configuration[id].handle._TWAMR);
    out &= (NULL != internal_configuration[id].handle._TWBR);
    out &= (NULL != internal_configuration[id].handle._TWDR);
    out &= (NULL != internal_configuration[id].handle._TWSR);
    out &= (NULL != internal_configuration[id].handle._TWAR);
    return out;
}

static inline bool is_id_valid(const uint8_t id)
{
    return id < I2C_DEVICES_COUNT;
}

static inline bool is_twint_set(const uint8_t id)
{
    return (0 != ((*internal_configuration[id].handle._TWCR) & TWINT_MSK));
}

static inline void reset_handle(i2c_handle_t * const handle)
{
   (void)memset(handle, 0, sizeof(i2c_handle_t));
}

#ifdef UNIT_TESTING
void i2c_driver_reset_memory(void)
{
    for (uint8_t i = 0; i < I2C_DEVICES_COUNT ; i++)
    {
        volatile_memset(&internal_configuration[i], 0, sizeof(i2c_internal_config_t));
        volatile_memset(&master_buffer[i], 0, sizeof(i2c_master_buffer_t));
        #ifdef I2C_IMPLEM_MASTER_TX
        master_tx_retries[i] = 0;
        #endif
        #ifdef I2C_IMPLEM_MASTER_RX
        master_rx_retries[i] = 0;
        #endif
        #ifdef I2C_IMPLEM_SLAVE_TX
        slave_tx_retries[i] = 0;
        #endif
        #if defined(I2C_IMPLEM_SLAVE_RX)
        slave_rx_retries[i] = 0;
        slave_rx_processed_bytes[i] = 0;
        #endif
        #if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
        reset_slave_event(i);
        #endif
    }
    i2c_in_isr = false;
}

uint8_t * i2c_get_master_data_buffer(const uint8_t id)
{
    uint8_t * data = NULL;
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        data = master_buffer[id].i2c_buffer.data;
    }
    return data;
}

#endif


i2c_error_t i2c_get_default_config(i2c_config_t * const config)
{
    if (NULL == config)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    reset_handle(&config->handle);
    config->baudrate = 0;
    config->general_call_enabled = false;
    config->interrupt_enabled = false;
    config->prescaler = 0;
    config->slave.enable = false;
    config->slave.address = 0;
    config->slave.address_mask = 0;

    return I2C_ERROR_OK;
}

i2c_error_t i2c_set_handle(const uint8_t id, i2c_handle_t const * const handle)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (NULL == handle)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    /* Critical: register pointers are 16-bit on AVR and must not be observed
       half-copied by the ISR. */
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        i2c_handle_copyv(&internal_configuration[id].handle, handle);
    }

    return I2C_ERROR_OK;
}

i2c_error_t i2c_get_handle(const uint8_t id, i2c_handle_t * const handle)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == handle)
    {
        return I2C_ERROR_NULL_POINTER;
    }

    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        i2c_handle_vcopy(handle, &internal_configuration[id].handle);
    }
    return I2C_ERROR_OK;
}

i2c_error_t i2c_set_slave_mode(const uint8_t id, const bool enabled)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    /* Set or clear TWEA explicitly : 'TWCR |= enabled * TWEA_MSK' can never clear the
       bit when enabled=false, so slave mode could never be disabled. set_TWCR_register /
       remove_from_TWCR write TWINT as 0, which preserves a pending TWINT flag */
    if (enabled)
    {
        set_TWCR_register(id, *(internal_configuration[id].handle._TWCR) | TWEA_MSK);
    }
    else
    {
        remove_from_TWCR(id, TWEA_MSK);
    }
    return I2C_ERROR_OK;
}


i2c_error_t i2c_set_slave_address(const uint8_t id, const uint8_t address)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }
    if (I2C_MAX_ADDRESS < address)
    {
        return I2C_ERROR_INVALID_ADDRESS;
    }

    volatile i2c_handle_t * handle = &internal_configuration[id].handle;
    *(handle->_TWAR) = (*(handle->_TWAR) & ~TWA_MSK) | (address << 1U);

    return I2C_ERROR_OK;
}

i2c_error_t i2c_get_slave_address(const uint8_t id, uint8_t * const address)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == address)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    *address = (*(internal_configuration[id].handle._TWAR) & TWA_MSK) >> 1U;
    return I2C_ERROR_OK;
}

i2c_error_t i2c_set_slave_address_mask(const uint8_t id, const uint8_t address_mask)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }
    if (I2C_MAX_ADDRESS < address_mask)
    {
        return I2C_ERROR_INVALID_ADDRESS;
    }

    volatile i2c_handle_t * handle = &internal_configuration[id].handle;
    *(handle->_TWAMR) = (*(handle->_TWAMR) & ~TWAMR_MSK) | (address_mask << 1U);

    return I2C_ERROR_OK;
}

i2c_error_t i2c_get_slave_address_mask(const uint8_t id, uint8_t * const address_mask)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == address_mask)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    *address_mask = (*(internal_configuration[id].handle._TWAMR) & TWAMR_MSK) >> 1U;
    return I2C_ERROR_OK;
}

i2c_error_t i2c_set_prescaler(const uint8_t id, const i2c_prescaler_t prescaler)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    /* TWSR bits 1:0 hold the prescaler (TWPS), bits 7:3 hold the read-only status code :
       clear the prescaler bits before writing the new value (datasheet TWSR register) */
    *(internal_configuration[id].handle._TWSR) = ((*(internal_configuration[id].handle._TWSR) & ~TWPS_MSK) | prescaler);
    return I2C_ERROR_OK;
}

i2c_error_t i2c_get_prescaler(const uint8_t id, i2c_prescaler_t * const prescaler)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == prescaler)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    *prescaler = *(internal_configuration[id].handle._TWSR) & TWPS_MSK;
    return I2C_ERROR_OK;
}

i2c_error_t i2c_set_baudrate(const uint8_t id, const uint8_t baudrate)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    *(internal_configuration[id].handle._TWBR) = baudrate;
    return I2C_ERROR_OK;
}


i2c_error_t i2c_get_baudrate(const uint8_t id, uint8_t * const baudrate)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == baudrate)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    *baudrate = *(internal_configuration[id].handle._TWBR);
    return I2C_ERROR_OK;
}


i2c_error_t i2c_set_general_call_enabled(const uint8_t id, const bool general_call_enabled)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    if (general_call_enabled)
    {
        *(internal_configuration[id].handle._TWAR) |= TWGCE_MSK;
    }
    else
    {
        *(internal_configuration[id].handle._TWAR) &= ~TWGCE_MSK;
    }
    return I2C_ERROR_OK;
}


i2c_error_t i2c_get_general_call_enabled(const uint8_t id, bool * const general_call_enabled)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == general_call_enabled)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    *general_call_enabled = (bool) (*(internal_configuration[id].handle._TWAR) & TWGCE_MSK);
    return I2C_ERROR_OK;
}

i2c_error_t i2c_set_interrupt_mode(const uint8_t id, const bool use_interrupts)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    /* Use the TWINT-safe helpers : a raw '|=' / '&=' on TWCR writes back the TWINT bit
       and would clear a pending TWINT flag, restarting the TWI hardware mid-state */
    /* Critical: the software ownership flag and TWIE must change together,
       otherwise main and ISR could both advance the same state machine. */
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        internal_configuration[id].interrupt_enabled = use_interrupts;
        internal_configuration[id].pending_error = I2C_ERROR_OK;
        if (use_interrupts)
        {
            set_TWCR_register(id, *(internal_configuration[id].handle._TWCR) | TWIE_MSK);
        }
        else
        {
            remove_from_TWCR(id, TWIE_MSK);
        }
    }
    return I2C_ERROR_OK;
}

i2c_error_t i2c_get_interrupt_mode(const uint8_t id, bool * const use_interrupts)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == use_interrupts)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    bool enabled = false;
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        /* TWIE is intentionally masked while a deferred event is pending :
           report the configured mode, not that temporary hardware mask. */
        enabled = internal_configuration[id].interrupt_enabled;
    }
    *use_interrupts = enabled;
    return I2C_ERROR_OK;
}

i2c_error_t i2c_get_status_code(const uint8_t id, volatile uint8_t * const status)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == status)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    *status = (*internal_configuration[id].handle._TWSR & TWS_MSK);
    return I2C_ERROR_OK;
}


i2c_error_t i2c_enable(const uint8_t id)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }
    if (internal_configuration[id].is_initialised
        && (I2C_STATE_DISABLED != internal_configuration[id].state)
        && (I2C_STATE_NOT_INITIALISED != internal_configuration[id].state))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }

    i2c_error_t ret = I2C_ERROR_OK;
    /* Critical: enable is restricted to disabled/idle instances. Recheck that
       invariant atomically, clear stale flags and publish mode plus state
       before an ISR can observe a partial configuration. */
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        if (is_slave_event_active(id)
            || (internal_configuration[id].is_initialised
                && (I2C_STATE_DISABLED != internal_configuration[id].state)
                && (I2C_STATE_NOT_INITIALISED != internal_configuration[id].state)))
        {
            ret = I2C_ERROR_ALREADY_PROCESSING;
        }
        else
        {
            uint8_t twcr = *internal_configuration[id].handle._TWCR & ~(TWINT_MSK | TWSTA_MSK | TWSTO_MSK);
            twcr |= TWEN_MSK;
            if (internal_configuration[id].interrupt_enabled)
            {
                twcr |= TWIE_MSK;
            }
            else
            {
                twcr &= ~TWIE_MSK;
            }
            advance_TWCR(id, twcr);

            if (internal_configuration[id].is_initialised)
            {
                internal_configuration[id].state = I2C_STATE_READY;
            }
            else
            {
                internal_configuration[id].state = I2C_STATE_NOT_INITIALISED;
            }
        }
    }
    return ret;
}

i2c_error_t i2c_disable(const uint8_t id)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }

    /* Abort cleanly for application-owned bus-lock recovery : disable the
       peripheral, clear pending flags and release all transaction state. */
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        advance_TWCR(id, *internal_configuration[id].handle._TWCR & ~(TWEN_MSK | TWIE_MSK | TWSTA_MSK | TWSTO_MSK));
        reset_i2c_master_buffer(id);
        internal_configuration[id].request_type = I2C_REQUEST_IDLE;
        internal_configuration[id].state = I2C_STATE_DISABLED;
        internal_configuration[id].pending_error = I2C_ERROR_OK;
        #ifdef I2C_IMPLEM_MASTER_TX
        master_tx_retries[id] = 0U;
        #endif
        #ifdef I2C_IMPLEM_MASTER_RX
        master_rx_retries[id] = 0U;
        #endif
        #ifdef I2C_IMPLEM_SLAVE_TX
        slave_tx_retries[id] = 0U;
        #endif
        #if defined(I2C_IMPLEM_SLAVE_RX)
        slave_rx_retries[id] = 0U;
        slave_rx_processed_bytes[id] = 0U;
        #endif
        #if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
        reset_slave_event(id);
        #endif
    }
    return I2C_ERROR_OK;
}

i2c_error_t i2c_slave_set_data_handler(const uint8_t id, i2c_slave_data_handler_t data_handler)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (NULL == data_handler)
    {
        return I2C_ERROR_NULL_POINTER;
    }

    internal_configuration[id].slave.data_handler = data_handler;
    return I2C_ERROR_OK;
}

i2c_error_t i2c_slave_set_transmission_over_callback(const uint8_t id, i2c_slave_transmission_over_callback_t callback)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (NULL == callback)
    {
        return I2C_ERROR_NULL_POINTER;
    }

    internal_configuration[id].slave.callback = callback;
    return I2C_ERROR_OK;
}


#ifdef UNIT_TESTING
i2c_slave_data_handler_t i2c_slave_get_command_handler(const uint8_t id)
{
    return internal_configuration[id].slave.data_handler;
}

void i2c_slave_clear_handlers(const uint8_t id)
{
    if (is_id_valid(id))
    {
        internal_configuration[id].slave.callback = NULL;
        internal_configuration[id].slave.data_handler = NULL;
    }
}
#endif

static i2c_error_t write_config(const uint8_t id, const i2c_config_t * const config)
{
    if (!is_handle_initialised(id))
    {
        return I2C_ERROR_NULL_HANDLE;
    }
    if ((I2C_MAX_ADDRESS < config->slave.address)
        || (I2C_MAX_ADDRESS < config->slave.address_mask))
    {
        return I2C_ERROR_INVALID_ADDRESS;
    }

    /* Baudrate */
    *(internal_configuration[id].handle._TWBR) = config->baudrate;

    /* Prescaler */
    *(internal_configuration[id].handle._TWSR) &= ~TWPS_MSK;
    *(internal_configuration[id].handle._TWSR) |= config->prescaler;

    /* Slave address */
    *(internal_configuration[id].handle._TWAR) &= ~TWA_MSK;
    *(internal_configuration[id].handle._TWAR) |= (config->slave.address << 1U);

    /* Slave address mask */
    *(internal_configuration[id].handle._TWAMR) &= ~TWAMR_MSK;
    *(internal_configuration[id].handle._TWAMR) |= (config->slave.address_mask << 1U);

    /* General call enabled flag */
    *(internal_configuration[id].handle._TWAR) &= ~TWGCE_MSK;
    *(internal_configuration[id].handle._TWAR) |= (uint8_t) config->general_call_enabled;

    /* Interrupt enabled flag (TWINT-safe writes, see i2c_set_interrupt_mode) */
    internal_configuration[id].interrupt_enabled = config->interrupt_enabled;
    internal_configuration[id].pending_error = I2C_ERROR_OK;
    remove_from_TWCR(id, TWIE_MSK);
    if (config->interrupt_enabled)
    {
        set_TWCR_register(id, *(internal_configuration[id].handle._TWCR) | TWIE_MSK);
    }

    // Enables this device as a slave, or not depending on the enable bit config
    // (explicit set/clear so that slave mode can effectively be disabled, see i2c_set_slave_mode)
    if (config->slave.enable)
    {
        set_TWCR_register(id, *(internal_configuration[id].handle._TWCR) | TWEA_MSK);
    }
    else
    {
        remove_from_TWCR(id, TWEA_MSK);
    }

    return I2C_ERROR_OK;
}

i2c_error_t i2c_init(const uint8_t id, const i2c_config_t * const config)
{
    // Validate inputs before writing anything into internal_configuration (writing past
    // the array bounds here would be an out-of-bounds write on an invalid id)
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == config)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }

    #if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
    reset_slave_event(id);
    #endif

    // Initialises handlers to default implementations first (otherwise this might crash somehow)
    internal_configuration[id].slave.callback = default_transmission_over_callback;
    internal_configuration[id].slave.data_handler = default_command_handler;

    i2c_error_t local_error = i2c_set_handle(id, &config->handle);
    if (I2C_ERROR_OK != local_error)
    {
        return local_error;
    }

    local_error = write_config(id, config);
    if (I2C_ERROR_OK != local_error)
    {
        return local_error;
    }

    local_error = i2c_enable(id);
    if (I2C_ERROR_OK != local_error)
    {
        return local_error;
    }

    internal_configuration[id].state = I2C_STATE_READY;
    internal_configuration[id].is_initialised = true;

    return local_error;
}


i2c_error_t i2c_deinit(const uint8_t id)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    #if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
    reset_slave_event(id);
    #endif
    i2c_error_t local_error = i2c_disable(id);
    if (I2C_ERROR_OK != local_error)
    {
        return local_error;
    }
    i2c_config_t config;
    (void) i2c_get_default_config(&config);
    local_error = write_config(id, &config);
    if (I2C_ERROR_OK != local_error)
    {
        return local_error;
    }
    /* Restores the handle back to its default state : filled with NULL */
    local_error = i2c_set_handle(id, &(config.handle));
    internal_configuration[id].is_initialised = false;
    internal_configuration[id].state = I2C_STATE_DISABLED;;
    return local_error;
}

i2c_error_t i2c_get_state(const uint8_t id, i2c_state_t * const state)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == state)
    {
        return I2C_ERROR_NULL_POINTER;
    }

    i2c_state_t current_state = I2C_STATE_DISABLED;
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        current_state = internal_configuration[id].state;
    }
    *state = current_state;
    return I2C_ERROR_OK;
}

#ifdef UNIT_TESTING
void i2c_set_state(const uint8_t id, const i2c_state_t state)
{
    internal_configuration[id].state = state;
}
#endif

static i2c_error_t i2c_master_tx_process(const uint8_t id)
#ifndef I2C_IMPLEM_MASTER_TX
{
   return i2c_disabled_process(id);
}
#else
{
    i2c_error_t ret = I2C_ERROR_OK;
    uint8_t status = 0U;
    ret = i2c_get_status_code(id, &status);
    if (I2C_ERROR_OK != ret)
    {
        // return here because if we can't read device's registers, we should stop any execution
        return ret;
    }

    /* Snapshot persistent control bits only. START/STOP strobes are explicit
       below and TWINT is cleared once by the single epilogue write. */
    uint8_t twcr = *internal_configuration[id].handle._TWCR & (TWIE_MSK | TWEN_MSK | TWEA_MSK);

    // Interprete status code:
    switch (status)
    {
        case MAS_TX_START_TRANSMITTED:
        case MAS_TX_REPEATED_START:
            // Transmition was successfully started
            // Send slave address + write flag to start writing
            *internal_configuration[id].handle._TWDR = master_buffer[id].command;
            break;

        case MAS_TX_SLAVE_WRITE_ACK:
            // Slave replied ACK to its address in write mode, proceed further and send next byte
            *internal_configuration[id].handle._TWDR = *get_current_master_buffer_byte(id);

            // Clear TWSTA to prevent repeated start action
            twcr &= ~TWSTA_MSK;

            master_tx_retries[id] = 0;
            break;

        case MAS_TX_SLAVE_WRITE_NACK:
            // Slave did not reply correctly to its address, or some issue were encountered on I2C line
            // Resend Slave + write command. A repeated START is required for the resend to
            // actually happen on the bus : rewriting TWDR alone leaves the TWI hardware idle
            // (datasheet : after an address NACK, only TWSTA/TWSTO plus TWINT clear move the bus)
            /* Address NACK : request a repeated START. The START/REPEATED_START
               case loads SLA+W after the hardware reports the new status
               (datasheet §26.7.1, status 0x20). */
            twcr |= TWSTA_MSK;
            master_tx_retries[id]++;
            break;

        case MAS_TX_DATA_TRANSMITTED_ACK:
            // If we are facing an i2c read operation, only first byte has to be sent (contains the target's operation code to locate the right register)
            // Note: we need to increment index for all control flows because the first byte has been consumed and shall not be used for the i2c read operation
            master_buffer[id].index++;
            if (I2C_REQUEST_READ == internal_configuration[id].request_type)
            {
                /* Overwrite the command buffer with (Slave address + i2c read bit)
                   and send a repeated start condition to indicate a multi-mode I2C read.
                   Basically, this skips the Stop + Start conditions we would have to do if only
                   using unitary I2C commands such as Write (Start, payload, Stop) + Read (Start, payload, Stop)
                   and keeps the line busy until read operation completes, or fails.
                   Hence, the result is a shorter command [Start, payload, Start, payload, Stop] with the guarantee that the master
                   keeps the I2C bus priority for the whole communication duration */
                master_buffer[id].command = (master_buffer[id].target_address << 1U) | I2C_CMD_READ_BIT;
                twcr |= TWSTA_MSK;

                /* Switch to TX finished state at next process loop to indicate we are ready to perform the 'real' read operation */
                internal_configuration[id].state = I2C_STATE_MASTER_TX_FINISHED;
            }
            else
            {
                if (master_buffer[id].i2c_buffer.length != master_buffer[id].index)
                {
                    // Send next byte of data
                    *internal_configuration[id].handle._TWDR = *get_current_master_buffer_byte(id) ;
                }
                else
                {
                    // If we hit the end of the buffer, stop the transmission
                    twcr |= TWSTO_MSK;
                    internal_configuration[id].state = I2C_STATE_MASTER_TX_FINISHED;
                }
            }
            master_tx_retries[id] = 0;
            break;

        case MAS_TX_DATA_TRANSMITTED_NACK:
            // Resend last byte of data (only if there is still a byte to resend :
            // reading buffer[length] here would read one byte past the caller buffer)
            if (master_buffer[id].index < master_buffer[id].i2c_buffer.length)
            {
                *internal_configuration[id].handle._TWDR = *get_current_master_buffer_byte(id) ;
            }
            else
            {
                /* Defensive net for an inconsistent status/index pair : never read
                   data[length] and do not leave the hardware without a next action. */
                twcr |= TWSTO_MSK;
                internal_configuration[id].state = I2C_STATE_MASTER_TX_FINISHED;
            }
            master_tx_retries[id]++;
            break;

        case MAS_TX_ARBITRATION_LOST:
            /* Bus arbitration was lost (datasheet status 0x38) : this master no longer owns the
               bus, so the transaction is aborted and the failure reported to the caller instead
               of silently returning to READY with I2C_ERROR_OK */
            reset_i2c_master_buffer(id);
            internal_configuration[id].state = I2C_STATE_READY;
            internal_configuration[id].request_type = I2C_REQUEST_IDLE;
            master_tx_retries[id] = 0;
            ret = I2C_ERROR_ARBITRATION_LOST;
            break;

        default:
            // Restore peripheral to its original state and report the unexpected status
            reset_i2c_master_buffer(id);
            internal_configuration[id].state = I2C_STATE_READY;
            internal_configuration[id].request_type = I2C_REQUEST_IDLE;
            master_tx_retries[id] = 0;
            ret = I2C_ERROR_WRONG_STATE;
            break;
    }

    /* If maximum retries count was hit, reset peripheral back to its default state and
       end the transmission by writing a Stop condition
       Note : a retry count of 0 means unlimited retries */
    if ((0 != master_buffer[id].retries)
        && (master_buffer[id].retries < master_tx_retries[id]))
    {
        reset_i2c_master_buffer(id);
        internal_configuration[id].state = I2C_STATE_READY;
        internal_configuration[id].request_type = I2C_REQUEST_IDLE;
        twcr = (twcr & ~(TWSTA_MSK | TWEA_MSK)) | TWSTO_MSK;
        master_tx_retries[id] = 0;
        ret = I2C_ERROR_MAX_RETRIES_HIT;
    }

    advance_TWCR(id, twcr);
    return ret;
}
#endif


static i2c_error_t i2c_master_rx_process(const uint8_t id)
#ifndef I2C_IMPLEM_MASTER_RX
{
   return i2c_disabled_process(id);
}
#else
{
    i2c_error_t ret = I2C_ERROR_OK;


    uint8_t status;
    ret = i2c_get_status_code(id, &status);
    if (I2C_ERROR_OK != ret)
    {
        // return here because if we can't read device's registers, we should stop any execution
        return ret;
    }

    // Escape early, nothing is there yet for the driver to handle
    if (I2C_MISC_NO_RELEVANT_STATE == status )
    {
        /* TWINT is only cleared by writing 1 to it (datasheet) : clear it before returning,
           otherwise the TWI interrupt vector would re-fire immediately and forever */
        clear_twint(id);
        return ret;
    }

    /* Snapshot persistent control bits only. START/STOP strobes are explicit
       below and TWINT is cleared once by the single epilogue write. */
    uint8_t twcr = *internal_configuration[id].handle._TWCR & (TWIE_MSK | TWEN_MSK | TWEA_MSK);

    // Interprete status code:
    switch (status)
    {
        case MAS_RX_START_TRANSMITTED:
        case MAS_RX_REPEATED_START:
            // Transmission was successfully started
            // Send slave address + read flag to start writing
            *internal_configuration[id].handle._TWDR = master_buffer[id].command;
            break;

        case MAS_RX_SLAVE_READ_ACK:
            /* The slave being read from recognized its address and is ready to transmit data over the bus
             * Send an acknowledge bit 'ACK' to tell that we are ready to accept data                       */
            /* ACK every intermediate byte, but NACK the last one so the slave
               stops driving SDA before the master issues STOP (datasheet §26.7.2). */
            if ((master_buffer[id].index < master_buffer[id].i2c_buffer.length)
                && ((uint8_t)(master_buffer[id].i2c_buffer.length - master_buffer[id].index) > 1U))
            {
                twcr |= TWEA_MSK;
            }
            else
            {
                twcr &= ~TWEA_MSK;
            }
            master_rx_retries[id] = 0;
            break;

        case MAS_RX_SLAVE_READ_NACK:
            /* Slave did not reply correctly to its address, or some issue were encountered on I2C line
               Correction (datasheet status 0x48) : hardware does not resend START automatically ;
               the driver shall explicitly request a repeated START. */
            twcr |= TWSTA_MSK;
            master_rx_retries[id]++;
            break;

        case MAS_RX_DATA_RECEIVED_ACK:
            /* Read received byte and store it within the buffer (never past its end) */
            /* Store only in-bounds bytes. TWEA was cleared before the last byte,
               so reaching the end on 0x50 is a defensive recovery, not the normal path. */
            if (master_buffer[id].index < master_buffer[id].i2c_buffer.length)
            {
                *get_current_master_buffer_byte(id) = *internal_configuration[id].handle._TWDR;
                master_buffer[id].index++;
            }

            if (master_buffer[id].i2c_buffer.length <= master_buffer[id].index)
            {
                twcr |= TWSTO_MSK;
                internal_configuration[id].state = I2C_STATE_MASTER_RX_FINISHED;
            }
            else if ((uint8_t)(master_buffer[id].i2c_buffer.length - master_buffer[id].index) > 1U)
            {
                /* Send an acknowledge bit 'ACK' to indicate we are ready to receive next byte */
                twcr |= TWEA_MSK;
            }
            else
            {
                /* The next byte is the last one : NACK it, then 0x58 will store it and issue STOP. */
                twcr &= ~TWEA_MSK;
            }

            master_rx_retries[id] = 0;
            break;

        case MAS_RX_DATA_RECEIVED_NACK:
            if ((master_buffer[id].index < master_buffer[id].i2c_buffer.length)
                && ((uint8_t)(master_buffer[id].i2c_buffer.length - master_buffer[id].index) == 1U))
            {
                /* Expected last byte : 0x58 means NACK was returned, and TWDR
                   still holds the byte which must be stored before STOP. */
                *get_current_master_buffer_byte(id) = *internal_configuration[id].handle._TWDR;
                master_buffer[id].index++;
                twcr |= TWSTO_MSK;
                internal_configuration[id].state = I2C_STATE_MASTER_RX_FINISHED;
                master_rx_retries[id] = 0;
            }
            else if (master_buffer[id].index < master_buffer[id].i2c_buffer.length)
            {
                /* Reset the internal_buffer index to its starting location. When an opcode was
                   sent first it has already been consumed (index starts at 1), otherwise no
                   opcode byte was exchanged and the retry shall resume at index 0 */
                /* Unexpected early NACK : retry from the first payload byte with
                   a legal repeated START instead of continuing mid-frame. */
                master_buffer[id].index = master_buffer[id].has_opcode ? 1U : 0U;
                master_buffer[id].command = (master_buffer[id].target_address << 1U) | I2C_CMD_READ_BIT;
                twcr |= TWSTA_MSK;
                master_rx_retries[id]++;
            }
            else
            {
                /* No buffer slot can correspond to this extra byte. Abort without
                   reading or writing out of bounds. */
                reset_i2c_master_buffer(id);
                internal_configuration[id].state = I2C_STATE_READY;
                internal_configuration[id].request_type = I2C_REQUEST_IDLE;
                twcr |= TWSTO_MSK;
                master_rx_retries[id] = 0;
                ret = I2C_ERROR_WRONG_STATE;
            }
            break;

        case MAS_RX_ARBITRATION_LOST_NACK:
            /* Bus arbitration was lost (datasheet status 0x38) : abort the transaction and
               report the failure instead of silently returning to READY with I2C_ERROR_OK */
            reset_i2c_master_buffer(id);
            internal_configuration[id].state = I2C_STATE_READY;
            internal_configuration[id].request_type = I2C_REQUEST_IDLE;
            master_rx_retries[id] = 0;
            ret = I2C_ERROR_ARBITRATION_LOST;
            break;

        default:
            // Restore peripheral to its original state and report the unexpected status
            reset_i2c_master_buffer(id);
            internal_configuration[id].state = I2C_STATE_READY;
            internal_configuration[id].request_type = I2C_REQUEST_IDLE;
            master_rx_retries[id] = 0;
            ret = I2C_ERROR_WRONG_STATE;
            break;
    }

    // If maximum retries count was hit, reset peripheral back to its default state and
    // end the transmission by writing a Stop condition. Zero means unlimited retries.
    if ((0 != master_buffer[id].retries)
        && (master_buffer[id].retries < master_rx_retries[id]))
    {
        reset_i2c_master_buffer(id);
        internal_configuration[id].state = I2C_STATE_READY;
        internal_configuration[id].request_type = I2C_REQUEST_IDLE;
        twcr = (twcr & ~(TWSTA_MSK | TWEA_MSK)) | TWSTO_MSK;
        master_rx_retries[id] = 0;
        ret = I2C_ERROR_MAX_RETRIES_HIT;
    }

    advance_TWCR(id, twcr);
    return ret;
}
#endif

#if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
static inline uint8_t get_slave_twcr_control(const uint8_t id)
{
    return *internal_configuration[id].handle._TWCR & (TWIE_MSK | TWEN_MSK | TWEA_MSK);
}
#endif

#ifdef I2C_IMPLEM_SLAVE_TX
/* Post-handler decisions are kept separate from callback execution so the same
   code can be reused with captured data during a deferred ISR resume. */
// Copy data to buffer, now this is a read!
// A previous write command was issued and i2c handling buffers shall have been initialised
// Previous data read from master was successful (received 'ACK'), now we assume that
// our buffer has been correctly initialised by i2c read command handler and we can proceed
// Note : if i2c command handler sets the buffer to point to a wrong place, this will either : 1) crash or 2) read from unwanted memory locations
// Send back an "error" code in the form of a NACK
// Forbidden access : master tries to read past the end of the allocated buffer
// Slave shall send back a NACK command and switch to the next statement (DATA transmitted and NACK received)
static uint8_t apply_slave_tx_data(const uint8_t id, const uint8_t status, const uint8_t data,
                                   const i2c_slave_handler_error_t handler_result)
{
    uint8_t twcr = get_slave_twcr_control(id);
    slave_received_bytes[id] = data;

    if ((I2C_SLAVE_HANDLER_ERROR_OK == handler_result)
        || (I2C_SLAVE_HANDLER_ERROR_OK_LAST_BYTE == handler_result))
    {
        *internal_configuration[id].handle._TWDR = data;
        if (I2C_SLAVE_HANDLER_ERROR_OK == handler_result)
        {
            twcr |= TWEA_MSK;
        }
        else
        {
            twcr &= ~TWEA_MSK;
        }
    }
    else
    {
        twcr &= ~TWEA_MSK;
        if (SLA_TX_DATA_TRANSMITTED_ACK == status)
        {
            *internal_configuration[id].handle._TWDR = 0U;
        }
        slave_tx_retries[id]++;
    }
    return twcr;
}

// TWI hardware does not let us resend last byte, so break transmission
// Signal to the application transmission is over
/* Re-enable this device to be addressed as a Slave, but switch to the non-addressed mode (a subsequent Start + Slave address will
   be needed to reinitiate a transmission) */
static uint8_t apply_slave_tx_over(const uint8_t id)
{
    uint8_t twcr = get_slave_twcr_control(id);
    slave_received_bytes[id] = 0U;
    twcr |= TWEA_MSK;
    internal_configuration[id].state = I2C_STATE_READY;
    slave_tx_retries[id] = 0U;
    return twcr;
}
#endif

#ifdef I2C_IMPLEM_SLAVE_RX
static inline bool is_slave_rx_address_status(const uint8_t status)
{
    return (SLA_RX_SLAVE_WRITE_ACK == status)
        || (SLA_RX_ARBITRATION_LOST_OWN_ADDR_RECEIVED_ACK == status)
        || (SLA_RX_GENERAL_CALL_RECEIVED_ACK == status)
        || (SLA_RX_ARBITRATION_LOST_GENERAL_CALL_RECEIVED_ACK == status);
}

static inline bool is_slave_rx_data_status(const uint8_t status)
{
    return is_slave_rx_address_status(status)
        || (SLA_RX_PREV_ADDRESSED_DATA_RECEIVED_ACK == status)
        || (SLA_RX_GENERAL_CALL_ADDRESSED_DATA_RECEIVED_ACK == status);
}

// Lock buffer in order to tell to the caller data is being used
/* Receiving I2C data, consumes it (application will know how to process it) */
/* Command handler has initialised data structures and buffer pointers */
// An error was encountered inside command handler
// First byte of data contains the command code
/* Write is accepted because we are still well inside the targeted buffer boundaries */
// Forbidden access : master tries to write past the end of the allocated buffer
// Slave shall send back a NACK command and switch to the next statement (DATA received and NACK sent)
static uint8_t apply_slave_rx_data(const uint8_t id, const i2c_slave_handler_error_t handler_result)
{
    uint8_t twcr = get_slave_twcr_control(id);
    if (I2C_SLAVE_HANDLER_ERROR_OK == handler_result)
    {
        twcr |= TWEA_MSK;
        slave_rx_processed_bytes[id]++;
    }
    else
    {
        twcr &= ~TWEA_MSK;
        slave_rx_retries[id]++;
    }
    return twcr;
}

/* When written in multi-mode I2C style, we may get a repeated start in the middle of a transmission */
// Unlock buffer because we can either be at the start of a new request from master (start again) or a real stop
// condition. So unlock the buffer now and eventually relock it afterwards.
// Signal to the application transmission is over
/* Only one byte processed : we have just consumed the opcode, ready to switch to the not addressed Slave mode
   And allow this slave to recognize its own address (or general call, if enabled) */
static uint8_t apply_slave_rx_over(const uint8_t id)
{
    uint8_t twcr = get_slave_twcr_control(id);
    twcr |= TWEA_MSK;
    slave_rx_processed_bytes[id] = 0U;
    internal_configuration[id].state = I2C_STATE_READY;
    return twcr;
}
#endif

#if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
static void complete_deferred_slave_step(const uint8_t id, uint8_t twcr)
{
    /* Critical: post-handler state and TWDR are already published. Clear the
       event and servicing flag, restore the shadow interrupt mode and release
       TWINT with one full write before interrupts can re-enter. */
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        if (internal_configuration[id].interrupt_enabled)
        {
            twcr |= TWIE_MSK;
        }
        else
        {
            twcr &= ~TWIE_MSK;
        }
        slave_event_kinds[id] = I2C_SLAVE_EVENT_NONE;
        slave_event_servicing[id] = false;
        advance_TWCR(id, twcr);
    }
}
#endif

static i2c_error_t service_slave_event(const uint8_t id)
{
#if defined(I2C_IMPLEM_SLAVE_TX) || defined(I2C_IMPLEM_SLAVE_RX)
    i2c_slave_event_kind_t kind = I2C_SLAVE_EVENT_NONE;
    i2c_error_t ret = I2C_ERROR_OK;
    uint8_t status = 0U;
    uint8_t data = 0U;

    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        if (slave_event_servicing[id])
        {
            ret = I2C_ERROR_WRONG_STATE;
        }
        else
        {
            kind = slave_event_kinds[id];
            status = slave_event_status[id];
            data = slave_event_data[id];
            if (I2C_SLAVE_EVENT_NONE != kind)
            {
                slave_event_servicing[id] = true;
            }
        }
    }

    if ((I2C_ERROR_OK != ret) || (I2C_SLAVE_EVENT_NONE == kind))
    {
        return ret;
    }

    #if !defined(I2C_IMPLEM_SLAVE_TX)
    (void) status; /* RX-only profiles do not need the captured TX status. */
    #endif

    /* Application code runs once, outside the atomic section, using only the
       captured status/data. Recursive same-id processing sees the servicing flag. */
    uint8_t callback_data = data;
    i2c_slave_handler_error_t handler_result = I2C_SLAVE_HANDLER_ERROR_OK;
    switch (kind)
    {
        #ifdef I2C_IMPLEM_SLAVE_TX
        case I2C_SLAVE_EVENT_TX_DATA:
            if (NULL == internal_configuration[id].slave.data_handler)
            {
                ret = I2C_ERROR_SLAVE_HANDLERS_NOT_SET;
            }
            else
            {
                handler_result = internal_configuration[id].slave.data_handler(&callback_data, I2C_REQUEST_READ);
            }
            break;
        case I2C_SLAVE_EVENT_TX_OVER:
            if (NULL == internal_configuration[id].slave.callback)
            {
                ret = I2C_ERROR_SLAVE_HANDLERS_NOT_SET;
            }
            else
            {
                (void) internal_configuration[id].slave.callback();
            }
            break;
        #endif
        #ifdef I2C_IMPLEM_SLAVE_RX
        case I2C_SLAVE_EVENT_RX_DATA:
            if (NULL == internal_configuration[id].slave.data_handler)
            {
                ret = I2C_ERROR_SLAVE_HANDLERS_NOT_SET;
            }
            else
            {
                handler_result = internal_configuration[id].slave.data_handler(&callback_data, I2C_REQUEST_WRITE);
            }
            break;
        case I2C_SLAVE_EVENT_RX_OVER:
            if (NULL == internal_configuration[id].slave.callback)
            {
                ret = I2C_ERROR_SLAVE_HANDLERS_NOT_SET;
            }
            else
            {
                (void) internal_configuration[id].slave.callback();
            }
            break;
        #endif
        default:
            ret = I2C_ERROR_WRONG_STATE;
            break;
    }

    if (I2C_ERROR_OK != ret)
    {
        internal_configuration[id].state = I2C_STATE_READY;
        complete_deferred_slave_step(id, get_slave_twcr_control(id) & ~TWEA_MSK);
        return ret;
    }

    uint8_t twcr = get_slave_twcr_control(id);
    switch (kind)
    {
        #ifdef I2C_IMPLEM_SLAVE_TX
        case I2C_SLAVE_EVENT_TX_DATA:
            twcr = apply_slave_tx_data(id, status, callback_data, handler_result);
            break;
        case I2C_SLAVE_EVENT_TX_OVER:
            twcr = apply_slave_tx_over(id);
            break;
        #endif
        #ifdef I2C_IMPLEM_SLAVE_RX
        case I2C_SLAVE_EVENT_RX_DATA:
            slave_received_bytes[id] = callback_data;
            twcr = apply_slave_rx_data(id, handler_result);
            break;
        case I2C_SLAVE_EVENT_RX_OVER:
            twcr = apply_slave_rx_over(id);
            break;
        #endif
        default:
            ret = I2C_ERROR_WRONG_STATE;
            break;
    }

    if (I2C_ERROR_OK == ret)
    {
        complete_deferred_slave_step(id, twcr);
    }
    else
    {
        internal_configuration[id].state = I2C_STATE_READY;
        complete_deferred_slave_step(id, get_slave_twcr_control(id) & ~TWEA_MSK);
    }
    return ret;
#else
    (void) id;
    return I2C_ERROR_OK;
#endif
}

static i2c_error_t i2c_slave_tx_process(const uint8_t id)
#ifndef I2C_IMPLEM_SLAVE_TX
{
   return i2c_disabled_process(id);
}
#else
{
    i2c_error_t ret = I2C_ERROR_OK;
    uint8_t status = 0U;
    ret = i2c_get_status_code(id, &status);
    if (I2C_ERROR_OK != ret)
    {
        // return here because if we can't read device's registers, we should stop any execution
        return ret;
    }

    // Check if handlers are set, otherwise abort execution
    if ((NULL == internal_configuration[id].slave.callback)
        || (NULL == internal_configuration[id].slave.data_handler))
    {
        // Clear TWINT before returning or the TWI interrupt vector would re-fire forever
        clear_twint(id);
        return I2C_ERROR_SLAVE_HANDLERS_NOT_SET;
    }

    // Interprete status code:
    if ((SLA_TX_OWN_ADDR_SLAVE_READ_ACK == status)
        || (SLA_TX_ARBITRATION_LOST_OWN_ADDR_RECEIVED_ACK == status)
        || (SLA_TX_DATA_TRANSMITTED_ACK == status))
    {
        uint8_t data = slave_received_bytes[id];
        if (i2c_in_isr)
        {
            defer_slave_event(id, I2C_SLAVE_EVENT_TX_DATA, status, data);
            return I2C_ERROR_OK;
        }
        ret = begin_slave_callback(id);
        if (I2C_ERROR_OK != ret)
        {
            return ret;
        }
        const i2c_slave_handler_error_t handler_result = internal_configuration[id].slave.data_handler(&data, I2C_REQUEST_READ);
        end_slave_callback(id);
        advance_TWCR(id, apply_slave_tx_data(id, status, data, handler_result));
        return I2C_ERROR_OK;
    }

    /* TWI hardware does not let us resend the last byte : transmission is over. */
    if (i2c_in_isr)
    {
        defer_slave_event(id, I2C_SLAVE_EVENT_TX_OVER, status, 0U);
        return I2C_ERROR_OK;
    }
    ret = begin_slave_callback(id);
    if (I2C_ERROR_OK != ret)
    {
        return ret;
    }
    (void) internal_configuration[id].slave.callback();
    end_slave_callback(id);
    advance_TWCR(id, apply_slave_tx_over(id));
    return I2C_ERROR_OK;
}
#endif


static i2c_error_t i2c_slave_rx_process(const uint8_t id)
#ifndef I2C_IMPLEM_SLAVE_RX
{
   return i2c_disabled_process(id);
}
#else
{
    i2c_error_t ret = I2C_ERROR_OK;
    uint8_t status = 0U;
    ret = i2c_get_status_code(id, &status);
    if (I2C_ERROR_OK != ret)
    {
        // return here because if we can't read device's registers, we should stop any execution
        return ret;
    }

    // Check if handlers are set, otherwise abort execution
    if ((NULL == internal_configuration[id].slave.callback)
        || (NULL == internal_configuration[id].slave.data_handler))
    {
        // Clear TWINT before returning or the TWI interrupt vector would re-fire forever
        clear_twint(id);
        return I2C_ERROR_SLAVE_HANDLERS_NOT_SET;
    }

    // Interprete status code:
    if (is_slave_rx_address_status(status) && (0U == slave_rx_processed_bytes[id]))
    {
        // Drop this byte as it only contains Slave device's address in TWDR
        /* Drop the address byte; subsequent statuses carry application data. */
        slave_rx_processed_bytes[id]++;
        clear_twint(id);
        return I2C_ERROR_OK;
    }

    if (is_slave_rx_data_status(status))
    {
        uint8_t data = *internal_configuration[id].handle._TWDR;
        if (i2c_in_isr)
        {
            defer_slave_event(id, I2C_SLAVE_EVENT_RX_DATA, status, data);
            return I2C_ERROR_OK;
        }
        slave_received_bytes[id] = data;
        ret = begin_slave_callback(id);
        if (I2C_ERROR_OK != ret)
        {
            return ret;
        }
        const i2c_slave_handler_error_t handler_result = internal_configuration[id].slave.data_handler(&data, I2C_REQUEST_WRITE);
        slave_received_bytes[id] = data;
        end_slave_callback(id);
        advance_TWCR(id, apply_slave_rx_data(id, handler_result));
        return I2C_ERROR_OK;
    }

    if (SLA_RX_START_STOP_COND_RECEIVED_WHILE_OPERATING == status)
    {
        if (i2c_in_isr)
        {
            defer_slave_event(id, I2C_SLAVE_EVENT_RX_OVER, status, 0U);
            return I2C_ERROR_OK;
        }
        ret = begin_slave_callback(id);
        if (I2C_ERROR_OK != ret)
        {
            return ret;
        }
        (void) internal_configuration[id].slave.callback();
        end_slave_callback(id);
        advance_TWCR(id, apply_slave_rx_over(id));
        return I2C_ERROR_OK;
    }

    /* If NACK was returned by this device while writing to it (the 2 above cases), this means the slave
       decides to break the data exchange. TWEA bit is enabled to tell the TWI hardware to
       still respond to its own address and General call if enabled */
    /* NACK or unexpected status : return to non-addressed slave mode. */
    uint8_t twcr = get_slave_twcr_control(id) | TWEA_MSK;
    internal_configuration[id].state = I2C_STATE_READY;
    slave_rx_processed_bytes[id] = 0U;
    slave_rx_retries[id] = 0U;
    advance_TWCR(id, twcr);
    return I2C_ERROR_OK;
}
#endif


static i2c_error_t process_helper_single(const uint8_t id)
{
    i2c_error_t ret = I2C_ERROR_OK;
    volatile uint8_t status = 0;
    ret = i2c_get_status_code(id, &status);
    if (I2C_ERROR_OK != ret)
    {
        /* I2C-M17 : never interpret a failed status read as bus status 0x00.
           In particular, do not dereference an invalidated TWCR handle here. */
        return ret;
    }

    // Forces I2C driver to restart the last communication
    if (status == (uint8_t) I2C_MISC_BUS_ERROR_ILLEGAL_START_STOP)
    {
        internal_configuration[id].state = I2C_STATE_READY;
        internal_configuration[id].request_type = I2C_REQUEST_IDLE;
        reset_i2c_master_buffer(id);
        #ifdef I2C_IMPLEM_MASTER_TX
        master_tx_retries[id] = 0U;
        #endif
        #ifdef I2C_IMPLEM_MASTER_RX
        master_rx_retries[id] = 0U;
        #endif

        // Release from BUS error state with one intentional TWINT clear (datasheet §26.7)
        advance_TWCR(id, *internal_configuration[id].handle._TWCR | TWSTO_MSK);

        // Tell to the upper layer a bus error occurred and some fixes need to be made
        // For instance, rebooting the screen controller is not a bad idea in such cases !
        return I2C_ERROR_BUS_ERROR_HARDWARE;
    }

    switch(internal_configuration[id].state)
    {
        /* TWINT is raised while no operation asked : this is the slave mode being activated by I2C bus */
        case I2C_STATE_READY:

            /* Wait and proceed current transfer, TWINT is low (=0) */
            if (status == (uint8_t) I2C_MISC_NO_RELEVANT_STATE)
            {
                break;
            }

            // Check if status code is somewhere inside SLAVE RX/TX status codes ranges
            if((status >= (uint8_t) SLA_RX_SLAVE_WRITE_ACK)
            && (status <= (uint8_t) SLA_RX_START_STOP_COND_RECEIVED_WHILE_OPERATING))
            {
                internal_configuration[id].state = I2C_STATE_SLAVE_RECEIVING;
                ret = i2c_slave_rx_process(id);
            }
            else if((status >= (uint8_t) SLA_TX_OWN_ADDR_SLAVE_READ_ACK)
                 && (status <= (uint8_t) SLA_TX_LAST_DATA_TRANSMITTED_ACK))
            {
                internal_configuration[id].state = I2C_STATE_SLAVE_TRANSMITTING;
                ret = i2c_slave_tx_process(id);
            }
            else
            {
                /* Unhandled status while READY (e.g. a leftover master status after an aborted
                   transfer) : clear TWINT so the TWI interrupt vector does not re-fire forever
                   (TWINT is only cleared by writing 1 to it, datasheet TWCR bit 7) */
                clear_twint(id);
            }
            break;

        // handles Multi-mode read operation (write + repeated start + read + stop)
        case I2C_STATE_MASTER_TX_FINISHED:
            if (I2C_REQUEST_READ == internal_configuration[id].request_type)
            {
                internal_configuration[id].state = I2C_STATE_MASTER_RECEIVING;
                ret = i2c_master_rx_process(id);
            }
            else
            {
                internal_configuration[id].request_type = I2C_REQUEST_IDLE;
                internal_configuration[id].state = I2C_STATE_READY;

                // Soft-unlock data buffer
                master_buffer[id].i2c_buffer.locked = false;
            }
            break;

        // We go there whenever read command completes and has sent a Stop condition over the line
        case I2C_STATE_MASTER_RX_FINISHED:
            internal_configuration[id].request_type = I2C_REQUEST_IDLE;
            internal_configuration[id].state = I2C_STATE_READY;

            // Soft-unlock data buffer
            master_buffer[id].i2c_buffer.locked = false;
            break;

        /* Either a Start condition written from i2c_write was sent or a Tx operation is already ongoing */
        case I2C_STATE_MASTER_TRANSMITTING:
            if (is_twint_set(id))
            {
                ret = i2c_master_tx_process(id);
            }
            break;

        /* Either a Start condition was written from i2c_read or a Rx operation is already ongoing */
        case I2C_STATE_MASTER_RECEIVING:
            if (is_twint_set(id))
            {
                ret = i2c_master_rx_process(id);
            }
            break;

        /* A Slave receive operation is ongoing */
        case I2C_STATE_SLAVE_TRANSMITTING:
            if (is_twint_set(id))
            {
                ret = i2c_slave_tx_process(id);
            }
            break;

        /* A Slave receive operation is ongoing */
        case I2C_STATE_SLAVE_RECEIVING:
            /* Same TWINT guard as the other states : while TWINT=0 a byte is mid-transfer
               and TWDR does not hold valid data yet, so the handler shall not run */
            if (is_twint_set(id))
            {
                ret = i2c_slave_rx_process(id);
            }
            break;

        /* Normal behavior of I2C device when waiting for a transaction to finish */
        case I2C_STATE_DEVICE_BUSY:
            if (is_twint_set(id))
            {
                internal_configuration[id].state = I2C_STATE_READY;
            }
            ret = I2C_ERROR_OK;
            break;

        default:
            /* Do nothing otherwise */
            ret = I2C_ERROR_WRONG_STATE;

            // Soft-unlock data buffer
            master_buffer[id].i2c_buffer.locked = false;
            break;
    }
    return ret;
}

/* Iterates over available i2c devices to find which one needs servicing */
#pragma GCC push_options
#pragma GCC optimize ("unroll-loops")
static void process_helper(void)
{
    for(uint8_t i = 0 ; i < I2C_DEVICES_COUNT ; i++)
    {
        /* Uninitialised instances have NULL register pointers and must be
           skipped. In interrupt mode only the ISR advances hardware state. */
        if (internal_configuration[i].is_initialised
            && internal_configuration[i].interrupt_enabled
            && !is_slave_event_pending(i)
            && !is_slave_event_servicing(i)
            && is_handle_initialised(i)
            && (0U != (*internal_configuration[i].handle._TWCR & TWIE_MSK))
            && is_twint_set(i))
        {
            const i2c_error_t ret = process_helper_single(i);
            if ((I2C_ERROR_OK != ret) && (I2C_ERROR_OK == internal_configuration[i].pending_error))
            {
                /* Preserve the first error until the main context collects it. */
                internal_configuration[i].pending_error = ret;
            }
        }
    }
}
#pragma GCC pop_options

i2c_error_t i2c_process(const uint8_t id)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (!internal_configuration[id].is_initialised)
    {
        return I2C_ERROR_NOT_INITIALISED;
    }

    i2c_error_t ret = I2C_ERROR_OK;
    if (!internal_configuration[id].interrupt_enabled
        && !is_slave_event_pending(id)
        && !is_slave_event_servicing(id))
    {
        ret = process_helper_single(id);
    }

    const i2c_error_t event_ret = service_slave_event(id);
    if (I2C_ERROR_OK != event_ret)
    {
        /* Deferred callback errors take precedence over a simultaneous polling error. */
        ret = event_ret;
    }

    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        if (I2C_ERROR_OK != internal_configuration[id].pending_error)
        {
            ret = internal_configuration[id].pending_error;
            internal_configuration[id].pending_error = I2C_ERROR_OK;
        }
    }
    return ret;
}

i2c_error_t i2c_write(const uint8_t id, const uint8_t target_address , uint8_t * const buffer, const uint8_t length, const uint8_t retries)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == buffer)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (false == internal_configuration[id].is_initialised)
    {
        return I2C_ERROR_NOT_INITIALISED;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (I2C_MAX_ADDRESS < target_address)
    {
        return I2C_ERROR_INVALID_ADDRESS;
    }

    uint8_t status_code = 0U;
    i2c_error_t err = i2c_get_status_code(id, &status_code);

    if (I2C_ERROR_OK != err)
    {
        return err;
    }

    // Check if device is already processing
    // Or I2C is not in its idling state (248) and twint is not set
    /* Check if device is already processing. A reset buffer (data == NULL)
       permits recovery after disable/bus error even when TWSR retains a stale
       status; a published transaction keeps the TWINT/status busy check. */
    if (I2C_STATE_READY != internal_configuration[id].state
    || ((NULL != master_buffer[id].i2c_buffer.data)
        && (status_code != (uint8_t)I2C_MISC_NO_RELEVANT_STATE)
        && !is_twint_set(id)
        && status_code != (uint8_t) I2C_MISC_BUS_ERROR_ILLEGAL_START_STOP))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }

    // Devices with OP Code needs 2 bytes whereas other simple devices such as IO expander sometimes does not implement OP Codes
    // and directly expose functionality using their input register only
    if (length < MINIMUM_REQUEST_SIZE)
    {
        return I2C_ERROR_REQUEST_TOO_SHORT;
    }

    // Reject requests that are bigger than available buffer
    if (length > I2C_MAX_BUFFER_SIZE)
    {
        return I2C_ERROR_REQUEST_TOO_LONG;
    }

    /* Critical: keep the final READY check, 16-bit buffer publication, state
       publication and the single START write indivisible against the ISR.
       Otherwise the ISR could complete the old transaction mid-publication or
       observe the new buffer before its state and START are visible. */
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        status_code = 0U;
        err = i2c_get_status_code(id, &status_code);
        if ((I2C_ERROR_OK == err)
            && ((I2C_STATE_READY != internal_configuration[id].state)
                || ((NULL != master_buffer[id].i2c_buffer.data)
                    && (status_code != (uint8_t)I2C_MISC_NO_RELEVANT_STATE)
                    && !is_twint_set(id)
                    && (status_code != (uint8_t)I2C_MISC_BUS_ERROR_ILLEGAL_START_STOP))))
        {
            err = I2C_ERROR_ALREADY_PROCESSING;
        }

        if (I2C_ERROR_OK == err)
        {
            // Don't forget to lock the buffer to inform the end user it is still being used and shall not be modified
            master_buffer[id].i2c_buffer.data = buffer;
            master_buffer[id].i2c_buffer.locked = true;
            master_buffer[id].i2c_buffer.length = length;

            master_buffer[id].index = 0;
            master_buffer[id].retries = retries;
            master_buffer[id].has_opcode = false;
            master_buffer[id].target_address = target_address;
            master_buffer[id].command = (target_address << 1U) | I2C_CMD_WRITE_BIT;
            #ifdef I2C_IMPLEM_MASTER_TX
            master_tx_retries[id] = 0U;
            #endif

            /* Switch internal state to master TX state and send a start condition on I2C bus */
            internal_configuration[id].state = I2C_STATE_MASTER_TRANSMITTING;
            internal_configuration[id].request_type = I2C_REQUEST_WRITE;
            /* Same TWINT-safe form as i2c_read : mask TWINT out of the written value so a
               pending flag is preserved, then clear TWINT explicitly to launch the START */
            advance_TWCR(id, *internal_configuration[id].handle._TWCR | TWSTA_MSK);
        }
    }

    return err;
}

i2c_error_t i2c_read(const uint8_t id, const uint8_t target_address, uint8_t * const buffer, const uint8_t length, const bool has_opcode, const uint8_t retries)
{
    if (!is_id_valid(id))
    {
        return I2C_ERROR_DEVICE_NOT_FOUND;
    }
    if (NULL == buffer)
    {
        return I2C_ERROR_NULL_POINTER;
    }
    if (false == internal_configuration[id].is_initialised)
    {
        return I2C_ERROR_NOT_INITIALISED;
    }
    if (is_slave_event_active(id))
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (I2C_MAX_ADDRESS < target_address)
    {
        return I2C_ERROR_INVALID_ADDRESS;
    }
    // Don't check TWINT because when we try to use the driver for the first time,
    // TWI hardware does not know yet if an operation is ongoing and puts itself in a
    // waiting mode by default. This implies that TWINT is never set when the device boots up
    // because TWI hardware is waiting either for a request to be sent by itself as master or to receive data on I2C
    // bus.
    if (I2C_STATE_READY != internal_configuration[id].state)
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }
    if (length < MINIMUM_REQUEST_SIZE)
    {
        return I2C_ERROR_REQUEST_TOO_SHORT;
    }
    if (length > I2C_MAX_BUFFER_SIZE)
    {
        return I2C_ERROR_REQUEST_TOO_LONG;
    }
    /* When an opcode is sent first, it consumes one byte of the buffer during the TX phase :
       at least one payload byte shall remain, otherwise the RX phase would store received
       bytes past the end of the caller buffer (unbounded OOB write) */
    if ((true == has_opcode) && (length < 2U))
    {
        return I2C_ERROR_REQUEST_TOO_SHORT;
    }

    i2c_error_t ret = I2C_ERROR_OK;
    /* Critical: as in i2c_write(), protect the final READY check and the whole
       buffer/state/START publication from an intervening ISR. No callback or
       multi-step TWCR transaction is included in this section. */
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        if (I2C_STATE_READY != internal_configuration[id].state)
        {
            ret = I2C_ERROR_ALREADY_PROCESSING;
        }
        else
        {
            /* Initialises internal buffer with supplied data */
            master_buffer[id].i2c_buffer.data = buffer;
            master_buffer[id].i2c_buffer.locked = true;
            master_buffer[id].i2c_buffer.length = length;

            master_buffer[id].index = 0;
            master_buffer[id].retries = retries;
            master_buffer[id].has_opcode = has_opcode;
            master_buffer[id].target_address = target_address;
            #ifdef I2C_IMPLEM_MASTER_TX
            master_tx_retries[id] = 0U;
            #endif
            #ifdef I2C_IMPLEM_MASTER_RX
            master_rx_retries[id] = 0U;
            #endif

            // Send opcode to slave device using a regular I2C master TX transmission
            if (true == has_opcode)
            {
                // First we need to write an operation code to our slave, so first send its address in write mode
                // Then once addressing is done and opcode is sent, switch to read mode !
                master_buffer[id].command = (target_address << 1U) | I2C_CMD_WRITE_BIT;

                /* Switch internal state to master TX state and send a start condition on I2C bus */
                internal_configuration[id].state = I2C_STATE_MASTER_TRANSMITTING;
            }
            else
            {
                // No opcode requested so we can directly address our slave straight away in read mode
                master_buffer[id].command = (target_address << 1U) | I2C_CMD_READ_BIT;

                /* Switch internal state to master TX state and send a start condition on I2C bus */
                internal_configuration[id].state = I2C_STATE_MASTER_RECEIVING;
            }
            internal_configuration[id].request_type = I2C_REQUEST_READ;
            advance_TWCR(id, *internal_configuration[id].handle._TWCR | TWSTA_MSK);
        }
    }

    return ret;
}

bool i2c_is_master_buffer_locked(const uint8_t id)
{
    /* Fail closed on invalid id (I2C-N1) : an unknown buffer state must not permit the
       caller to modify a buffer the driver might still be using -> report "locked" */
    if (!is_id_valid(id))
    {
        return true;
    }
    bool locked = true;
    I2C_ATOMIC_BLOCK(I2C_ATOMIC_RESTORESTATE)
    {
        locked = master_buffer[id].i2c_buffer.locked;
    }
    return locked;
}

void i2c_twi_isr_handler(void)
{
    /* The ISR vector itself is wired by the application (see i2c.h), keeping the driver
       portable across MCUs ; this handler only advances the internal state machine */
    i2c_in_isr = true;
    process_helper();
    i2c_in_isr = false;
}

static void i2c_handle_vcopy(i2c_handle_t * dest, volatile i2c_handle_t const * const src)
{
    if (NULL == dest || NULL == src)
    {
        return;
    }

    dest->_TWAMR = src->_TWAMR;
    dest->_TWAR = src->_TWAR;
    dest->_TWBR = src->_TWBR;
    dest->_TWCR = src->_TWCR;
    dest->_TWDR = src->_TWDR;
    dest->_TWSR = src->_TWSR;
}

static void i2c_handle_copyv(volatile i2c_handle_t * dest, i2c_handle_t const * const src)
{
    if (NULL == dest || NULL == src)
    {
        return;
    }

    dest->_TWAMR = src->_TWAMR;
    dest->_TWAR = src->_TWAR;
    dest->_TWBR = src->_TWBR;
    dest->_TWCR = src->_TWCR;
    dest->_TWDR = src->_TWDR;
    dest->_TWSR = src->_TWSR;
}
