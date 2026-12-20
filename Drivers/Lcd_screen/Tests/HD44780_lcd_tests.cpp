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

#include "gtest/gtest.h"
#include "HD44780_lcd.h"
#include "HD44780_lcd_private.h"

#include <queue>
#include <vector>
#include <cstring>

// Stubs
#include "i2c.h"
#include "timebase.h"

template<typename T>
struct CircularBuffer
{
    CircularBuffer(){}
    CircularBuffer(const std::vector<T>& p_vect) : values(p_vect) {}

    T* next()
    {
        T * out = nullptr;
        if ((values.size() != 0U) && (index < values.size()))
        {
            out = &(values[index]);
            ++index;
            index %= values.size();
        }
        return out;
    }

    T* previous()
    {
        T * out = nullptr;
        if (0 != values.size())
        {
            if (index == 0)
            {
                index = values.size() - 1;
            }
            out = &(values[index]);
        }
        return out;
    }

    void operator= (const std::vector<T>& other)
    {
        values = other;
        index = 0;
    }

    void clear()
    {
        values.clear();
        index = 0;
    }

    T* operator[](const size_t p_index)
    {
        return &(values[p_index]);
    }

protected:
    std::vector<T> values;
    size_t index = 0;
};

TEST(CircularBufferTest, AssignmentResetsIndexAndBoundsNext)
{
    CircularBuffer<int> buffer;
    buffer = std::vector<int> {1, 2, 3, 4};
    ASSERT_NE(nullptr, buffer.next());
    ASSERT_NE(nullptr, buffer.next());

    buffer = std::vector<int> {9, 8};
    int* value = buffer.next();
    ASSERT_NE(nullptr, value);
    EXPECT_EQ(9, *value);

    value = buffer.next();
    ASSERT_NE(nullptr, value);
    EXPECT_EQ(8, *value);

    value = buffer.next();
    ASSERT_NE(nullptr, value);
    EXPECT_EQ(9, *value);

    buffer.clear();
    EXPECT_EQ(nullptr, buffer.next());
}

class LcdScreenTestFixtureBase : public ::testing::Test
{
public:
    hd44780_lcd_config_t config;
    process_commands_sequencer_t* command_sequencer = nullptr;
    internal_configuration_t* internal_configuration = nullptr;

    void SetUp() override
    {
        ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_get_default_config(&config));
        get_process_command_sequencer(&command_sequencer);
        get_internal_configuration(&internal_configuration);
    }

    void TearDown() override
    {
        hd44780_lcd_driver_reset();
        i2c_stub_clear();
        timebase_stub_clear();
        command_sequencer = nullptr;
        internal_configuration = nullptr;
    }

    virtual void process_command() = 0;

    void stub_timings()
    {
        timebase_stub_clear();
        uint16_t stubbed_durations[6U] = {40, 2, 5, 2, 2, 2};
        uint16_t stubbed_ticks[12U] = {0,4,12,35,50,76,82,112,123,145,165,175};
        timebase_stub_set_durations(stubbed_durations, 6U);
        timebase_stub_set_times(stubbed_ticks, 12U);
    }

    bool command_sequencer_is_reset()
    {
        bool out = true;
        out &= command_sequencer->sequence.count == 0;
        out &= command_sequencer->sequence.first_pass == true;
        out &= command_sequencer->sequence.lower_bits == false;
        out &= command_sequencer->sequence.pulse_sent == false;
        out &= command_sequencer->sequence.waiting == false;
        return out;
    }
};

class LcdScreenTestFixtureOk : public LcdScreenTestFixtureBase
{
public:
    void process_command() override
    {
        sent_data_bytes.clear();
        sent_i2c_buffers.clear();

        stub_timings();
        auto error = HD44780_LCD_ERROR_OK;
        auto state = HD44780_LCD_STATE_READY;
        do
        {
            error = hd44780_lcd_process();
            sent_data_bytes.push_back(get_data_byte());

            uint8_t current_i2c_buffer = 0;
            bool is_new_buffer = false;
            (void) i2c_stub_get_buffer_content(0, &current_i2c_buffer, &is_new_buffer);
            if (is_new_buffer)
            {
                sent_i2c_buffers.push_back(current_i2c_buffer);
            }

            EXPECT_EQ(HD44780_LCD_ERROR_OK, error);
            state = hd44780_lcd_get_state();
        } while (HD44780_LCD_STATE_READY != state);

        filtered_data_bytes_vect = remove_adjacent_duplicates(sent_data_bytes);
        filtered_i2c_buffers_vect = remove_adjacent_duplicates(sent_i2c_buffers);
    }

    template <typename T>
    std::vector<T> remove_adjacent_duplicates(const std::vector<T>& vector)
    {
        if (vector.size() == 0)
        {
            return vector;
        }

        std::vector<T> out;
        T prev = vector[0];
        out.push_back(prev);
        for (uint64_t i = 1 ; i < vector.size() ; i++)
        {
            if(vector[i] != prev)
            {
                out.push_back(vector[i]);
                prev = vector[i];
            }
        }
        return out;
    }

    std::vector<uint8_t> sent_data_bytes;
    std::vector<uint8_t> sent_i2c_buffers;
    std::vector<uint8_t> filtered_data_bytes_vect;
    std::vector<uint8_t> filtered_i2c_buffers_vect;
};

class LcdScreenTestFixtureWithI2cErrors : public LcdScreenTestFixtureBase
{
public:
    LcdScreenTestFixtureWithI2cErrors()
    {}

    void process_command() override
    {
        stub_timings();
        auto error = HD44780_LCD_ERROR_OK;
        auto state = HD44780_LCD_STATE_READY;
        do
        {
            i2c_error_t * next_error = i2c_error_collection.next();
            if (nullptr != next_error)
            {
                i2c_stub_force_error_on_next_calls(*next_error);
            }
            else
            {
                i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
            }

            error = hd44780_lcd_process();

            if (i2c_stub_data_was_sent()
            && (nullptr != next_error && *next_error != I2C_ERROR_OK))
            {
                EXPECT_NE(HD44780_LCD_ERROR_OK, error);
            }
            state = hd44780_lcd_get_state();
        } while (HD44780_LCD_STATE_READY != state);
    }

    CircularBuffer<i2c_error_t> i2c_error_collection;
};

TEST(hd44780_lcd_screen_api_tests, test_i2c_stub_rejected_writes_are_not_delivered)
{
    i2c_stub_clear();
    uint8_t value = 0xA5U;

    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    EXPECT_EQ(I2C_ERROR_DEVICE_NOT_FOUND, i2c_write(0U, 0x27U, &value, 1U, 3U));
    EXPECT_FALSE(i2c_stub_data_was_sent());

    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
    i2c_stub_force_state(I2C_STATE_MASTER_TRANSMITTING);
    EXPECT_EQ(I2C_ERROR_ALREADY_PROCESSING, i2c_write(0U, 0x27U, &value, 1U, 3U));
    EXPECT_FALSE(i2c_stub_data_was_sent());

    i2c_stub_force_state(I2C_STATE_READY);
    ASSERT_EQ(I2C_ERROR_OK, i2c_write(0U, 0x27U, &value, 1U, 3U));

    uint8_t sent_value = 0U;
    bool is_new = false;
    ASSERT_TRUE(i2c_stub_get_buffer_content(0U, &sent_value, &is_new));
    EXPECT_TRUE(is_new);
    EXPECT_EQ(value, sent_value);

    i2c_stub_clear();
    EXPECT_FALSE(i2c_stub_data_was_sent());
}

TEST(hd44780_lcd_screen_api_tests, test_timebase_stub_tick_copy_and_empty_fifo)
{
    const uint16_t ticks[12U] = {0U, 4U, 12U, 35U, 50U, 76U, 82U, 112U, 123U, 145U, 165U, 175U};
    timebase_stub_set_times(ticks, 12U);
    for (uint8_t i = 0U ; i < 12U ; i++)
    {
        uint16_t tick = 0U;
        ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_get_tick(0U, &tick));
        EXPECT_EQ(ticks[i], tick);
    }

    timebase_stub_clear();
    for (uint8_t i = 0U ; i < 45U ; i++)
    {
        uint16_t duration = 123U;
        ASSERT_EQ(TIMEBASE_ERROR_OK, timebase_get_duration_now(0U, nullptr, &duration));
        EXPECT_EQ(0U, duration);
    }
}

TEST(hd44780_lcd_screen_api_tests, test_default_config)
{
    hd44780_lcd_driver_reset();
    hd44780_lcd_config_t config;
    hd44780_lcd_config_t * nullconfig = nullptr;
    memset(&config, 0, sizeof(hd44780_lcd_config_t));

    auto error = hd44780_lcd_get_default_config(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    error = hd44780_lcd_get_default_config(nullconfig);
    ASSERT_EQ(HD44780_LCD_ERROR_NULL_POINTER, error);

    process_commands_sequencer_t * command_sequencer;
    get_process_command_sequencer(&command_sequencer);
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_EQ(get_data_byte(), 0);
    ASSERT_EQ(get_i2c_buffer(), 0);
    ASSERT_EQ(hd44780_lcd_get_last_error(), HD44780_LCD_ERROR_OK);
    ASSERT_EQ(hd44780_lcd_get_state(), HD44780_LCD_STATE_NOT_INITIALISED);
}

TEST_F(LcdScreenTestFixtureOk, test_byte_handling)
{
    const uint8_t target_data_byte = 0x28;
    const uint8_t expected_sent_data[4U] =
    {
        (uint8_t) ((target_data_byte & 0xF0) | 0xc),
        (uint8_t) ((target_data_byte & 0xF0) | 0x8),
        (uint8_t) (((target_data_byte & 0x0F) << 4) | 0xc),
        (uint8_t) (((target_data_byte & 0x0F) << 4)| 0x8)
    };

    internal_configuration->display.backlight = true;
    command_sequencer->sequence.count = 0;
    command_sequencer->sequence.first_pass = true;
    command_sequencer->sequence.lower_bits = false;
    command_sequencer->sequence.pulse_sent = false;
    command_sequencer->sequence.waiting = false;

    stub_timings();
    set_data_byte(target_data_byte);
    sent_i2c_buffers.clear();
    bool byte_sent = false;
    prepare_i2c_buffer(TRANSMISSION_MODE_INSTRUCTION);

    while (!byte_sent)
    {
        byte_sent = handle_byte_sending();
        uint8_t value = 0;
        bool is_new = false;
        i2c_stub_get_buffer_content(0, &value, &is_new);
        if (is_new)
        {
            sent_i2c_buffers.push_back(value);
        }
    }

    ASSERT_EQ(sent_i2c_buffers.size(), 4U);

    // Sequence count incrementation shall be handled by the caller
    ASSERT_EQ(command_sequencer->sequence.count, 0U);
    for (uint8_t i = 0; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_init_rejects_invalid_config_enums)
{
    hd44780_lcd_driver_reset();
    const internal_configuration_t initial_configuration = *internal_configuration;
    hd44780_lcd_config_t configs[4U];
    for (uint8_t i = 0U ; i < 4U ; i++)
    {
        ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_get_default_config(&configs[i]));
    }

    configs[0].print_controls.entry_mode = static_cast<hd44780_lcd_entry_mode_t>(0xFFU);
    configs[1].print_controls.font = static_cast<hd44780_lcd_font_t>(0xFFU);
    configs[2].print_controls.lines_mode = static_cast<hd44780_lcd_lines_mode_t>(0xFFU);
    configs[3].print_controls.font = HD44780_LCD_FONT_5x10;
    configs[3].print_controls.lines_mode = HD44780_LCD_LINES_2_LINES;

    for (uint8_t i = 0U ; i < 4U ; i++)
    {
        const auto error = hd44780_lcd_init(&configs[i]);
        ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, error);
        ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, hd44780_lcd_get_last_error());
        ASSERT_EQ(HD44780_LCD_STATE_NOT_INITIALISED, hd44780_lcd_get_state());
        ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
        ASSERT_FALSE(command_sequencer->nested_sequence_mode);
        ASSERT_TRUE(command_sequencer_is_reset());
    }

    ASSERT_EQ(initial_configuration.i2c_address, internal_configuration->i2c_address);
    ASSERT_EQ(initial_configuration.indexes.i2c, internal_configuration->indexes.i2c);
    ASSERT_EQ(initial_configuration.indexes.timebase, internal_configuration->indexes.timebase);
    ASSERT_EQ(initial_configuration.display.entry_mode, internal_configuration->display.entry_mode);
    ASSERT_EQ(initial_configuration.display.small_font, internal_configuration->display.small_font);
    ASSERT_EQ(initial_configuration.display.two_lines_mode, internal_configuration->display.two_lines_mode);
}

TEST_F(LcdScreenTestFixtureOk, test_initialisation_command)
{
    stub_timings();
    auto error = hd44780_lcd_init(&config);
    const std::vector<uint8_t> expected_sent_i2c_buffers =
    {
        0x3C, 0x38, // Initialisation sequence, 4 bits sent only
        0x3C, 0x38, // Initialisation sequence, 4 bits sent only
        0x3C, 0x38, // Initialisation sequence, 4 bits sent only

        0x2C, 0x28, // Setting 4 bits mode, 4 bits sent only

        0x2C, 0x28, // Setting font and data length
        0x8C, 0x88, // 2 lines mode, small font

        0x0c, 0x08, // Handles display controls
        0xbc, 0xb8, // display off, cursor visible, cursor blinking

        0x0c, 0x08, // Handles display clear
        0x1c, 0x18,

        0x0c, 0x08, // Handles entry mode set
        0x6c, 0x68, // cursor move to right, no display shift

        0x0c, 0x08, // Restore the configured display controls
        0xfc, 0xf8  // display on, cursor visible, cursor blinking
    };

    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    process_command();

    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(sent_i2c_buffers.size(), expected_sent_i2c_buffers.size());
    for (uint8_t i = 0 ; i < sent_i2c_buffers.size() ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_i2c_buffers[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_initialisation_keeps_display_disabled_when_configured)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x0c,
        0x08,
        0xbc,
        0xb8
    };

    config.display_controls.display_enabled = false;
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    process_command();

    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_FALSE(internal_configuration->display.enabled);
    ASSERT_GE(sent_i2c_buffers.size(), 4U);
    const size_t last_command_offset = sent_i2c_buffers.size() - 4U;
    for (uint8_t i = 0U ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[last_command_offset + i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_deinit_command)
{
    const uint8_t expected_sent_data[5U] =
    {
        0x0c,
        0x08,
        0x8c,
        0x88,
        0x80
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    process_command();
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());

    error = hd44780_lcd_deinit();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_DEINITIALISING, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == internal_command_deinit);
    ASSERT_TRUE(command_sequencer->nested_sequence_mode);
    ASSERT_TRUE(command_sequencer_is_reset());

    sent_i2c_buffers.clear();
    (void) i2c_stub_data_was_sent();
    stub_timings();
    for (uint8_t i = 0U;
         (i < 64U) && (HD44780_LCD_STATE_NOT_INITIALISED != hd44780_lcd_get_state());
         i++)
    {
        ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_process());

        uint8_t current_buffer = 0U;
        bool is_new_buffer = false;
        if (i2c_stub_get_buffer_content(0U, &current_buffer, &is_new_buffer)
        && is_new_buffer)
        {
            sent_i2c_buffers.push_back(current_buffer);
        }
    }

    ASSERT_EQ(HD44780_LCD_STATE_NOT_INITIALISED, hd44780_lcd_get_state());
    ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_get_last_error());
    ASSERT_FALSE(internal_configuration->display.enabled);
    ASSERT_FALSE(internal_configuration->display.cursor_visible);
    ASSERT_FALSE(internal_configuration->display.cursor_blinking);
    ASSERT_FALSE(internal_configuration->display.backlight);
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    ASSERT_EQ(sent_i2c_buffers.size(), 5U);
    for (uint8_t i = 0U ; i < 5U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }

    error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_INITIALISING, hd44780_lcd_get_state());
}

TEST_F(LcdScreenTestFixtureOk, test_deinit_rejects_invalid_states)
{
    hd44780_lcd_driver_reset();

    auto error = hd44780_lcd_deinit();
    ASSERT_EQ(HD44780_LCD_ERROR_DEVICE_NOT_INITIALISED, error);
    ASSERT_EQ(HD44780_LCD_ERROR_DEVICE_NOT_INITIALISED, hd44780_lcd_get_last_error());

    error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    error = hd44780_lcd_deinit();
    ASSERT_EQ(HD44780_LCD_ERROR_DEVICE_WRONG_STATE, error);
    ASSERT_EQ(HD44780_LCD_ERROR_DEVICE_WRONG_STATE, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_STATE_INITIALISING, hd44780_lcd_get_state());
}

TEST_F(LcdScreenTestFixtureOk, test_deinit_rejects_busy_device)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    process_command();
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());

    error = hd44780_lcd_clear();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());

    error = hd44780_lcd_deinit();
    ASSERT_EQ(HD44780_LCD_ERROR_DEVICE_BUSY, error);
    ASSERT_EQ(HD44780_LCD_ERROR_DEVICE_BUSY, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());
}

TEST_F(LcdScreenTestFixtureOk, test_clear_command)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x0c,
        0x08,
        0x1c,
        0x18
    };
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    error = hd44780_lcd_clear();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_clear);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0 ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_home_command)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x0c,
        0x08,
        0x2c,
        0x28
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_home);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0 ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_display_on_off)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x0c,
        0x08,
        0xcc,
        0xc8
    };
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    internal_configuration->display.backlight = true;
    internal_configuration->display.cursor_blinking = false;
    internal_configuration->display.cursor_visible = false;
    internal_configuration->display.enabled = true;

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    const bool display_enabled = true;
    error = hd44780_lcd_set_display_on_off(display_enabled);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(internal_configuration->display.enabled, display_enabled);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_handle_display_controls);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0 ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_cursor_visible)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x0c,
        0x08,
        0xec,
        0xe8
    };
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    internal_configuration->display.backlight = true;
    internal_configuration->display.cursor_blinking = false;
    internal_configuration->display.cursor_visible = false;
    internal_configuration->display.enabled = true;

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    const bool cursor_visible = true;
    error = hd44780_lcd_set_cursor_visible(cursor_visible);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(internal_configuration->display.cursor_visible, cursor_visible);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_handle_display_controls);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0 ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_blinking_cursor)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x0c,
        0x08,
        0xdc,
        0xd8
    };
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    internal_configuration->display.backlight = true;
    internal_configuration->display.cursor_blinking = false;
    internal_configuration->display.cursor_visible = false;
    internal_configuration->display.enabled = true;

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    const bool blinking_cursor = true;
    error = hd44780_lcd_set_blinking_cursor(blinking_cursor);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(internal_configuration->display.cursor_blinking, blinking_cursor);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_handle_display_controls);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0 ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_backlight)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    const bool backlight_enabled = false;
    error = hd44780_lcd_set_backlight(backlight_enabled);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(internal_configuration->display.backlight, backlight_enabled);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_set_backlight);
    ASSERT_TRUE(command_sequencer_is_reset());

    // We initialise those variables here because the set_backlight function needs to preserve
    // the old (previous) state of I2C_buffer
    const uint8_t previous_buffer = get_i2c_buffer();
    const uint8_t expected_sent_data = (previous_buffer & 0xF7);

    process_command();
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(sent_i2c_buffers.size(), 1U);
    ASSERT_EQ(sent_i2c_buffers[0], expected_sent_data);
}

TEST_F(LcdScreenTestFixtureOk, test_backlight_waits_for_i2c_and_reports_busy)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    process_command();
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());

    const uint8_t previous_buffer = get_i2c_buffer();
    const uint8_t expected_sent_data = previous_buffer & 0xF3U;
    i2c_stub_force_state(I2C_STATE_MASTER_TRANSMITTING);
    (void) i2c_stub_data_was_sent();

    error = hd44780_lcd_set_backlight(false);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());

    for (uint8_t i = 0U ; i < 5U ; i++)
    {
        EXPECT_EQ(HD44780_LCD_ERROR_I2C_BUSY, hd44780_lcd_process());
        EXPECT_EQ(HD44780_LCD_ERROR_I2C_BUSY, hd44780_lcd_get_last_error());
        EXPECT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());
        EXPECT_FALSE(i2c_stub_data_was_sent());
    }

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_DEVICE_BUSY, error);

    i2c_stub_force_state(I2C_STATE_READY);
    error = hd44780_lcd_process();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer_is_reset());
    ASSERT_TRUE(i2c_stub_data_was_sent());

    uint8_t sent_data = 0U;
    bool is_new = false;
    ASSERT_TRUE(i2c_stub_get_buffer_content(0U, &sent_data, &is_new));
    EXPECT_EQ(expected_sent_data, sent_data);
}

TEST_F(LcdScreenTestFixtureOk, test_entry_mode)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x0c,
        0x08,
        0x4c,
        0x48
    };
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    const hd44780_lcd_entry_mode_t entry_mode = HD44780_LCD_ENTRY_MODE_CURSOR_MOVE_LEFT;
    error = hd44780_lcd_set_entry_mode(entry_mode);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(internal_configuration->display.entry_mode, entry_mode);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_set_entry_mode);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0 ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_configure_display)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x2c,
        0x28,
        0x0c,
        0x08
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();

    error = hd44780_lcd_confgure_display(HD44780_LCD_FONT_5x8, HD44780_LCD_LINES_1_LINE);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(internal_configuration->display.small_font);
    ASSERT_FALSE(internal_configuration->display.two_lines_mode);
    ASSERT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == internal_command_handle_function_set);

    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0U ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_configure_display_correctly_spelled_api)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x2c,
        0x28,
        0x4c,
        0x48
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();

    error = hd44780_lcd_configure_display(HD44780_LCD_FONT_5x10, HD44780_LCD_LINES_1_LINE);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_FALSE(internal_configuration->display.small_font);
    ASSERT_FALSE(internal_configuration->display.two_lines_mode);

    process_command();
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0U ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }

    error = hd44780_lcd_configure_display(HD44780_LCD_FONT_5x10, HD44780_LCD_LINES_2_LINES);
    ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, error);
    ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_FALSE(internal_configuration->display.small_font);
    ASSERT_FALSE(internal_configuration->display.two_lines_mode);
}

TEST_F(LcdScreenTestFixtureOk, test_entry_mode_rejects_invalid_value)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();

    error = hd44780_lcd_set_entry_mode(static_cast<hd44780_lcd_entry_mode_t>(0xFFU));
    ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, error);
    ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_ENTRY_MODE_CURSOR_MOVE_RIGHT, internal_configuration->display.entry_mode);
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());
}

TEST_F(LcdScreenTestFixtureOk, test_configure_display_rejects_invalid_values)
{
    const hd44780_lcd_font_t fonts[3U] =
    {
        HD44780_LCD_FONT_5x10,
        static_cast<hd44780_lcd_font_t>(0xFFU),
        HD44780_LCD_FONT_5x8
    };
    const hd44780_lcd_lines_mode_t line_modes[3U] =
    {
        HD44780_LCD_LINES_2_LINES,
        HD44780_LCD_LINES_1_LINE,
        static_cast<hd44780_lcd_lines_mode_t>(0xFFU)
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();

    for (uint8_t i = 0U ; i < 3U ; i++)
    {
        error = hd44780_lcd_confgure_display(fonts[i], line_modes[i]);
        ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, error);
        ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, hd44780_lcd_get_last_error());
        ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
        ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
        ASSERT_TRUE(command_sequencer_is_reset());
    }

    ASSERT_TRUE(internal_configuration->display.small_font);
    ASSERT_TRUE(internal_configuration->display.two_lines_mode);
}

TEST_F(LcdScreenTestFixtureOk, test_move_cursor_to_coord)
{
    const uint8_t expected_sent_data[4U] =
    {
        0xcc,
        0xc8,
        0xfc,
        0xf8
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    uint8_t line = 1;
    uint8_t column = 15;
    error = hd44780_lcd_move_cursor_to_coord(line, column);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_move_cursor_to_coord);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0 ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_move_cursor_relative)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    // Data set to be tested
    hd44780_lcd_cursor_move_action_t move_actions[4U] =
    {
        HD44780_LCD_CURSOR_MOVE_RIGHT,
        HD44780_LCD_CURSOR_MOVE_LEFT,
        HD44780_LCD_CURSOR_MOVE_UP,
        HD44780_LCD_CURSOR_MOVE_DOWN,
    };

    for (auto move_action : move_actions)
    {
        uint8_t expected_sent_data[4U] =
        {
            (uint8_t) (HD44780_LCD_CMD_CURSOR_SHIFT | 0x0c),   // 55(10) -> 0x37 (16) ; cmd code : 0x8 + 0x3 -> 0xb
            (uint8_t) (HD44780_LCD_CMD_CURSOR_SHIFT | 0x08),
            (uint8_t) (move_action |0x0c),
            (uint8_t) (move_action |0x08)
        };

        sent_i2c_buffers.clear();
        hd44780_lcd_state_t state = HD44780_LCD_STATE_READY;
        switch(move_action)
        {
            case HD44780_LCD_CURSOR_MOVE_RIGHT:
            case HD44780_LCD_CURSOR_MOVE_LEFT:
                if (move_action == HD44780_LCD_CURSOR_MOVE_RIGHT)
                {
                    expected_sent_data[2] = (HD44780_LCD_CURSOR_OR_SHIFT_RIGHT << 4U) | 0x0c;
                    expected_sent_data[3] = (HD44780_LCD_CURSOR_OR_SHIFT_RIGHT << 4U) | 0x08;
                }
                else
                {
                    expected_sent_data[2] = (HD44780_LCD_CURSOR_OR_SHIFT_LEFT << 4U) | 0x0c;
                    expected_sent_data[3] = (HD44780_LCD_CURSOR_OR_SHIFT_LEFT << 4U) | 0x08;
                }
                error = hd44780_lcd_move_relative(move_action);
                ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
                ASSERT_TRUE(command_sequencer->process_command == internal_command_move_relative);
                ASSERT_TRUE(command_sequencer_is_reset());

                state = hd44780_lcd_get_state();
                ASSERT_EQ(state, HD44780_LCD_STATE_PROCESSING);

                process_command();
                ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
                ASSERT_TRUE(command_sequencer_is_reset());

                // Counter check sent data matches the data we want to actually send
                ASSERT_EQ(sent_i2c_buffers.size(), 4U);
                for (uint8_t i = 0 ; i < 4U ; i++)
                {
                    EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
                }
                break;

            case HD44780_LCD_CURSOR_MOVE_UP:
            case HD44780_LCD_CURSOR_MOVE_DOWN:
            default:
                sent_i2c_buffers.clear();
                error = hd44780_lcd_move_relative(move_action);
                ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, error);
                ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, hd44780_lcd_get_last_error());
                ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
                ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
                ASSERT_TRUE(command_sequencer_is_reset());
                ASSERT_EQ(sent_i2c_buffers.size(), 0U);
                break;
        }

    }
}

TEST_F(LcdScreenTestFixtureOk, test_move_relative_rejects_invalid_value)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    process_command();

    error = hd44780_lcd_move_relative(static_cast<hd44780_lcd_cursor_move_action_t>(0xFFU));
    ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, error);
    ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());
}

TEST_F(LcdScreenTestFixtureOk, test_shift_display_preserves_left_parameter)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    error = hd44780_lcd_shift_display(HD44780_LCD_DISPLAY_SHIFT_LEFT);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == internal_command_shift_display);
    ASSERT_EQ(HD44780_LCD_DISPLAY_SHIFT_LEFT, command_sequencer->parameters.shift);
}

TEST_F(LcdScreenTestFixtureOk, test_shift_display_left_command)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x1c,
        0x18,
        0x8c,
        0x88
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    process_command();

    error = hd44780_lcd_shift_display(HD44780_LCD_DISPLAY_SHIFT_LEFT);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    process_command();

    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0U ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_shift_display_right_command)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x1c,
        0x18,
        0xcc,
        0xc8
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    process_command();

    error = hd44780_lcd_shift_display(HD44780_LCD_DISPLAY_SHIFT_RIGHT);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    process_command();

    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0U ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_shift_display_rejects_invalid_direction)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    error = hd44780_lcd_shift_display(static_cast<hd44780_lcd_display_shift_t>(0xFFU));
    ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, error);
    ASSERT_EQ(HD44780_LCD_ERROR_UNSUPPORTED_VALUE, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());
}

TEST_F(LcdScreenTestFixtureOk, test_print_text)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());


    // Note : be careful to onlu use words without double letters such as "screen" because the
    // Fixture's remove_adjacent_values from vector will transform "screen" into "scren",
    // then we cannot test against payload size anymore !
    const char * text = "This is the test payload to be printed on LCD device";
    uint8_t text_length = strlen(text);
    error = hd44780_lcd_print(text_length , text);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_print);
    ASSERT_TRUE(command_sequencer_is_reset());

    ASSERT_EQ(command_sequencer->parameters.message.buffer, text);
    ASSERT_EQ(command_sequencer->parameters.message.length, text_length);
    ASSERT_EQ(command_sequencer->parameters.message.index, 0U);

    process_command();
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    // Counter check sent data matches the data we want to actually send
    ASSERT_EQ(filtered_data_bytes_vect.size(),  text_length);
    for (uint8_t i = 0 ; i < text_length ; i++)
    {
        EXPECT_EQ(filtered_data_bytes_vect[i], (uint8_t) text[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_print_null_buffer)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    error = hd44780_lcd_print(5U, nullptr);
    ASSERT_EQ(HD44780_LCD_ERROR_NULL_POINTER, error);
    ASSERT_EQ(HD44780_LCD_ERROR_NULL_POINTER, hd44780_lcd_get_last_error());

    // Rejected message shall neither be stored nor armed in the sequencer
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());
    ASSERT_EQ(nullptr, command_sequencer->parameters.message.buffer);

    // No output shall be generated by following process() calls
    (void) i2c_stub_data_was_sent();
    stub_timings();
    for (uint8_t i = 0U ; i < 5U ; i++)
    {
        EXPECT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_process());
    }
    EXPECT_FALSE(i2c_stub_data_was_sent());
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
}

TEST_F(LcdScreenTestFixtureOk, test_print_zero_length)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    const char * text = "Payload";
    error = hd44780_lcd_print(0U, text);
    ASSERT_EQ(HD44780_LCD_ERROR_SIZE_ERROR, error);
    ASSERT_EQ(HD44780_LCD_ERROR_SIZE_ERROR, hd44780_lcd_get_last_error());

    // Rejected message shall neither be stored nor armed in the sequencer
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());
    ASSERT_EQ(nullptr, command_sequencer->parameters.message.buffer);

    // No output shall be generated by following process() calls
    (void) i2c_stub_data_was_sent();
    stub_timings();
    for (uint8_t i = 0U ; i < 5U ; i++)
    {
        EXPECT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_process());
    }
    EXPECT_FALSE(i2c_stub_data_was_sent());
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
}

TEST_F(LcdScreenTestFixtureOk, test_print_over_max_capacity)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    char text[HD44780_LCD_MAX_CHARACTERS + 1U] = "Payload";
    error = hd44780_lcd_print(HD44780_LCD_MAX_CHARACTERS + 1U, text);
    ASSERT_EQ(HD44780_LCD_ERROR_SIZE_ERROR, error);
    ASSERT_EQ(HD44780_LCD_ERROR_SIZE_ERROR, hd44780_lcd_get_last_error());

    // Rejected message shall neither be stored nor armed in the sequencer
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());
    ASSERT_EQ(nullptr, command_sequencer->parameters.message.buffer);

    // No output shall be generated by following process() calls
    (void) i2c_stub_data_was_sent();
    stub_timings();
    for (uint8_t i = 0U ; i < 5U ; i++)
    {
        EXPECT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_process());
    }
    EXPECT_FALSE(i2c_stub_data_was_sent());
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
}

TEST_F(LcdScreenTestFixtureOk, test_print_boundary_lengths)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    // Note : payload uses no adjacent identical characters because the
    // fixture's remove_adjacent_duplicates would collapse them (see test_print_text)
    char text[HD44780_LCD_MAX_CHARACTERS + 1U];
    for (uint8_t i = 0U ; i < HD44780_LCD_MAX_CHARACTERS ; i++)
    {
        text[i] = (char) ('a' + (i % 26U));
    }
    text[HD44780_LCD_MAX_CHARACTERS] = '\0';

    // Shortest valid message : a single character
    error = hd44780_lcd_print(1U, text);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_print);

    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());
    ASSERT_EQ(filtered_data_bytes_vect.size(), 1U);
    EXPECT_EQ(filtered_data_bytes_vect[0], (uint8_t) text[0]);

    // Longest valid message : exactly the controller's capacity
    error = hd44780_lcd_print(HD44780_LCD_MAX_CHARACTERS, text);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_print);

    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());
    ASSERT_EQ(filtered_data_bytes_vect.size(), HD44780_LCD_MAX_CHARACTERS);
    for (uint8_t i = 0U ; i < HD44780_LCD_MAX_CHARACTERS ; i++)
    {
        EXPECT_EQ(filtered_data_bytes_vect[i], (uint8_t) text[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_print_argument_errors_do_not_latch_max_error)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    const char * text = "Payload";
    const uint8_t text_length = strlen(text);

    // Repeating caller-argument rejections beyond MAX_ERROR_COUNT (10) shall never
    // latch the error count nor abort commands on a healthy device
    for (uint8_t i = 0U ; i < 15U ; i++)
    {
        error = hd44780_lcd_print(5U, nullptr);
        ASSERT_EQ(HD44780_LCD_ERROR_NULL_POINTER, error);
        ASSERT_EQ(HD44780_LCD_ERROR_NULL_POINTER, hd44780_lcd_get_last_error());
        EXPECT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_process());

        error = hd44780_lcd_print(0U, text);
        ASSERT_EQ(HD44780_LCD_ERROR_SIZE_ERROR, error);
        ASSERT_EQ(HD44780_LCD_ERROR_SIZE_ERROR, hd44780_lcd_get_last_error());
        EXPECT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_process());

        ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    }

    // A subsequent valid print shall still be accepted and complete normally
    error = hd44780_lcd_print(text_length, text);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_print);

    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());
    ASSERT_EQ(filtered_data_bytes_vect.size(), text_length);
    for (uint8_t i = 0U ; i < text_length ; i++)
    {
        EXPECT_EQ(filtered_data_bytes_vect[i], (uint8_t) text[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_home_reports_busy_while_i2c_is_unavailable)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x0c,
        0x08,
        0x2c,
        0x28
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();

    i2c_stub_force_state(I2C_STATE_MASTER_TRANSMITTING);
    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    (void) i2c_stub_data_was_sent();

    for (uint8_t i = 0U ; i < 5U ; i++)
    {
        EXPECT_EQ(HD44780_LCD_ERROR_I2C_BUSY, hd44780_lcd_process());
        EXPECT_EQ(HD44780_LCD_ERROR_I2C_BUSY, hd44780_lcd_get_last_error());
        EXPECT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());
        EXPECT_EQ(0U, get_error_count());
        EXPECT_FALSE(i2c_stub_data_was_sent());
    }

    i2c_stub_force_state(I2C_STATE_READY);
    process_command();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_get_last_error());
    ASSERT_EQ(0U, get_error_count());
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0U ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_bootup_reports_busy_while_i2c_is_unavailable)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    i2c_stub_force_state(I2C_STATE_MASTER_TRANSMITTING);
    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
    stub_timings();
    for (uint8_t i = 0U ; i < 5U ; i++)
    {
        EXPECT_EQ(HD44780_LCD_ERROR_I2C_BUSY, hd44780_lcd_process());
        EXPECT_EQ(HD44780_LCD_ERROR_I2C_BUSY, hd44780_lcd_get_last_error());
        EXPECT_EQ(HD44780_LCD_STATE_INITIALISING, hd44780_lcd_get_state());
        EXPECT_EQ(0U, command_sequencer->sequence.count);
        EXPECT_EQ(0U, get_error_count());
        EXPECT_FALSE(i2c_stub_data_was_sent());
    }

    i2c_stub_force_state(I2C_STATE_READY);
    process_command();
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_get_last_error());
    ASSERT_EQ(0U, get_error_count());
    ASSERT_TRUE(internal_configuration->display.enabled);
}

TEST_F(LcdScreenTestFixtureOk, test_bootup_e_high_failure_restarts_step)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_INITIALISING, hd44780_lcd_get_state());

    stub_timings();
    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    error = hd44780_lcd_process();

    ASSERT_EQ(HD44780_LCD_ERROR_I2C_PERIPHERAL_ISSUE, error);
    ASSERT_EQ(1U, get_error_count());
    ASSERT_EQ(HD44780_LCD_STATE_INITIALISING, hd44780_lcd_get_state());
    ASSERT_EQ(0U, command_sequencer->sequence.count);
    ASSERT_TRUE(command_sequencer->sequence.first_pass);
    ASSERT_TRUE(command_sequencer->sequence.waiting);
    ASSERT_FALSE(command_sequencer->sequence.pulse_sent);

    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
    stub_timings();
    for (uint8_t i = 0U;
         (i < 128U) && (HD44780_LCD_STATE_READY != hd44780_lcd_get_state());
         i++)
    {
        error = hd44780_lcd_process();
    }

    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(0U, get_error_count());
    ASSERT_TRUE(command_sequencer_is_reset());
}

TEST_F(LcdScreenTestFixtureOk, test_bootup_e_low_failure_restarts_step)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);

    error = hd44780_lcd_process();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_FALSE(command_sequencer->sequence.waiting);
    ASSERT_TRUE(command_sequencer->sequence.pulse_sent);

    error = hd44780_lcd_process();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->sequence.waiting);

    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    stub_timings();
    error = hd44780_lcd_process();
    ASSERT_EQ(HD44780_LCD_ERROR_I2C_PERIPHERAL_ISSUE, error);
    ASSERT_EQ(1U, get_error_count());
    ASSERT_EQ(HD44780_LCD_STATE_INITIALISING, hd44780_lcd_get_state());
    ASSERT_EQ(0U, command_sequencer->sequence.count);
    ASSERT_TRUE(command_sequencer->sequence.first_pass);
    ASSERT_TRUE(command_sequencer->sequence.waiting);
    ASSERT_FALSE(command_sequencer->sequence.pulse_sent);

    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
    stub_timings();
    for (uint8_t i = 0U;
         (i < 128U) && (HD44780_LCD_STATE_READY != hd44780_lcd_get_state());
         i++)
    {
        error = hd44780_lcd_process();
    }

    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(0U, get_error_count());
    ASSERT_TRUE(command_sequencer_is_reset());
}

TEST_F(LcdScreenTestFixtureOk, test_e_high_write_failure_is_retried)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    error = hd44780_lcd_process();

    ASSERT_EQ(HD44780_LCD_ERROR_I2C_PERIPHERAL_ISSUE, error);
    ASSERT_EQ(1U, get_error_count());
    ASSERT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());
    ASSERT_FALSE(command_sequencer->sequence.pulse_sent);
    ASSERT_FALSE(command_sequencer->sequence.waiting);
    ASSERT_FALSE(command_sequencer->sequence.lower_bits);

    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
    stub_timings();
    for (uint8_t i = 0U;
         (i < 32U) && (HD44780_LCD_STATE_READY != hd44780_lcd_get_state());
         i++)
    {
        error = hd44780_lcd_process();
    }

    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(0U, get_error_count());
    ASSERT_TRUE(command_sequencer_is_reset());
}

TEST_F(LcdScreenTestFixtureOk, test_e_low_write_failure_is_retried)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);

    error = hd44780_lcd_process();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->sequence.pulse_sent);
    ASSERT_FALSE(command_sequencer->sequence.waiting);

    error = hd44780_lcd_process();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->sequence.waiting);

    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    stub_timings();
    error = hd44780_lcd_process();
    ASSERT_EQ(HD44780_LCD_ERROR_I2C_PERIPHERAL_ISSUE, error);
    ASSERT_EQ(1U, get_error_count());
    ASSERT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->sequence.pulse_sent);
    ASSERT_TRUE(command_sequencer->sequence.waiting);
    ASSERT_FALSE(command_sequencer->sequence.lower_bits);

    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
    stub_timings();
    for (uint8_t i = 0U;
         (i < 32U) && (HD44780_LCD_STATE_READY != hd44780_lcd_get_state());
         i++)
    {
        error = hd44780_lcd_process();
    }

    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(0U, get_error_count());
    ASSERT_TRUE(command_sequencer_is_reset());
}

TEST_F(LcdScreenTestFixtureOk, test_driver_reset_clears_nested_sequencer)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->nested_sequence_mode);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_init);

    error = hd44780_lcd_driver_reset();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_NOT_INITIALISED, hd44780_lcd_get_state());
    ASSERT_FALSE(command_sequencer->nested_sequence_mode);
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());
}

TEST_F(LcdScreenTestFixtureOk, test_process_not_initialised_latches_error_without_abort)
{
    hd44780_lcd_driver_reset();

    for (uint8_t i = 0U ; i < 15U ; i++)
    {
        EXPECT_EQ(HD44780_LCD_ERROR_DEVICE_WRONG_STATE, hd44780_lcd_process());
        EXPECT_EQ(HD44780_LCD_ERROR_DEVICE_WRONG_STATE, hd44780_lcd_get_last_error());
        EXPECT_EQ(HD44780_LCD_STATE_NOT_INITIALISED, hd44780_lcd_get_state());
        EXPECT_EQ(0U, get_error_count());
    }
}

TEST_F(LcdScreenTestFixtureWithI2cErrors, test_driver_reset_clears_error_accounting)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    process_command();
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    for (uint8_t i = 0U;
         (i < 64U) && (get_error_count() < 9U);
         i++)
    {
        (void) hd44780_lcd_process();
    }
    ASSERT_EQ(9U, get_error_count());

    error = hd44780_lcd_driver_reset();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(0U, get_error_count());
    ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_STATE_NOT_INITIALISED, hd44780_lcd_get_state());
}

TEST_F(LcdScreenTestFixtureOk, test_error_abort_is_not_sticky_and_command_can_retry)
{
    const uint8_t expected_sent_data[4U] =
    {
        0x0c,
        0x08,
        0x2c,
        0x28
    };

    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    for (uint8_t i = 0U;
         (i < 64U) && (HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT != error);
         i++)
    {
        error = hd44780_lcd_process();
    }

    ASSERT_EQ(HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT, error);
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_EQ(0U, get_error_count());
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
    for (uint8_t i = 0U ; i < 15U ; i++)
    {
        EXPECT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_process());
        EXPECT_EQ(0U, get_error_count());
    }

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    process_command();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_get_last_error());
    ASSERT_EQ(0U, get_error_count());
    ASSERT_EQ(sent_i2c_buffers.size(), 4U);
    for (uint8_t i = 0U ; i < 4U ; i++)
    {
        EXPECT_EQ(sent_i2c_buffers[i], expected_sent_data[i]);
    }
}

TEST_F(LcdScreenTestFixtureOk, test_bus_waits_do_not_count_as_transaction_failures)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    error = hd44780_lcd_process();
    ASSERT_EQ(HD44780_LCD_ERROR_I2C_PERIPHERAL_ISSUE, error);
    ASSERT_EQ(1U, get_error_count());

    i2c_stub_force_state(I2C_STATE_MASTER_TRANSMITTING);
    i2c_stub_force_error_on_next_calls(I2C_ERROR_OK);
    for (uint8_t i = 0U ; i < 15U ; i++)
    {
        (void) hd44780_lcd_process();
        ASSERT_EQ(1U, get_error_count());
        ASSERT_EQ(HD44780_LCD_STATE_PROCESSING, hd44780_lcd_get_state());
    }

    i2c_stub_force_state(I2C_STATE_READY);
    stub_timings();
    for (uint8_t i = 0U;
         (i < 64U) && (HD44780_LCD_STATE_READY != hd44780_lcd_get_state());
         i++)
    {
        error = hd44780_lcd_process();
    }

    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, hd44780_lcd_get_last_error());
    ASSERT_EQ(0U, get_error_count());
}

TEST_F(LcdScreenTestFixtureOk, test_deinitialisation_max_error_returns_not_initialised)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    stub_timings();
    process_command();
    ASSERT_EQ(HD44780_LCD_STATE_READY, hd44780_lcd_get_state());

    error = hd44780_lcd_deinit();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_DEINITIALISING, hd44780_lcd_get_state());

    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    for (uint8_t i = 0U;
         (i < 64U) && (HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT != error);
         i++)
    {
        stub_timings();
        error = hd44780_lcd_process();
    }

    ASSERT_EQ(HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT, error);
    ASSERT_EQ(HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_STATE_NOT_INITIALISED, hd44780_lcd_get_state());
    ASSERT_EQ(0U, get_error_count());
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    error = hd44780_lcd_clear();
    ASSERT_EQ(HD44780_LCD_ERROR_DEVICE_NOT_INITIALISED, error);

    error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_INITIALISING, hd44780_lcd_get_state());
}

TEST_F(LcdScreenTestFixtureWithI2cErrors, test_initialisation_max_error_returns_not_initialised)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_INITIALISING, hd44780_lcd_get_state());

    i2c_stub_force_error_on_next_calls(I2C_ERROR_DEVICE_NOT_FOUND);
    for (uint8_t i = 0U;
         (i < 32U) && (HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT != error);
         i++)
    {
        // Simulate the boot delay elapsing between two rejected retry attempts
        stub_timings();
        error = hd44780_lcd_process();
    }

    ASSERT_EQ(HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT, error);
    ASSERT_EQ(HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT, hd44780_lcd_get_last_error());
    ASSERT_EQ(HD44780_LCD_STATE_NOT_INITIALISED, hd44780_lcd_get_state());
    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

    error = hd44780_lcd_clear();
    ASSERT_EQ(HD44780_LCD_ERROR_DEVICE_NOT_INITIALISED, error);

    error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(HD44780_LCD_STATE_INITIALISING, hd44780_lcd_get_state());
}

TEST_F(LcdScreenTestFixtureWithI2cErrors, test_command_home_max_error_hit)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    i2c_error_collection = {
        I2C_ERROR_INVALID_ADDRESS,
        I2C_ERROR_INVALID_ADDRESS,
        I2C_ERROR_INVALID_ADDRESS,
    };

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_home);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    error = hd44780_lcd_get_last_error();
    ASSERT_EQ(error, HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT);

    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());

}

TEST_F(LcdScreenTestFixtureWithI2cErrors, test_command_home_ok)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    i2c_error_collection = {
        I2C_ERROR_OK,
        I2C_ERROR_ALREADY_PROCESSING,
    };

    error = hd44780_lcd_home();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_TRUE(command_sequencer->process_command == internal_command_home);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    error = hd44780_lcd_get_last_error();
    ASSERT_EQ(error, HD44780_LCD_ERROR_OK);

    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());
}


TEST_F(LcdScreenTestFixtureWithI2cErrors, test_command_clear_max_errors_hit)
{
    auto error = hd44780_lcd_init(&config);
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);

    stub_timings();
    // Initialise driver and screen
    process_command();
    ASSERT_TRUE(command_sequencer_is_reset());

    i2c_error_collection = {
        I2C_ERROR_DEVICE_NOT_FOUND,
        I2C_ERROR_DEVICE_NOT_FOUND,
    };

    error = hd44780_lcd_clear();
    ASSERT_EQ(HD44780_LCD_ERROR_OK, error);
    ASSERT_EQ(command_sequencer->process_command, &internal_command_clear);
    ASSERT_TRUE(command_sequencer_is_reset());

    process_command();
    error = hd44780_lcd_get_last_error();
    ASSERT_EQ(error, HD44780_LCD_ERROR_MAX_ERROR_COUNT_HIT);

    ASSERT_TRUE(command_sequencer->process_command == process_command_idling);
    ASSERT_TRUE(command_sequencer_is_reset());
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}