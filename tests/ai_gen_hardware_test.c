/*
 * Pedalboard hardware test
 *
 * - At boot, LEDs A..F light one at a time, so you can check the LED wiring.
 * - Holding footswitch A..F lights its LED at full brightness.
 * - Turning the encoder dims or brightens all LEDs (0..100 %).
 * - Encoder button: switches all LEDs between off and full brightness.
 * - The LCD (and the console) show every event:
 *     row 0: title
 *     row 1: raw press/release       e.g. "Switch A down"
 *     row 2: short or long press     e.g. "Switch A long"
 *     row 3: LED brightness          e.g. "Brightness 40%"
 */
#include <stdarg.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/auxdisplay.h>
#include <zephyr/drivers/led.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

/*
 * Nodes from the overlay. longpress and pwmLEDs have no label, so they are
 * found by path. DT_PATH() wants the node name lowercased: pwmLEDs -> pwmleds.
 */
#define BUTTONS_NODE    DT_NODELABEL(buttons)
#define ENC_KEYS_NODE   DT_NODELABEL(encoder_keys)
#define ENCODER_NODE    DT_NODELABEL(encoder)
#define LONGPRESS_NODE  DT_PATH(longpress)
#define PWM_LEDS_NODE   DT_PATH(pwmleds)
#define LCD_NODE        DT_NODELABEL(lcd)

#define NUM_LEDS        DT_CHILD_NUM(PWM_LEDS_NODE)
#define LCD_COLS        DT_PROP(LCD_NODE, columns)
#define ENC_BTN_CODE    DT_PROP(DT_NODELABEL(encoder_btn), zephyr_code)
#define MAX_LEVEL       ((int)LED_BRIGHTNESS_MAX)
#define BRIGHTNESS_STEP 10

/* Key codes from the overlay, in node order: index 0..5 = footswitch A..F */
#define KEY_CODE(node) DT_PROP(node, zephyr_code)
static const uint16_t raw_codes[]   = {DT_FOREACH_CHILD_SEP(BUTTONS_NODE, KEY_CODE, (, ))};
static const uint16_t short_codes[] = DT_PROP(LONGPRESS_NODE, short_codes);
static const uint16_t long_codes[]  = DT_PROP(LONGPRESS_NODE, long_codes);
static const char names[]           = "ABCDEF";

BUILD_ASSERT(ARRAY_SIZE(raw_codes) == NUM_LEDS, "one LED per footswitch");

static const struct device *const leds = DEVICE_DT_GET(PWM_LEDS_NODE);
static const struct device *const lcd  = DEVICE_DT_GET(LCD_NODE);

/* Only touched from the input callbacks, which all run in the input thread */
static int brightness;      /* encoder level, 0..100 */
static bool held[NUM_LEDS]; /* footswitch currently pressed */

/*
 * The LCD sits behind an I2C expander, so every character costs several I2C
 * transfers. The input callbacks only queue the text, and main() writes it.
 */
struct lcd_line
{
    uint8_t row;
    char text[LCD_COLS + 1];
};
K_MSGQ_DEFINE(lcd_queue, sizeof(struct lcd_line), 16, 1);

static void show(uint8_t row, const char *fmt, ...)
{
    struct lcd_line line = {.row = row};
    va_list ap;

    va_start(ap, fmt);
    vsnprintk(line.text, sizeof(line.text), fmt, ap);
    va_end(ap);

    printk("%s\n", line.text);
    k_msgq_put(&lcd_queue, &line, K_NO_WAIT);
}

/* Position of code in list, or -1 if it isn't there */
static int find_code(const uint16_t *list, size_t len, uint16_t code)
{
    for (size_t i = 0; i < len; i++)
    {
        if (list[i] == code)
        {
            return i;
        }
    }
    return -1;
}

/* Held footswitches show full brightness, the others show the encoder level */
static void update_leds(void)
{
    for (int i = 0; i < NUM_LEDS; i++)
    {
        led_set_brightness(leds, i, held[i] ? MAX_LEVEL : brightness);
    }
}

static void set_brightness(int level)
{
    brightness = CLAMP(level, 0, MAX_LEVEL);
    show(3, "Brightness %d%%", brightness);
    update_leds();
}

/* Raw events from the footswitches: value 1 on press, 0 on release */
static void on_button(struct input_event *evt, void *user_data)
{
    ARG_UNUSED(user_data);

    int i = find_code(raw_codes, ARRAY_SIZE(raw_codes), evt->code);

    if (evt->type != INPUT_EV_KEY || i < 0)
    {
        return;
    }

    show(1, "Switch %c %s", names[i], evt->value ? "down" : "up");
    held[i] = evt->value;
    update_leds();
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(BUTTONS_NODE), on_button, NULL);

/* Events from the longpress node: a short OR a long code for each press */
static void on_longpress(struct input_event *evt, void *user_data)
{
    ARG_UNUSED(user_data);

    if (evt->type != INPUT_EV_KEY || evt->value == 0)
    {
        return; /* each code comes as 1 then 0, act on the 1 only */
    }

    int i = find_code(short_codes, ARRAY_SIZE(short_codes), evt->code);

    if (i >= 0)
    {
        show(2, "Switch %c short", names[i]);
        return;
    }

    i = find_code(long_codes, ARRAY_SIZE(long_codes), evt->code);
    if (i >= 0)
    {
        show(2, "Switch %c long", names[i]);
    }
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(LONGPRESS_NODE), on_longpress, NULL);

/* The encoder button has its own gpio-keys node */
static void on_encoder_button(struct input_event *evt, void *user_data)
{
    ARG_UNUSED(user_data);

    if (evt->type != INPUT_EV_KEY || evt->code != ENC_BTN_CODE)
    {
        return;
    }

    show(1, "Encoder btn %s", evt->value ? "down" : "up");
    if (evt->value)
    {
        set_brightness(brightness > 0 ? 0 : MAX_LEVEL);
    }
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(ENC_KEYS_NODE), on_encoder_button, NULL);

/* gpio-qdec reports relative steps: positive one way, negative the other */
static void on_encoder(struct input_event *evt, void *user_data)
{
    ARG_UNUSED(user_data);

    if (evt->type != INPUT_EV_REL || evt->code != INPUT_REL_WHEEL)
    {
        return;
    }

    printk("Encoder step %d\n", evt->value);
    set_brightness(brightness + evt->value * BRIGHTNESS_STEP);
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(ENCODER_NODE), on_encoder, NULL);

int main(void)
{
    if (!device_is_ready(leds))
    {
        printk("PWM LEDs not ready\n");
        return 0;
    }

    if (!device_is_ready(lcd))
    {
        /* Usually the I2C expander didn't answer: check wiring and address */
        printk("LCD not ready\n");
        return 0;
    }

    auxdisplay_backlight_set(lcd, 1); /* the driver starts with it off */
    auxdisplay_clear(lcd);
    show(0, "Pedalboard test");

    for (int i = 0; i < NUM_LEDS; i++)
    {
        show(3, "LED %c", names[i]);
        led_on(leds, i);
        k_msleep(300);
        led_off(leds, i);
    }
    show(3, "Ready");

    /* Write queued text to the LCD, padding each row with spaces */
    while (1)
    {
        struct lcd_line line;
        size_t len;

        k_msgq_get(&lcd_queue, &line, K_FOREVER);

        len = strlen(line.text);
        memset(&line.text[len], ' ', LCD_COLS - len);

        auxdisplay_cursor_position_set(lcd, AUXDISPLAY_POSITION_ABSOLUTE, 0, line.row);
        auxdisplay_write(lcd, (const uint8_t *)line.text, LCD_COLS);
    }

    return 0;
}
