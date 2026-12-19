#define _POSIX_C_SOURCE 200809L
#include "carmw/car_boot_logo.h"

#include <errno.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static bool find_script(char *script, size_t size)
{
    const char *path = getenv("PATH");
    while(path && *path) {
        const char *end = strchr(path, ':');
        size_t len = end ? (size_t)(end - path) : strlen(path);
        if(len && len + sizeof("/update_bootlogo.sh") <= size) {
            snprintf(script, size, "%.*s/update_bootlogo.sh", (int)len, path);
            struct stat st;
            if(stat(script, &st) == 0 && S_ISREG(st.st_mode) && access(script, X_OK) == 0)
                return true;
        }
        path = end ? end + 1 : NULL;
    }
    return false;
}

static bool start_script(pid_t *pid, const char *directory, bool on)
{
    char image[512], script[512];
    struct stat st;
    int n = snprintf(image, sizeof(image), "%s/%s", directory, on ? "LogoOn.fex" : "LogoOff.fex");
    if(n < 0 || (size_t)n >= sizeof(image) || lstat(image, &st) != 0 ||
       !S_ISREG(st.st_mode) || st.st_size <= 0 || access(image, R_OK) != 0 ||
       !find_script(script, sizeof(script))) {
        fprintf(stderr, "boot logo: check %s and update_bootlogo.sh in PATH\n", image);
        return false;
    }
    /* A legacy one-argument script must reject this call before touching UBI. */
    char *argv[] = {script, "--no-reboot", image, NULL};
    int err = posix_spawn(pid, script, NULL, NULL, argv, environ);
    if(err) fprintf(stderr, "boot logo: spawn failed: %s\n", strerror(err));
    return !err;
}

static car_boot_logo_result_t wait_script(pid_t pid, int options)
{
    int status;
    pid_t result;
    do { result = waitpid(pid, &status, options); } while(result < 0 && errno == EINTR);
    if(result == 0) return CAR_BOOT_LOGO_WAITING;
    if(result > 0 && WIFEXITED(status)) {
        if(WEXITSTATUS(status) == 0) return CAR_BOOT_LOGO_WRITTEN;
        if(WEXITSTATUS(status) == 10) return CAR_BOOT_LOGO_CURRENT;
    }
    fprintf(stderr, "boot logo: script failed\n");
    return CAR_BOOT_LOGO_FAILED;
}

car_boot_logo_result_t car_boot_logo_apply_usb(const char *directory)
{
    pid_t pid;
    if(!start_script(&pid, directory, true)) return CAR_BOOT_LOGO_FAILED;
    return wait_script(pid, 0);
}

static void rollback(car_boot_logo_t *job)
{
    car_settings_set_boot_logo(job->saver->settings, job->previous);
    if(!car_settings_saver_flush(job->saver, CAR_SETTINGS_SAVE_BUDGET_MS))
        fprintf(stderr, "boot logo: failed to persist previous setting\n");
    job->pending = false;
}

bool car_boot_logo_start(car_boot_logo_t *job, car_settings_saver_t *saver,
                         const char *directory, bool on)
{
    if(job->pending || !saver->started || saver->settings->values.boot_logo_on == on)
        return false;

    job->saver = saver;
    job->previous = saver->settings->values.boot_logo_on;
    job->pending = true;
    car_settings_set_boot_logo(saver->settings, on);
    if(!car_settings_saver_flush(saver, CAR_SETTINGS_SAVE_BUDGET_MS) ||
       !start_script(&job->pid, directory, on)) {
        rollback(job);
        return false;
    }
    return true;
}

car_boot_logo_result_t car_boot_logo_poll(car_boot_logo_t *job)
{
    if(job->pid <= 0) return CAR_BOOT_LOGO_WAITING;
    car_boot_logo_result_t result = wait_script(job->pid, WNOHANG);
    if(result != CAR_BOOT_LOGO_WAITING) job->pid = 0;
    if(result == CAR_BOOT_LOGO_FAILED) rollback(job);
    return result;
}
