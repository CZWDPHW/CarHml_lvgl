#ifndef CARMW_CAR_BOOT_LOGO_H
#define CARMW_CAR_BOOT_LOGO_H

#include "carmw/car_settings_saver.h"
#include <sys/types.h>

/* Zero-initialize once. Only the UI thread starts and polls the script. */
typedef struct {
    pid_t pid;
    bool pending, previous;
    car_settings_saver_t *saver;
} car_boot_logo_t;

typedef enum {
    CAR_BOOT_LOGO_WAITING,
    CAR_BOOT_LOGO_FAILED,
    CAR_BOOT_LOGO_WRITTEN,
    CAR_BOOT_LOGO_CURRENT
} car_boot_logo_result_t;

bool car_boot_logo_start(car_boot_logo_t *job, car_settings_saver_t *saver,
                         const char *directory, bool on);
car_boot_logo_result_t car_boot_logo_poll(car_boot_logo_t *job);
/* Blocking worker call, only after the local file has passed validation. */
car_boot_logo_result_t car_boot_logo_apply_usb(const char *directory);

#endif
