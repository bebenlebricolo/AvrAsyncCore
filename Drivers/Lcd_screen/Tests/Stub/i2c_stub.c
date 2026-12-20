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
#include <string.h>

/* Data section */
i2c_stub_buffer_t i2c_stub_buffer = {0};
static bool is_new = false;
static bool force_error_on_next_calls = false;
static i2c_error_t next_error = I2C_ERROR_OK;
static i2c_state_t forced_state = I2C_STATE_READY;


/* Functions defition */

void i2c_stub_clear(void)
{
    is_new = false;
    force_error_on_next_calls = false;
    next_error = I2C_ERROR_OK;
    forced_state = I2C_STATE_READY;
    reset_i2c_stub_buffer();
}

void i2c_stub_force_error_on_next_calls(const i2c_error_t p_next_error)
{
    force_error_on_next_calls = true;
    next_error = p_next_error;
}

void i2c_stub_force_state(const i2c_state_t p_forced_state)
{
    forced_state = p_forced_state;
}

i2c_error_t i2c_get_state(const uint8_t id, i2c_state_t * const state)
{
    (void) id;
    *state = forced_state;
    return I2C_ERROR_OK;
}


i2c_error_t i2c_write(const uint8_t id, const uint8_t target_address , uint8_t * const buffer, const uint8_t length, const uint8_t retries){
    (void) id;
    (void) target_address;
    (void) retries;

    if (I2C_STATE_READY != forced_state)
    {
        return I2C_ERROR_ALREADY_PROCESSING;
    }

    if ((force_error_on_next_calls) && (I2C_ERROR_OK != next_error))
    {
        return next_error;
    }

    i2c_stub_buffer.buffer = buffer;
    i2c_stub_buffer.length = length;
    is_new = true;
    return I2C_ERROR_OK;
}

bool i2c_stub_get_buffer_content(const uint8_t index, uint8_t * const value, bool * const is_new_value)
{
    if (index >= i2c_stub_buffer.length)
    {
        return false;
    }

    *value = i2c_stub_buffer.buffer[index];
    *is_new_value = is_new;

    // Consume is_new so that we need a new call to i2c_write to enable is_new back again
    is_new = false;

    return true;
}

bool i2c_stub_data_was_sent(void)
{
    bool out = is_new;
    is_new = false;
    return out;
}



void reset_i2c_stub_buffer(void)
{
    memset(&i2c_stub_buffer, 0, sizeof(i2c_stub_buffer_t));
}