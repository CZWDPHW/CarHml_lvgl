#!/bin/sh
# T113 仪表守护进程。boot_flag 为 0 时启动 A，为 1 时启动 B。
APP_HOME=${CAR_APP_HOME:-/opt/car}
USB_ROOT=${CAR_USB_ROOT:-/mnt/usb}
START_SECONDS=${CAR_START_SECONDS:-5}

[ ! -r "$APP_HOME/runtime_env.sh" ] || . "$APP_HOME/runtime_env.sh"
case "$USB_ROOT" in /*) ;; *) USB_ROOT="$PWD/$USB_ROOT" ;; esac
cd "$APP_HOME" || exit 1

run_app() (
    # 保留旧版回退所需的工作目录，子进程退出后守护进程仍在 /opt/car。
    app=$(readlink -f "$1") || return 1
    [ -f "$app" ] && [ -x "$app" ] || return 1
    cd "${app%/*}" || return 1

    start=$(date +%s)
    "$app" >/dev/null 2>&1
    case $? in
        75) sync; reboot; return 0 ;;  # 升级请求重启
        76) return 1 ;;                # LVGL 断言，立即回退
    esac
    [ "$(( $(date +%s) - start ))" -ge "$START_SECONDS" ]
)

check_md5() {
    [ -z "$hash" ] || [ "$hash" = "$(md5sum "$1" | awk '{print $1}')" ]
}

# 只恢复内嵌图片的程序。先写临时文件，避免覆盖 car_A 链接指向的历史版本。
recover_usb() {
    tmp=car_A.recovery-new
    for app in "$USB_ROOT"/*/car_dashboard_hml; do
        [ -f "$app" ] && [ -s "$app" ] || continue
        hash=
        if [ -f "$app.md5" ]; then
            hash=$(awk 'NR == 1 { sub(/\r$/, ""); print tolower($1); exit }' "$app.md5")
            [ -n "$hash" ] && check_md5 "$app" || continue
        fi

        rm -f "$tmp" || return 1
        if ! cp "$app" "$tmp" || ! chmod 755 "$tmp" || ! check_md5 "$tmp"; then
            rm -f "$tmp"
            continue
        fi
        sync
        mv -f "$tmp" car_A || return 1
        echo 0 > boot_flag || return 1
        if [ -n "$hash" ]; then
            echo "$hash" > car_dashboard_hml.md5 || return 1
        else
            rm -f car_dashboard_hml.md5 || return 1
        fi
        sync
        return 0
    done
    return 1
}

supervise() {
    case "$(tr -d ' \r\n' 2>/dev/null < boot_flag)" in
        1) first=car_B; second=car_A; fallback=0 ;;
        *) first=car_A; second=car_B; fallback=1 ;;
    esac
    run_app "$first" && return 0
    if [ -f "$second" ] && [ -x "$second" ]; then
        # 升级器根据 boot_flag 判断当前运行的版本。
        echo "$fallback" > boot_flag || return 1
        run_app "$second" && return 0
    fi
    recover_usb && run_app car_A
}

while :; do
    supervise
    sleep 1
done
