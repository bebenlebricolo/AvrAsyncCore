#include "io.h"
#include "io_stub.h"

bool io_stub_initialised = false;
static io_stub_configuration_t configuration = {0};

io_error_t io_write(const uint8_t index, const io_state_t state)
{
    if (index >= IO_MAX_PINS)
    {
        return IO_ERROR_INDEX_OUT_OF_RANGE;
    }

    configuration.states[index] = state;
    configuration.written[index] = true;
    configuration.write_count++;

    return IO_ERROR_OK;
}

void io_stub_reset(void)
{
    for (uint8_t i = 0 ; i < IO_MAX_PINS ; i++)
    {
        configuration.states[i] = IO_STATE_UNDEFINED;
        configuration.written[i] = false;
    }
    configuration.write_count = 0;
}

io_stub_configuration_t * io_stub_get_config(void)
{
    return &configuration;
}
