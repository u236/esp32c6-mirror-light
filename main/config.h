#ifndef CONFIG_H
#define CONFIG_H

#define MANUFACTURER_NAME       "HOMEd"
#define MODEL_NAME              "Mirror Light"

#define ZCL_VERSION             3
#define APP_VERSION             1
#define POWER_SOURCE            4

#define LIGHT_ENDPOINT          1
#define RESET_TIMEOUT           5000

#define BUTTON_PIN              9
#define LED_PIN                 18
#define SENSOR_PIN              19
#define COLD_PIN                20
#define WARM_PIN                21

#define LIGHT_FREQUENCY         4000
#define SENSOR_FREQUENCY        38000

#define DUTY_MAX                1023
#define FADE_TIME               500

#define LEVEL_MIN               3
#define COLOR_TEMPERATURE_MIN   153
#define COLOR_TEMPERATURE_MAX   500

#define SENSOR_COUNT_MIN        3
#define SENSOR_COUNT_MAX        20
#define SENSOR_LIGHT_STEP       5

#endif
