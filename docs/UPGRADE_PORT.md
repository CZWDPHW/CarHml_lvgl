# Qt 升级迁移与回退

升级前检查点：`c292787`，GitHub 标签 `pre-upgrade-20261118`。
分支：`codex/qt-upgrade-port`。恢复整个升级前源码可切换该标签；保留后续其它修改时，按逆序 revert 升级提交。
Git 回退是源码回退，不会自动撤销已经写入设备的系统文件或 MCU 固件。

## 分步提交

1. MCU 协议与 MD5：移植 Qt 的 CRC、头包、数据包、重传、进度、流校验、EOT。
2. Linux 升级执行：兼容 U 盘目录、APP 备份切换、system_update 文件安装、MCU 独占串口与恢复。
3. 接入：Qt 升级弹窗、后台检测、设置保存、5 秒重启、rcS 启动脚本及部署说明。

每步提交并推送，不修改升级前标签。Qt 参考为 `CarHml_XIAO/src/upgrademanager.cpp`、`ymodem.cpp`、`qml/ComControl/UpgradePopup.qml`。

第 1 步提交：`26e0b43`。MD5 标准向量、百万字符、Qt 方言模拟 MCU（短写、重传、包号回绕、CRC、填充、流校验、取消、EOT 超时）已在 Windows/MinGW 运行。
第 2 步提交：`d14f5ae`。第 3 步提交为弹窗、启动脚本和主程序接入。

第 2 步包含 Linux worker 与文件事务：常规串口由 UI 线程停止并 join，升级线程独占新串口，所有退出路径请求 UI 恢复常规端口与握手。升级线程不调用 LVGL。
系统目录覆盖、权限和 MD5 规则保持 Qt，逐文件临时写入、fsync、原子替换。临时文件使用独占创建；若断电留下 `.upgrade-new`，不会直接覆盖它，应先检查对应事务后清理。

BOARD 版本内嵌图片和动画，长期只保留 `/opt/car/car_A` 和 `car_B` 两份程序。升级时先复制并校验临时文件，需要一份新程序的临时空间。从 A 升级时，通过硬链接把当前程序保留在 B，将 `boot_flag` 写成 1 后再替换 A。从 B 升级时保留 B。发布成功后切换到 0，更新程序 MD5。

启动时和安装结束后，若两个入口都可执行，升级器将旧版指向 `releases/<md5>/car_dashboard_hml` 的链接转成普通文件，按引用清理旧目录。依赖同目录 `assets/` 的旧版本保留原来的链接。两个入口都是普通文件后才清理旧的 `car_baseline`。不要在迁移前手工删除 `releases/`。原有 `setting.cfg` 路径不变。
新版 BOARD 升级器只安装 APP 文件，不复制 U 盘或旧版本的 `assets/`。从旧版升级时请保留旧版的图片目录，旧升级器及回退版本仍可能使用它。若要从新版安装依赖外部图片的旧程序，需手动部署匹配的资源。

文件测试使用显式临时根目录，覆盖错误校验、首次安装、已安装版本、残留临时文件、跨卷组件发现、系统字体/Logo 替换，绝不写测试主机的 `/usr` 或 `/etc`。

## 兼容约定

```
/mnt/usb/<volume>/
  car_dashboard_hml
  car_dashboard_hml.md5
  LogoOn.fex      # 也支持 logo_update/LogoOn.fex，子目录优先
  <firmware>.bin
  <firmware>.bin.md5
  system_update/
    bin/          -> /usr/bin
    lib/          -> /usr/lib
    share/fonts/  -> /usr/share/fonts
    etc/          -> /etc
    res/          -> /mnt/resource
```

执行顺序为 system → APP → MCU → Logo。APP 成功后等待 7 秒再开始 MCU。

### 开机标志

首次部署把 `deploy/update_bootlogo.sh` 放到升级盘的 `system_update/bin/update_bootlogo.sh`，与新版 APP 和 MD5 一同安装。先确认 `df -h /opt/car` 有足够空间复制新版 APP。出现重启倒计时后拔盘，避免重复安装系统文件。确认板端 `command -v update_bootlogo.sh` 选中新脚本并具备执行权限。旧脚本不支持新参数，新脚本也会拒绝旧版单参数调用。

应用启动后，在车辆停稳且供电稳定时插入只带 `LogoOn.fex` 的 U 盘。新图沿用现有 17336832 字节模板。升级器用板上 `LogoOff.fex` 检查资源布局，允许 BMP 像素和打印密度变化。本地文件相同时跳过复制，替换时临时多占约 16.5 MiB。MD5 用于传输和回读校验，不能验证来源，请使用可信升级包。

开关关闭时仅更新本地文件。开启且其他升级成功时，即便本地已是同一份文件，应用仍调用 `update_bootlogo.sh --no-reboot /opt/car/LogoOn.fex`。脚本检查卷名和容量，只比较与镜像等长的卷内容，内容相同返回 10。写入并回读成功返回 0，应用统一倒计时 5 秒重启。设置页手动切换时由应用在确认成功后重启。刷写或校验失败时该次升级不会自动重启，请保持供电，检查卷状态。单卷整卷刷写期间断电仍有损坏风险，APP 的 A/B 回退不能恢复启动资源卷。
MCU：`/dev/ttyS2` 115200，FF/02 请求中含三字节大端长度及 UTF-8 文件名，等待 FF 状态同意帧。
YMODEM 保留 Qt 方言：头包 ACK 后 C；**数据包以 C 确认**；剩余 >128 用 1024 字节，否则用 128 字节；0x1A 填充；CRC16 CCITT 初值 0。
流 MD5 只统计确认成功的原始数据，排除填充和重传。

修正 Qt 的错误结果汇总、首次 APP 跳过校验、错误路径不恢复串口等行为；EOT 失败不能报成功。
Qt 并没有实际实现最终 A2 帧，不凭空添加 MCU 协议。
system_update 是在线文件覆盖，不等于系统分区 A/B。板端断电、串口和 MCU bootloader 需要真机验收。

## 首次部署到板子

在 Linux 交叉编译得到的可执行文件实际目标名见 CMake，不要把 Windows 测试程序放上板。
先停止旧 watchdog，避免两个监督脚本同时拉起串口程序。首次手动放置：

```
/opt/car/
  car_A             # 已编译的 LVGL 程序，chmod 755
  boot_flag         # 内容 0
  watchdog.sh       # deploy/watchdog.sh，chmod 755，LF 换行
  runtime_env.sh    # 可选：板端动态库路径等环境，不依赖 Qt
```

把 [rcS 示例](../deploy/rcS-upgrade-snippet.sh) 的块加到现有 `/etc/init.d/rcS` 末尾，仅添加一次，不覆盖原来的挂载、网络等启动流程。
watchdog 使用简单循环，不加锁、不记录 PID；由 rcS 保证只启动一次。断电后进程自然结束，下次开机由 rcS 重新启动。
必须由 watchdog 启动程序才能自动切换；直接运行 `./car_A` 不经过监督脚本。板端 LVGL 断言使用 `_exit(76)` 退出，watchdog 收到 76 后无论已运行多久均尝试另一版本；两者都失败后才从已挂载的 U 盘恢复。原 LVGL 默认断言处理为 `while(1)`，进程仍存活，旧 watchdog 无法察觉。此修复需同时部署重新编译的板端程序和更新后的 watchdog.sh；只更新脚本不能识别旧程序的断言死循环。
每次拉起程序重新读取 `boot_flag`，并进入该版本目录以兼容旧版相对路径。退出码 75 保留为升级重启的后备处理。
启动恢复：优先启动 boot_flag 指定的版本，文件不存在、不可执行或启动后 5 秒内退出，视为启动失败，改试另一个版本并记录对应 boot_flag。两者都失败时，扫描 `/mnt/usb/*/car_dashboard_hml`，复制至本地临时文件、chmod 755、sync 后替换 `car_A`，写 `boot_flag=0` 再运行。超过 5 秒才退出按运行期退出处理，仍重启当前版本；这不是应用健康检查，无法识别进程活着但界面卡住的情况。
应急恢复只需在 U 盘根目录放入内嵌图片的 `car_dashboard_hml`。提供 `.md5` 时，watchdog 会校验源文件和复制后的临时文件，两次都通过才替换 A。它忽略 U 盘上的 `assets/`，保留板上旧版的资源目录。没有可用程序时每秒重试。此恢复只涉及 APP，不执行 MCU 或 system_update。
必须保留已有 U 盘自动挂载服务；升级模块监测挂载结果，本身不执行 mount。
持久设置仍使用 `/opt/car_dashboard/setting.cfg`。

升级包延续 Qt 的文件名。板端新程序在 U 盘命名为 `car_dashboard_hml`，用 Linux `md5sum car_dashboard_hml > car_dashboard_hml.md5` 生成配套校验。
MCU 同理：`md5sum firmware.bin > firmware.bin.md5`，长度必须为 1..16777215 字节，UTF-8 文件名最多 110 字节。
新增或修改图片后重新构建 BOARD 程序并重新生成 MD5，升级包只需携带程序及其校验文件。
不需要新 tar.gz 包，不增加对 MCU 的新协议要求。

APP、MCU 的本地 MD5 分别是 `/opt/car/car_dashboard_hml.md5`、`/opt/car/bin.md5`。MCU 失败保留 `mcu_flag=1`，下次启动显示中断提示，重新插入正确固件包后重试；不在没有 U 盘的情况下猜测或自动烧写缓存文件。
全部组件结束后，APP 发布、系统文件变更或 Logo 实际刷写成功会请求一次重启。Logo 刷写失败会取消该次自动重启。单独 MCU 更新不重启 Linux。
重启前保存设置并停止工作线程，再执行 `/sbin/reboot`；执行失败时返回 75，由 watchdog 尝试 `reboot`。运行超过 5 秒后退出则 1 秒后重新启动当前版本，启动后 5 秒内退出则依次尝试另一版本及 U 盘恢复。

## 板端程序回退

停止 watchdog 后，写 `boot_flag=1`，再次启动 watchdog 即使用 B 及其原资源目录。
此操作只回退 APP；system_update 更新的系统文件和 MCU 固件不随 APP 回退。
源码回退使用 `git switch --detach pre-upgrade-20261118`；需要保留其它后续提交时，按第 3、2、1 步逆序 revert。

## 验证记录与真机验收

已运行：Windows/MinGW 核心链路 1743 项检查、MD5/YMODEM 模拟传输、隔离文件安装测试，以及包含升级弹窗在内的 9 项 UI 回归。
升级弹窗 1300 项检查覆盖中英文、字体缺字、800×580 居中、文字边界、特殊方向盘路由拦截及显示/销毁；四张预览在 `docs/preview/upgrade/`。
脚本通过 `sh -n` 语法检查。
watchdog 的 A/B 选择、快速崩溃回退、启动窗口外断言回退、双版本失败后的 USB 单文件恢复、旧资源保留、空文件、MD5 错误、复制失败、残留临时文件及重启请求在隔离环境中验证。测试替换了时钟、sync、reboot 等命令，不会执行主机重启。原生符号链接场景需 Linux 运行。

本次 Linux 开发虚拟机不可连接，因此 Linux worker、symlink APP 发布与实际 watchdog 进程测试尚未在 Linux 运行；Windows 的 POSIX 线程声明检查不代替 Linux 编译。
Linux 专用 APP 发布和资源回退测试已包含在 `test_upgrade_files.c`，watchdog 测试在 `test_watchdog.sh`。在 Linux 上执行：

```sh
cmake -S . -B build-upgrade -DCARMW_BUILD_UI=OFF
cmake --build build-upgrade --parallel 4
ctest --test-dir build-upgrade --output-on-failure
```

上板还需验证：只有 APP、只有 MCU、只有 system_update、三者组合；缺失/错误 MD5、同版本、多个 bin、拔盘、串口失败；升级失败后常规握手恢复；5 秒重启与设置保存；APP 发布过程各断电点；实际 MCU 的 FF 同意帧、C 应答、EOT 和固件启动结果。
在完成这些真机检查前，不把本地模拟测试当作烧写成功证明。
