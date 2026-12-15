#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

#include "io.h"

typedef struct
{
    io_state_t states[IO_MAX_PINS];      /**< Last written state of each io pin          */
    bool written[IO_MAX_PINS];           /**< Tells if a pin has been written at least once */
    uint8_t write_count;                /**< Total amount of io_write calls             */
} io_stub_configuration_t;

void io_stub_reset(void);
io_stub_configuration_t * io_stub_get_config(void);

extern bool io_stub_initialised;

#ifdef __cplusplus
}
#endif
