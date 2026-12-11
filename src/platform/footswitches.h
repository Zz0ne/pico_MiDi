#include <zephyr/zbus/zbus.h>

#define FOOTSWITCH_NUM 6

typedef enum
{
    FOOTSWITCH_EVENT_INVALID,
    FOOTSWITCH_EVENT_PRESS,
    FOOTSWITCH_EVENT_RELEASE,
    FOOTSWITCH_EVENT_SHORT,
    FOOTSWITCH_EVENT_LONGPRESS,
} FootswitchEvent;

typedef enum
{
    FOOTSWITCH_STATE_INVALID,
    FOOTSWITCH_STATE_ON,
    FOOTSWITCH_STATE_OFF,
} FootswitchState;

typedef enum
{
    FOOTSWITCH_MODE_MOMENTARY,
    FOOTSWITCH_MODE_LATCHING,
} FootswitchMode;

struct footswitch_state_msg
{
    char id;
    FootswitchEvent last_event;
    FootswitchState curr_state;
};

ZBUS_CHAN_DECLARE(footswitch_chan);
