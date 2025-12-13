#include "esp_log.h"
#include "esp_zigbee_core.h"
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "nvs_flash.h"
#include "config.h"

typedef struct light_data_s
{
    uint8_t  status;
    uint8_t  level;
    uint8_t  color_h;
    uint8_t  color_s;
    uint16_t color_x;
    uint16_t color_y;
    uint16_t color_temperature;
    uint8_t  color_mode;
    uint16_t crc;
} light_data_t;

static const char *tag = "zigbee";

static gptimer_handle_t timer;
static TaskHandle_t button_handle, timer_handle;
static light_data_t light_data;

static char manufacturer[32], model[32];
static uint8_t zcl_version = ZCL_VERSION, app_version = APP_VERSION, power_source = POWER_SOURCE;
static uint16_t color_temperature_min = 139, color_temperature_max = 500, color_capabilities = 0x0010;

static void IRAM_ATTR button_handler(void *arg)
{
    (void) arg;
    xTaskResumeFromISR(button_handle);
}

static bool IRAM_ATTR timer_handler(gptimer_handle_t timer, const gptimer_alarm_event_data_t *event, void *arg)
{
    (void) event;
    (void) arg;

    gptimer_stop(timer);
    xTaskResumeFromISR(timer_handle);

    return true;
}

static void set_zcl_string(char *buffer, char *value)
{
    buffer[0] = (char) strlen(value);
    memcpy(buffer + 1, value, buffer[0]);
}

static void start_commissioning(uint8_t mode_mask)
{
    esp_zb_bdb_start_top_level_commissioning(mode_mask);
}

static void attribute_handler(const esp_zb_zcl_set_attr_value_message_t *message)
{
    switch (message->info.cluster)
    {
        case ESP_ZB_ZCL_CLUSTER_ID_ON_OFF:

            switch (message->attribute.id)
            {
                case ESP_ZB_ZCL_ATTR_ON_OFF_ON_OFF_ID:
                    light_data.status = *(uint8_t*) message->attribute.data.value;
                    ESP_LOGI(tag, "Light is %s", light_data.status ? "on" : "off");
                    // light_update();
                    return;
            }

            break;

        case ESP_ZB_ZCL_CLUSTER_ID_LEVEL_CONTROL:

            switch (message->attribute.id)
            {
                case ESP_ZB_ZCL_ATTR_LEVEL_CONTROL_CURRENT_LEVEL_ID:
                    light_data.level = *(uint8_t*) message->attribute.data.value;
                    ESP_LOGI(tag, "Light level is %d", light_data.level);
                    // light_update();
                    return;
            }

            break;

        case ESP_ZB_ZCL_CLUSTER_ID_COLOR_CONTROL:

            switch (message->attribute.id)
            {
                case ESP_ZB_ZCL_ATTR_COLOR_CONTROL_COLOR_TEMPERATURE_ID:
                    light_data.color_temperature = *(uint16_t*) message->attribute.data.value;
                    ESP_LOGI(tag, "Light CT is %d", light_data.color_temperature);
                    // light_update();
                    return;
            }

            break;
    }

    ESP_LOGI(tag, "cluster 0x%04X attribute 0x%04X value updated", message->info.cluster, message->attribute.id);
}

static esp_err_t action_handler(esp_zb_core_action_callback_id_t callback_id, const void *message)
{
    switch (callback_id)
    {
        case ESP_ZB_CORE_SET_ATTR_VALUE_CB_ID:
            attribute_handler((esp_zb_zcl_set_attr_value_message_t*) message);
            break;

        default:
            break;
    }

    return ESP_OK;
}

static void zigbee_task(void *arg)
{
    (void) arg;

    esp_zb_cfg_t zigbee_config;
    esp_zb_endpoint_config_t endpoint_config;

    esp_zb_attribute_list_t *attr_list_basic = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_BASIC), *attr_list_groups = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_GROUPS), *attr_list_on_off = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_ON_OFF), *attr_list_level = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_LEVEL_CONTROL), *attr_list_color = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_COLOR_CONTROL);
    esp_zb_cluster_list_t *cluster_list = esp_zb_zcl_cluster_list_create();
    esp_zb_ep_list_t *ep_list = esp_zb_ep_list_create();

    memset(&zigbee_config, 0, sizeof(zigbee_config));
    zigbee_config.esp_zb_role = ESP_ZB_DEVICE_TYPE_ROUTER;
    zigbee_config.install_code_policy = false;
    zigbee_config.nwk_cfg.zczr_cfg.max_children = 16;

    memset(&endpoint_config, 0, sizeof(endpoint_config));
    endpoint_config.endpoint = LIGHT_ENDPOINT;
    endpoint_config.app_profile_id = ESP_ZB_AF_HA_PROFILE_ID;
    endpoint_config.app_device_id = ESP_ZB_HA_COLOR_DIMMABLE_LIGHT_DEVICE_ID;

    set_zcl_string(manufacturer, MANUFACTURER_NAME);
    set_zcl_string(model, MODEL_NAME);

    esp_zb_basic_cluster_add_attr(attr_list_basic, ESP_ZB_ZCL_ATTR_BASIC_ZCL_VERSION_ID, &zcl_version);
    esp_zb_basic_cluster_add_attr(attr_list_basic, ESP_ZB_ZCL_ATTR_BASIC_APPLICATION_VERSION_ID, &app_version);
    esp_zb_basic_cluster_add_attr(attr_list_basic, ESP_ZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, manufacturer);
    esp_zb_basic_cluster_add_attr(attr_list_basic, ESP_ZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID, model);
    esp_zb_basic_cluster_add_attr(attr_list_basic, ESP_ZB_ZCL_ATTR_BASIC_POWER_SOURCE_ID, &power_source);

    esp_zb_on_off_cluster_add_attr(attr_list_on_off, ESP_ZB_ZCL_ATTR_ON_OFF_ON_OFF_ID, &light_data.status);
    esp_zb_level_cluster_add_attr(attr_list_level, ESP_ZB_ZCL_ATTR_LEVEL_CONTROL_CURRENT_LEVEL_ID, &light_data.level);

    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_CURRENT_HUE_ID, &light_data.color_h);
    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_CURRENT_SATURATION_ID, &light_data.color_s);
    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_CURRENT_X_ID, &light_data.color_x);
    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_CURRENT_Y_ID, &light_data.color_y);
    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_COLOR_TEMPERATURE_ID, &light_data.color_temperature);
    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_COLOR_MODE_ID, &light_data.color_mode);
    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_ENHANCED_COLOR_MODE_ID, &light_data.color_mode);
    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_COLOR_TEMP_PHYSICAL_MIN_MIREDS_ID, &color_temperature_min);
    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_COLOR_TEMP_PHYSICAL_MAX_MIREDS_ID, &color_temperature_max);
    esp_zb_color_control_cluster_add_attr(attr_list_color, ESP_ZB_ZCL_ATTR_COLOR_CONTROL_COLOR_CAPABILITIES_ID, &color_capabilities);

    esp_zb_cluster_list_add_basic_cluster(cluster_list, attr_list_basic, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_groups_cluster(cluster_list, attr_list_groups, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_on_off_cluster(cluster_list, attr_list_on_off, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_level_cluster(cluster_list, attr_list_level, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_color_control_cluster(cluster_list, attr_list_color, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);

    esp_zb_ep_list_add_ep(ep_list, cluster_list, endpoint_config);

    esp_zb_init(&zigbee_config);
    esp_zb_set_primary_network_channel_set(ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK);
    esp_zb_device_register(ep_list);
    esp_zb_core_action_handler_register(action_handler);
    esp_zb_start(false);

    esp_zb_stack_main_loop();
}

static void button_task(void *arg)
{
    (void) arg;

    while (1)
    {
        vTaskSuspend(NULL);

        if (gpio_get_level(BUTTON_PIN))
        {
            gptimer_stop(timer);
            continue;
        }

        gptimer_set_raw_count(timer, 0);
        gptimer_start(timer);
    }
}

static void timer_task(void *arg)
{
    (void) arg;

    vTaskSuspend(NULL);

    if (!esp_zb_bdb_dev_joined())
        esp_zb_factory_reset();

    esp_zb_bdb_reset_via_local_action();
    vTaskDelete(NULL);
}

void esp_zb_app_signal_handler(esp_zb_app_signal_t *signal)
{
    esp_zb_app_signal_type_t type = *signal->p_app_signal;
    esp_err_t error = signal->esp_err_status;

    switch (type)
    {
        case ESP_ZB_ZDO_SIGNAL_SKIP_STARTUP:
            ESP_LOGI(tag, "Stack initialized");
            start_commissioning(ESP_ZB_BDB_MODE_INITIALIZATION);
            break;

        case ESP_ZB_ZDO_SIGNAL_LEAVE:
            esp_zb_factory_reset();
            break;

        case ESP_ZB_BDB_SIGNAL_DEVICE_FIRST_START:
        case ESP_ZB_BDB_SIGNAL_DEVICE_REBOOT:

            if (error != ESP_OK)
            {
                ESP_LOGW(tag, "Failed to initialize stack, status: %s", esp_err_to_name(error));
                break;
            }

            if (esp_zb_bdb_is_factory_new())
                start_commissioning(ESP_ZB_BDB_MODE_NETWORK_STEERING);

            break;

        case ESP_ZB_BDB_SIGNAL_STEERING:

            if (error != ESP_OK)
            {
                ESP_LOGI(tag, "Network steering failed, status: %s", esp_err_to_name(error));
                esp_zb_scheduler_alarm((esp_zb_callback_t) start_commissioning, ESP_ZB_BDB_MODE_NETWORK_STEERING, 1000);
            }
            else
            {
                esp_zb_ieee_addr_t pan_id;
                esp_zb_get_extended_pan_id(pan_id);
                ESP_LOGI(tag, "Successfully joined network, PAN ID: 0x%04x, extended PAN ID: %02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x)", esp_zb_get_pan_id(), pan_id[7], pan_id[6], pan_id[5], pan_id[4], pan_id[3], pan_id[2], pan_id[1], pan_id[0]);
                break;
            }

            break;

        default:
            ESP_LOGI(tag, "ZDO signal 0x%02x (%s), status: %s", type, esp_zb_zdo_signal_to_string(type), esp_err_to_name(error));
            break;
    }
}

void app_main(void)
{
    esp_zb_platform_config_t platform_config;
    gpio_config_t button_config;
    gptimer_config_t timer_config;
    gptimer_event_callbacks_t timer_callbacks;
    gptimer_alarm_config_t alarm_config;

    memset(&platform_config, 0, sizeof(platform_config));
    platform_config.radio_config.radio_mode = ZB_RADIO_MODE_NATIVE;
    platform_config.host_config.host_connection_mode = ZB_HOST_CONNECTION_MODE_NONE;

    memset(&button_config, 0, sizeof(button_config));
    button_config.pin_bit_mask = 1ULL << BUTTON_PIN;
    button_config.mode = GPIO_MODE_INPUT;
    button_config.intr_type = GPIO_INTR_ANYEDGE;

    memset(&timer_config, 0, sizeof(timer_config));
    timer_config.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    timer_config.direction = GPTIMER_COUNT_UP;
    timer_config.resolution_hz = 1000000;

    memset(&timer_callbacks, 0, sizeof(timer_callbacks));
    timer_callbacks.on_alarm = timer_handler;

    memset(&alarm_config, 0, sizeof(alarm_config));
    alarm_config.alarm_count = timer_config.resolution_hz * BUTTON_TIMEOUT;

    nvs_flash_init();
    esp_zb_platform_config(&platform_config);

    gpio_config(&button_config);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(BUTTON_PIN, button_handler, NULL);

    gptimer_new_timer(&timer_config, &timer);
    gptimer_register_event_callbacks(timer, &timer_callbacks, NULL);
    gptimer_set_alarm_action(timer, &alarm_config);
    gptimer_enable(timer);

    xTaskCreate(zigbee_task, "zigbee", 4096, NULL, 5, NULL);
    xTaskCreate(button_task, "button", 4096, NULL, 0, &button_handle);
    xTaskCreate(timer_task, "timer", 4096, NULL, 0, &timer_handle);
}
