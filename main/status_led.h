#pragma once
#include <stdint.h>

/* Status LED on D4 (CONFIG_WELLD_STATUS_LED_ENABLED); every call is a no-op
 * when it is disabled. Patterns, see main/Kconfig.projbuild:
 *   status_led_heartbeat()  one 20 ms flash at wakeup
 *   status_led_send_failed() 3 short flashes
 *   status_led_not_joined()  2 long flashes
 *   status_led_reset_done()  5 fast flashes
 * Each blocks until its pattern is done and leaves the LED off. */
void status_led_heartbeat(void);
void status_led_send_failed(void);
void status_led_not_joined(void);
void status_led_reset_done(void);
