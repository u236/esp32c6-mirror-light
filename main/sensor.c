#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "config.h"
#include "sensor.h"

static light_data_t *data;
static uint32_t count = 0;
static uint8_t invert = 0;

static void check_sensor(void)
{
    if (!gpio_get_level(SENSOR_PIN))
    {
        count++;

        if (count >= SENSOR_COUNT_MAX && count % SENSOR_COUNT_MIN == 0 && data->status)
        {
            int level = data->level + SENSOR_LIGHT_STEP * (invert ? -1 : 1);
            light_set_level((uint8_t) (level < LEVEL_MIN ? LEVEL_MIN : level > 255 ? 255 : level), true);
        }

        return;
    }

    if (!count)
        return;

    if (count >= SENSOR_COUNT_MAX)
    {
        if (data->status)
            invert ^= 1;
    }
    else if (count >= SENSOR_COUNT_MIN)
    {
        if (data->status)
            invert = 0;

        light_set_status(data->status ? 0 : 1, true);
    }

    count = 0;
}

static void sensor_task(void *arg)
{
    (void) arg;

    TickType_t tick;
    uint8_t status = 0;

    while (1)
    {
        if (status)
            check_sensor();

        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_2, status ? 0 : 128);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_2);

        vTaskDelayUntil(&tick, status ? 23 : 2);
        status ^= 1;
    }
}

void sensor_init(light_data_t *light_data)
{
    gpio_config_t sensor_config;
    ledc_timer_config_t timer_config;
    ledc_channel_config_t channel_config;

    data = light_data;

    memset(&sensor_config, 0, sizeof(sensor_config));
    sensor_config.pin_bit_mask = 1ULL << SENSOR_PIN;
    sensor_config.mode = GPIO_MODE_INPUT;

    memset(&timer_config, 0, sizeof(timer_config));
    timer_config.speed_mode = LEDC_LOW_SPEED_MODE;
    timer_config.duty_resolution = LEDC_TIMER_8_BIT;
    timer_config.timer_num = LEDC_TIMER_1;
    timer_config.freq_hz = SENSOR_FREQUENCY;
    timer_config.clk_cfg = LEDC_USE_XTAL_CLK;

    memset(&channel_config, 0, sizeof(channel_config));
    channel_config.gpio_num = LED_PIN;
    channel_config.speed_mode = LEDC_LOW_SPEED_MODE;
    channel_config.channel = LEDC_CHANNEL_2;
    channel_config.timer_sel = LEDC_TIMER_1;
    channel_config.flags.output_invert = 1;

    gpio_config(&sensor_config);
    ledc_timer_config(&timer_config);
    ledc_channel_config(&channel_config);

    xTaskCreate(sensor_task, "sensor", 4096, NULL, 0, NULL);
}
