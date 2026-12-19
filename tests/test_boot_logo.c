#define _POSIX_C_SOURCE 200809L
#include "carmw/car_boot_logo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define CHECK(test) do { if(!(test)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #test); exit(1); } } while(0)

static void fixture(const char *name, const char *data)
{
    FILE *f = fopen(name, "w");
    CHECK(f && fputs(data, f) >= 0 && fclose(f) == 0);
}

static car_boot_logo_result_t finish(car_boot_logo_t *job)
{
    car_boot_logo_result_t result = CAR_BOOT_LOGO_WAITING;
    for(unsigned i = 0; job->pid && i < 500; ++i) {
        nanosleep(&(struct timespec){0, 10000000}, NULL);
        result = car_boot_logo_poll(job);
    }
    CHECK(!job->pid);
    return result;
}

int main(void)
{
    char dir[] = "/tmp/carmw-logo-XXXXXX";
    CHECK(mkdtemp(dir) && chdir(dir) == 0 && setenv("PATH", dir, 1) == 0);
    car_settings_t settings = {0}, disk = {0};
    car_settings_saver_t saver = {0};
    car_boot_logo_t job = {0};
    CHECK(car_settings_load(&settings, "setting.cfg"));
    CHECK(car_settings_saver_start(&saver, &settings));
    fixture("LogoOff.fex", "off");
    CHECK(!car_boot_logo_start(&job, &saver, ".", false));
    /* Never run the real script. Require explicit no-reboot and saved settings. */
    fixture("update_bootlogo.sh",
        "#!/bin/sh\n"
        "[ \"$#\" = 2 ] && [ \"$1\" = --no-reboot ] || exit 2\n"
        "shift\n"
        "echo \"$1\" >> calls\n"
        "[ ! -f current ] || exit 10\n"
        "while IFS= read -r line; do case $line in\n"
        "boot_logo_on=0) image=./LogoOff.fex ;; boot_logo_on=1) image=./LogoOn.fex ;;\n"
        "animation_style=1) saved=yes ;; esac; done < setting.cfg\n"
        "[ \"$image\" = \"$1\" ] && [ \"$saved\" = yes ] && [ ! -f fail ]\n");
    CHECK(chmod("update_bootlogo.sh", 0700) == 0);
    CHECK(car_settings_set_animation_style(&settings, 1));
    CHECK(car_boot_logo_start(&job, &saver, ".", false));
    CHECK(!car_boot_logo_start(&job, &saver, ".", true));
    CHECK(finish(&job) == CAR_BOOT_LOGO_WRITTEN);
    CHECK(car_boot_logo_poll(&job) == CAR_BOOT_LOGO_WAITING && job.pending);
    CHECK(!car_boot_logo_start(&job, &saver, ".", true));
    job = (car_boot_logo_t){0}; /* Simulate a fresh process after reboot. */
    CHECK(!settings.values.boot_logo_on && !car_settings_dirty(&settings));
    CHECK(!car_boot_logo_start(&job, &saver, ".", true));
    fixture("LogoOn.fex", "on");
    fixture("fail", "1");
    CHECK(car_boot_logo_start(&job, &saver, ".", true));
    CHECK(finish(&job) == CAR_BOOT_LOGO_FAILED && !job.pending);
    CHECK(!settings.values.boot_logo_on && !car_settings_dirty(&settings));
    CHECK(car_settings_load(&disk, "setting.cfg") && !disk.values.boot_logo_on);
    CHECK(unlink("fail") == 0);
    CHECK(car_boot_logo_start(&job, &saver, ".", true));
    CHECK(finish(&job) == CAR_BOOT_LOGO_WRITTEN);
    CHECK(car_boot_logo_poll(&job) == CAR_BOOT_LOGO_WAITING && job.pending);
    CHECK(car_settings_load(&disk, "setting.cfg") && disk.values.boot_logo_on);
    car_settings_saver_stop(&saver);

    /* Block creation of the temporary settings file. */
    job = (car_boot_logo_t){0};
    CHECK(car_settings_load(&settings, "setting.cfg"));
    CHECK(mkdir("setting.cfg.tmp", 0700) == 0);
    CHECK(car_settings_saver_start(&saver, &settings));
    CHECK(!car_boot_logo_start(&job, &saver, ".", false));
    CHECK(settings.values.boot_logo_on && !job.pending);
    car_settings_saver_stop(&saver);
    char calls[128] = {0};
    FILE *f = fopen("calls", "r");
    CHECK(f && fread(calls, 1, sizeof(calls)-1, f) > 0 && fclose(f) == 0);
    CHECK(!strcmp(calls, "./LogoOff.fex\n./LogoOn.fex\n./LogoOn.fex\n"));
    CHECK(car_boot_logo_apply_usb(".") == CAR_BOOT_LOGO_WRITTEN);
    fixture("current","1");
    CHECK(car_boot_logo_apply_usb(".") == CAR_BOOT_LOGO_CURRENT);
    unlink("current");
    rmdir("setting.cfg.tmp");
    unlink("calls"); unlink("LogoOn.fex"); unlink("LogoOff.fex");
    unlink("update_bootlogo.sh"); unlink("setting.cfg");
    CHECK(chdir("/") == 0 && rmdir(dir) == 0);
    puts("Boot logo tests passed");
    return 0;
}
