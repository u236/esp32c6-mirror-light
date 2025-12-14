#ifndef LIGHT_H
#define LIGHT_H

#include <stdint.h>

typedef struct light_data_s
{
    uint8_t  status;
    uint8_t  level;
    uint8_t  level_min;
    uint8_t  color_h;
    uint8_t  color_s;
    uint16_t color_x;
    uint16_t color_y;
    uint16_t color_temperature;
    uint8_t  color_mode;
    uint16_t color_capabilities;
    uint16_t color_temperature_min;
    uint16_t color_temperature_max;
    uint16_t crc;
} light_data_t;


void light_init(light_data_t *light_data);
void light_set_status(uint8_t status, uint8_t report);
void light_set_level(uint8_t level, uint8_t report);
void light_set_color_temperature(uint16_t color_temperature, uint8_t report);

#endif
