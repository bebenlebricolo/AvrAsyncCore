#include "io.h"
#include "io_reg.h"

#include <stddef.h>

static bool initialised = false;

static io_port_config_t * port_lut[IO_PORT_COUNT] =
{
    &io_reg_config.porta_cfg,
    &io_reg_config.portb_cfg,
    &io_reg_config.portc_cfg,
    &io_reg_config.portd_cfg
};

static inline io_error_t check_index(const uint8_t index);

/**
 * @brief validates the port/pin fields of an application-provided LUT entry.
 *
 * io_pins_lut[] is filled by application code and is the driver's only line of
 * defense: an out-of-range port would index past port_lut[] (garbage pointer
 * dereference) and a pin >= 8 would be an undefined shift.
 * @param[in] io : LUT entry to validate
 * @return true if the entry can be safely used to address a port/pin
*/
static inline bool is_pin_config_valid(const io_t * const io);

/**
 * @brief tells whether a LUT entry was left unpopulated by application code.
 *
 * Statically initialized LUTs have their unused entries all-zero (port A /
 * pin 0 / tristate / low). Those entries are skipped so that io_init/io_deinit
 * do not force port A pin 0 as a side effect on a pin the app may not manage.
 * @param[in] io : LUT entry to inspect
 * @return true if the entry is all-zero, i.e. unpopulated
*/
static inline bool is_pin_unused(const io_t * const io);

/**
 * @brief validates the three register pointers of a single port configuration.
 * @param[in] config : port configuration to validate
 * @return true if port_reg, pin_reg and ddr_reg are all non-NULL
*/
static inline bool is_port_reg_config_valid(const io_port_config_t * const config);

/**
 * @brief validates the whole application-provided register handle (io_reg_config).
 *
 * io_reg_config is wired once by application code and is the driver's only line of
 * defense: any NULL register pointer would be dereferenced on the next register
 * access. All 13 pointers (mcucr_reg + 4 ports x 3 registers) must be wired.
 * @return true if every register pointer of io_reg_config is non-NULL
*/
static inline bool is_reg_config_valid(void);

static inline void configure_single_pin(io_port_config_t * config, io_t * io)
{
    if(io->direction == IO_OUT_PUSH_PULL)
    {
        *config->ddr_reg |= (1 << io->pin);
        if (io->state == IO_STATE_LOW)
        {
            *config->port_reg &= ~(1 << io->pin);
        }
        else if (io->state == IO_STATE_HIGH)
        {
            *config->port_reg |= (1 << io->pin);
        }
        // IO_STATE_UNDEFINED: leave the pin level untouched (same semantics as io_write)
    }
    else
    {
        *config->ddr_reg &= ~(1 << io->pin);
        if (io->direction == IO_IN_PULL_UP)
        {
            *config->port_reg |= (1 << io->pin);
        }
        else
        {
            *config->port_reg &= ~(1 << io->pin);
        }
    }
}

io_error_t io_init(void)
{
    // Skip reinitialisation if driver is already initialised
    if(initialised)
    {
        return IO_ERROR_ALREADY_INITIALISED;
    }

    // The register handle comes from application code: reject any NULL
    // register pointer before touching the hardware
    if (!is_reg_config_valid())
    {
        return IO_ERROR_NULL_HANDLE;
    }

    bool needs_pull_up = false;
    for (uint8_t i = 0 ; i < IO_MAX_PINS ; i++)
    {
        io_t * io = &io_pins_lut[i];
        // Skip unpopulated entries instead of configuring port A pin 0 by default
        if (is_pin_unused(io))
        {
            continue;
        }
        // The LUT comes from application code: reject invalid port/pin before
        // using them to address port_lut[] or shift a pin mask
        if (!is_pin_config_valid(io))
        {
            return IO_ERROR_CONFIG;
        }
        configure_single_pin(port_lut[io->port], io);
        needs_pull_up |= (io->direction == IO_IN_PULL_UP);
    }

    // Only enables pull ups if requested.
    // On AVR, the PUD bit (MCUCR.4) *disables* all internal pull-ups when set,
    // so it must be cleared for the requested pull-ups to actually be active.
    if (true == needs_pull_up)
    {
        *io_reg_config.mcucr_reg &= ~PUD_MSK;
    }

    initialised = true;
    return IO_ERROR_OK;
}

io_error_t io_deinit(void)
{
    // Reject action if not initialised (consistent with io_init's
    // ALREADY_INITIALISED guard and with io_read/io_write)
    if (false == initialised)
    {
        return IO_ERROR_NOT_INITIALISED;
    }

    // Reject deinit if the register handle is no longer valid: the pin loop and
    // the PUD write below would dereference NULL pointers. The driver stays
    // initialised so the application can fix the wiring and retry deinit.
    if (!is_reg_config_valid())
    {
        return IO_ERROR_NULL_HANDLE;
    }

    for (uint8_t i = 0 ; i < IO_MAX_PINS ; i++)
    {
        // Copy the io as we don't want to modify original io configuration in-place
        // with this function
        io_t io = io_pins_lut[i];
        // Skip unpopulated entries, then invalid ones, instead of
        // addressing port_lut[] out of bounds or touching unused pins
        if (is_pin_unused(&io) || !is_pin_config_valid(&io))
        {
            continue;
        }
        io.direction = IO_IN_TRISTATE;
        configure_single_pin(port_lut[io.port], &io);
    }
    // Disables pull ups globally (setting PUD disables all internal pull-ups)
    *io_reg_config.mcucr_reg |= PUD_MSK;
    initialised = false;
    return IO_ERROR_OK;
}

bool io_is_initialised(void)
{
    return initialised;
}

io_error_t io_read(const uint8_t index, io_state_t * const state)
{
    if (NULL == state)
    {
        return IO_ERROR_NULL_POINTER;
    }

    io_error_t ret = check_index(index);
    if(IO_ERROR_OK != ret)
    {
        return ret;
    }

    // Reject action if not initialised (because we might be messing up with the pins which might be in the wrong state)
    if(false == initialised)
    {
        return IO_ERROR_NOT_INITIALISED;
    }

    io_t * io = &io_pins_lut[index];
    if (!is_pin_config_valid(io))
    {
        return IO_ERROR_CONFIG;
    }
    // Defensively reject a NULL pin_reg on the selected port only: the full
    // handle is validated once at init, this keeps the hot path cheap
    if (NULL == port_lut[io->port]->pin_reg)
    {
        return IO_ERROR_NULL_HANDLE;
    }
    *state = (io_state_t) ((*port_lut[io->port]->pin_reg & (1 << io->pin)) >> io->pin);
    return ret;
}

io_error_t io_write(const uint8_t index, const io_state_t state)
{
    io_error_t ret = check_index(index);
    if(IO_ERROR_OK != ret)
    {
        return ret;
    }

    // Reject action if not initialised (because we might be messing up with the pins which might be in the wrong state)
    if(false == initialised)
    {
        return IO_ERROR_NOT_INITIALISED;
    }

    io_t * io = &io_pins_lut[index];
    if (!is_pin_config_valid(io))
    {
        return IO_ERROR_CONFIG;
    }
    // Defensively reject a NULL port_reg on the selected port only: the full
    // handle is validated once at init, this keeps the hot path cheap
    if (NULL == port_lut[io->port]->port_reg)
    {
        return IO_ERROR_NULL_HANDLE;
    }
    switch (state)
    {
    case IO_STATE_HIGH:
        *port_lut[io->port]->port_reg |= (1 << io->pin);
        break;

    case IO_STATE_LOW :
        *port_lut[io->port]->port_reg &= ~(1 << io->pin);
        break;

    // Undefined state is used by other drivers to indicate "do not interact with this pin"
    case IO_STATE_UNDEFINED :
    default:
        ret = IO_ERROR_CONFIG;
        break;
    }
    return ret;
}

static inline io_error_t check_index(const uint8_t index)
{
    if(index >= IO_MAX_PINS)
    {
        return IO_ERROR_INDEX_OUT_OF_RANGE;
    }
    return IO_ERROR_OK;
}

static inline bool is_pin_config_valid(const io_t * const io)
{
    return (io->port < IO_PORT_COUNT) && (io->pin < 8U);
}

static inline bool is_pin_unused(const io_t * const io)
{
    return (io->port == IO_PORT_A) && (io->pin == 0U)
        && (io->direction == IO_IN_TRISTATE) && (io->state == IO_STATE_LOW);
}

static inline bool is_port_reg_config_valid(const io_port_config_t * const config)
{
    return (NULL != config->port_reg) && (NULL != config->pin_reg) && (NULL != config->ddr_reg);
}

static inline bool is_reg_config_valid(void)
{
    return (NULL != io_reg_config.mcucr_reg)
        && is_port_reg_config_valid(&io_reg_config.porta_cfg)
        && is_port_reg_config_valid(&io_reg_config.portb_cfg)
        && is_port_reg_config_valid(&io_reg_config.portc_cfg)
        && is_port_reg_config_valid(&io_reg_config.portd_cfg);
}
