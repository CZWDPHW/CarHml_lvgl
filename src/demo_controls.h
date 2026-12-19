#ifndef CARMW_DEMO_CONTROLS_H
#define CARMW_DEMO_CONTROLS_H

#include "carmw/car_settings.h"

typedef void (*demo_send_frame_t)(uint8_t cmd, uint8_t op, const uint8_t *data, uint16_t len);

/* Create the manual controls and publish the stationary starting values once. */
void demo_controls_create(demo_send_frame_t send_frame, car_settings_t *settings, bool settings_demo);

#endif
