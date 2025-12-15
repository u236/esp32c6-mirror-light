#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "esp_zigbee_attribute.h"
#include "esp_zigbee_core.h"
#include "nvs_flash.h"
#include "config.h"
#include "crc16.h"
#include "light.h"

static const char *tag = "light";
static light_data_t *data;
static TickType_t tick = 0;

static void update_data()
{
    uint16_t cold = 0, warm = 0;

    if (data->status)
    {
        double delta = data->color_temperature_max - data->color_temperature_min, level = (data->level + LEVEL_MIN) / (255.0 - LEVEL_MIN);

        cold = (uint16_t) (DUTY_MAX * (data->color_temperature_max - data->color_temperature) / delta * level);
        warm = (uint16_t) (DUTY_MAX * (data->color_temperature - data->color_temperature_min) / delta * level);
    }

    ledc_fade_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    ledc_fade_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);

    ledc_set_fade_with_time(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, cold > DUTY_MAX ? DUTY_MAX : cold, FADE_TIME);
    ledc_set_fade_with_time(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, warm > DUTY_MAX ? DUTY_MAX : warm, FADE_TIME);

    ledc_fade_start(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, LEDC_FADE_NO_WAIT);
    ledc_fade_start(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, LEDC_FADE_NO_WAIT);

    tick = xTaskGetTickCount();
}

static void store_task(void *arg)
{
    (void) arg;

    while (1)
    {
        if (tick && xTaskGetTickCount() > tick + 1000)
        {
            nvs_handle_t nvs_handle;
            size_t size = sizeof(light_data_t);

            data->crc = crc16((uint8_t*) data, size - 2);

            nvs_open("nvs", NVS_READWRITE, &nvs_handle);
            nvs_set_blob(nvs_handle, "light", data, size);
            nvs_commit(nvs_handle);
            nvs_close(nvs_handle);

            tick = 0;
        }

        vTaskDelay(10);
    }
}

void light_init(light_data_t *light_data)
{
    ledc_timer_config_t timer_config;
    ledc_channel_config_t channel_config;
    nvs_handle_t nvs_handle;
    size_t size = sizeof(light_data_t);

    data = light_data;

    memset(&timer_config, 0, sizeof(timer_config));
    timer_config.speed_mode = LEDC_LOW_SPEED_MODE;
    timer_config.duty_resolution = LEDC_TIMER_10_BIT;
    timer_config.timer_num = LEDC_TIMER_0;
    timer_config.freq_hz = LIGHT_FREQUENCY;
    timer_config.clk_cfg = LEDC_USE_XTAL_CLK;

    memset(&channel_config, 0, sizeof(channel_config));
    channel_config.speed_mode = LEDC_LOW_SPEED_MODE;
    channel_config.timer_sel = LEDC_TIMER_0;

    ledc_fade_func_install(0);
    ledc_timer_config(&timer_config);

    channel_config.gpio_num = COLD_PIN;
    channel_config.channel = LEDC_CHANNEL_0;
    ledc_channel_config(&channel_config);

    channel_config.gpio_num = WARM_PIN;
    channel_config.channel = LEDC_CHANNEL_1;
    ledc_channel_config(&channel_config);

    nvs_open("nvs", NVS_READONLY, &nvs_handle);
    nvs_get_blob(nvs_handle, "light", data, &size);
    nvs_close(nvs_handle);

    if (data->crc != crc16((uint8_t*) data, size - 2))
    {
        ESP_LOGW(tag, "status read error, using default values");

        memset(data, 0, sizeof(light_data_t));
        data->status = 1;
        data->level = 50;
        data->level_min = LEVEL_MIN;
        data->color_temperature = 400;
        data->color_capabilities = 0x0010;
        data->color_temperature_min = COLOR_TEMPERATURE_MIN;
        data->color_temperature_max = COLOR_TEMPERATURE_MAX;
    }
    else
        ESP_LOGI(tag, "status read successfully");

    xTaskCreate(store_task, "store", 4096, NULL, 0, NULL);
    update_data();
}

void light_set_status(uint8_t status, uint8_t report)
{
    if (data->status == status)
        return;

    ESP_LOGI(tag, "Status set to %s", status ? "ON" : "OFF");
    data->status = status;
    update_data();

    if (!report || !esp_zb_bdb_dev_joined())
        return;

    esp_zb_lock_acquire(portMAX_DELAY);
    esp_zb_zcl_set_attribute_val(LIGHT_ENDPOINT, ESP_ZB_ZCL_CLUSTER_ID_ON_OFF, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE, ESP_ZB_ZCL_ATTR_ON_OFF_ON_OFF_ID, &data->status, false);
    esp_zb_lock_release();
}

void light_set_level(uint8_t level, uint8_t report)
{
    if (data->level == level)
        return;

    ESP_LOGI(tag, "Level set to %d", level);
    data->level = level;
    update_data();

    if (!report || !esp_zb_bdb_dev_joined())
        return;

    esp_zb_lock_acquire(portMAX_DELAY);
    esp_zb_zcl_set_attribute_val(LIGHT_ENDPOINT, ESP_ZB_ZCL_CLUSTER_ID_LEVEL_CONTROL, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE, ESP_ZB_ZCL_ATTR_LEVEL_CONTROL_CURRENT_LEVEL_ID, &data->level, false);
    esp_zb_lock_release();
}

void light_set_color_temperature(uint16_t color_temperature, uint8_t report)
{
    if (data->color_temperature == color_temperature)
        return;

    ESP_LOGI(tag, "Color temperatire set to %d", color_temperature);
    data->color_temperature = color_temperature;
    update_data();

    if (!report || !esp_zb_bdb_dev_joined())
        return;

    esp_zb_lock_acquire(portMAX_DELAY);
    esp_zb_zcl_set_attribute_val(LIGHT_ENDPOINT, ESP_ZB_ZCL_CLUSTER_ID_COLOR_CONTROL, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_COLOR_TEMPERATURE_ID, &data->color_temperature, false);
    esp_zb_lock_release();
}
