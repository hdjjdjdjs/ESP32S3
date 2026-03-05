#include <stdio.h>

/* esp api */
#include "esp_log.h"

/* freertos api */
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "drv_led.h"

void app_main(void)
{
    led_init();
    while(1)
    {
        led_on();
        vTaskDelay(pdMS_TO_TICKS(500));
        led_off();
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
