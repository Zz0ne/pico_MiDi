#include "footswitches.h"

#include <zephyr/devicetree.h>
#include <zephyr/input/input.h>

ZBUS_CHAN_DEFINE(footswitch_chan,
                 struct footswitch_state_msg,
                 NULL,
                 NULL,
                 ZBUS_OBSERVERS_EMPTY,
                 ZBUS_MSG_INIT(
                         .id = 0,
                         .last_event = FOOTSWITCH_EVENT_INVALID,
                         .curr_state = FOOTSWITCH_STATE_INVALID));

static const uint16_t input_codes[FOOTSWITCH_NUM] = {INPUT_KEY_0, INPUT_KEY_1, INPUT_KEY_2,
                                                     INPUT_KEY_3, INPUT_KEY_4, INPUT_KEY_5};
static const uint16_t short_codes[FOOTSWITCH_NUM] = {INPUT_KEY_A, INPUT_KEY_B, INPUT_KEY_C,
                                                     INPUT_KEY_D, INPUT_KEY_E, INPUT_KEY_F};
static const uint16_t long_codes[FOOTSWITCH_NUM] = {INPUT_KEY_H, INPUT_KEY_I, INPUT_KEY_J,
                                                    INPUT_KEY_K, INPUT_KEY_L, INPUT_KEY_M};

struct footswitch
{
    const char id;
    FootswitchMode mode;
    FootswitchState state;
};

static struct footswitch footswitches[FOOTSWITCH_NUM] = {
    {.id = 'A', .mode = FOOTSWITCH_MODE_LATCHING, .state = FOOTSWITCH_STATE_OFF},
    {.id = 'B', .mode = FOOTSWITCH_MODE_LATCHING, .state = FOOTSWITCH_STATE_OFF},
    {.id = 'C', .mode = FOOTSWITCH_MODE_LATCHING, .state = FOOTSWITCH_STATE_OFF},
    {.id = 'D', .mode = FOOTSWITCH_MODE_LATCHING, .state = FOOTSWITCH_STATE_OFF},
    {.id = 'E', .mode = FOOTSWITCH_MODE_LATCHING, .state = FOOTSWITCH_STATE_OFF},
    {.id = 'F', .mode = FOOTSWITCH_MODE_LATCHING, .state = FOOTSWITCH_STATE_OFF},
};

/*
 * Input callback for footswitch events (press/release, short and long press).
 * Updates the switch's engaged state according to its mode and publishes
 * the result on footswitch_chan.
 */
static void footswitch_event_callback(struct input_event *evt, void *user_data)
{
    (void)user_data;

    char id = 0;
    FootswitchEvent event = FOOTSWITCH_EVENT_INVALID;
    FootswitchState state = FOOTSWITCH_STATE_INVALID;

    int i = 0;
    for (i = 0; i < FOOTSWITCH_NUM; i++)
    {
        if (evt->code == input_codes[i] || evt->code == short_codes[i] || evt->code == long_codes[i])
            break;
    }

    if (i == FOOTSWITCH_NUM)
        return;

    // only input codes care about both event value
    if (evt->code == input_codes[i])
    {
        id = 'A' + i;
        event = evt->value ? FOOTSWITCH_EVENT_PRESS : FOOTSWITCH_EVENT_RELEASE;

        if (evt->value && footswitches[i].mode == FOOTSWITCH_MODE_MOMENTARY)
            state = FOOTSWITCH_STATE_ON;
        else if (!evt->value && footswitches[i].mode == FOOTSWITCH_MODE_MOMENTARY)
            state = FOOTSWITCH_STATE_OFF;
        else
            state = footswitches[i].state;
    }
    else if (evt->value && evt->code == short_codes[i])
    {
        event = FOOTSWITCH_EVENT_SHORT;

        if (footswitches[i].mode == FOOTSWITCH_MODE_LATCHING)
            state = footswitches[i].state == FOOTSWITCH_STATE_OFF ? FOOTSWITCH_STATE_ON
                                                                  : FOOTSWITCH_STATE_OFF;
        else
            state = footswitches[i].state;
    }
    else if (evt->value && evt->code == long_codes[i])
    {
        event = FOOTSWITCH_EVENT_LONGPRESS;
        state = footswitches[i].state;
    }

    if (state == FOOTSWITCH_STATE_INVALID)
        return;
    footswitches[i].state = state;

    struct footswitch_state_msg fs_msg = {
        .id = i + 'A',
        .last_event = event,
        .curr_state = state,
    };

    zbus_chan_pub(&footswitch_chan, &fs_msg, K_MSEC(100));
    printk("Footswitch id: %c, event: %u, state: %u\n",
           fs_msg.id, fs_msg.last_event, fs_msg.curr_state);
}

INPUT_CALLBACK_DEFINE_NAMED(
    DEVICE_DT_GET(DT_NODELABEL(footswitch_longpress)),
    footswitch_event_callback,
    NULL,
    fs_longpress_cb);

INPUT_CALLBACK_DEFINE_NAMED(
    DEVICE_DT_GET(DT_NODELABEL(footswitches)),
    footswitch_event_callback,
    NULL,
    fs_cb);
