#include "status_led.h"
#include "sdkconfig.h"

#if CONFIG_WELLD_STATUS_LED_ENABLED
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* At least ms milliseconds, whatever the tick rate (CONFIG_FREERTOS_HZ is
 * 100, so pdMS_TO_TICKS() alone can round a short wait down to nothing). */
static void delay_at_least_ms(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms) + 1);
}

static void blink(int count, uint32_t on_ms, uint32_t off_ms)
{
    static bool configured = false;
    if (!configured) {
        gpio_config_t cfg = {
            .pin_bit_mask = 1ULL << CONFIG_WELLD_STATUS_LED_GPIO,
            .mode         = GPIO_MODE_OUTPUT,
            .pull_up_en   = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type    = GPIO_INTR_DISABLE,
        };
        gpio_config(&cfg);
        configured = true;
    }
    for (int i = 0; i < count; i++) {
        gpio_set_level(CONFIG_WELLD_STATUS_LED_GPIO, 1);
        delay_at_least_ms(on_ms);
        gpio_set_level(CONFIG_WELLD_STATUS_LED_GPIO, 0);
        if (i + 1 < count) delay_at_least_ms(off_ms);
    }
}

void status_led_heartbeat(void)   { blink(1, 20, 0); }
void status_led_send_failed(void) { blink(3, 80, 200); }
void status_led_not_joined(void)  { blink(2, 400, 300); }
void status_led_reset_done(void)  { blink(5, 50, 80); }

#else

void status_led_heartbeat(void)   {}
void status_led_send_failed(void) {}
void status_led_not_joined(void)  {}
void status_led_reset_done(void)  {}

#endif
