# 仪表设置项代码阅读手册

第一次读这个模块，建议从 **信息选项 → 行车信息 → 平均油耗** 开始。沿着这一行可以回答三个问题：它为什么出现在这里？按 OK 改了哪个值？仪表从哪里读到新值？再读 **行程资讯 → 车辆设置 → 雨刷器 → 感应雨刷**，就能看到同样一个开关，为什么有时要等车辆回报才会变化。

## 1. 从界面找到源码

| 根分类 | 可以顺着读的入口 | 在源码里搜 |
| --- | --- | --- |
| 行程资讯 | 行程统计、车辆设置。车辆设置下有灯光、转向灯、车门、雨刷器和保养 | `itinerary_menu`、`vehicle_menu` |
| 信息选项 | 行车信息里的车外温度、档位显示、平均油耗、车速显示。车速显示还取决于仪表风格 | `handle_info_key`、`driving_info_menu` |
| 我的座驾 | 仪表风格、计量单位、中间卡片、常规设置、节能设置、节能历史、车辆颜色 | `mycar_open` |
| 系统 | 语言、日期时间、版本信息、工厂设置、清缓存、开机动画 | `handle_system_key` |
| 互联 | 互联开关、模式和设备名。开关及模式进入本地配置，设备名由页面读取 | `UI_SETTINGS_VIEW_CONNECT`、`connect_read_name` |

根菜单由 `handle_root_key` 分派。行程资讯和信息选项共用 `UI_SETTINGS_VIEW_ROOT`，调试时还要看 `root_index` 和 `root_locked`，才能区分焦点在分类图标上还是已经进入下面的列表。[根菜单按键](../src/ui/settings/ui_settings_page.c#L2864) · [页面状态定义](../src/ui/settings/ui_settings_page.h) · [菜单数组](../src/ui/settings/ui_settings_menu.c)

**从一行中文反查。** 在中文资源里搜“感应雨刷”，会看到相近的译文。到绑定表查哪一个文案 ID 绑定了当前功能，再去菜单数组确认入口。这个例子依次找到 `UI_TEXT_WIPER_SPEED_SENSE` → `UI_SETTINGS_WIPER_SPEED_SENSE` → `wiper_menu`。有些手写页面用英文标签建行，再由语言层翻译，可以从上表的按键函数反查。[中文资源](../src/ui/settings/translations/zh_cn.h) · [功能绑定](../src/ui/settings/ui_settings_bindings.inc#L221) · [手写页面的翻译](../src/ui/settings/ui_settings_language.c)

## 2. 跟一次 OK：平均油耗

这里的“平均油耗”控制仪表是否显示该信息。要找油耗数值的计算或来源，应从车况数据继续追；这个菜单项保存的是一个开关。

| 顺序 | 打开位置 | 读到什么 |
| --- | --- | --- |
| ① 找到行 | [菜单数组](../src/ui/settings/ui_settings_menu.c) 中的 `driving_info_menu` | `UI_SETTINGS_DRV_AVG_FUEL` 排在档位显示后面。列表的行号随数组顺序变化。 |
| ② 找到值 | [平均油耗绑定](../src/ui/settings/ui_settings_bindings.inc#L191) | `MODEL_LOCAL` 表示本地设置。`local_offset` 指向 `car_settings_values_t.avg_fuel_on`，`set_local` 指向 `car_settings_set_avg_fuel_on`。 |
| ③ 看 OK | [通用列表按键](../src/ui/settings/ui_settings_model.inc#L243) | 光标在该行时，`model_key` 通过 `model_value` 读现值，再调用 `set_local(s_settings, current == 0U)`。原值为 0，就请求打开。 |
| ④ 看变更通知 | [本地 setter](../src/car_settings.c#L577) 和 [应用回调](../main.c) 中的 `settings_changed` | 值改变后，`set_flag` 经 `mark_changed` 更新版本并通知应用。`ui_app_settings_refresh` 刷新设置页，也用缓存的车况重新刷新当前仪表风格。 |
| ⑤ 对照两个显示位置 | [菜单渲染](../src/ui/settings/ui_settings_model.inc#L197) 和 [仪表数据覆盖](../src/ui/ui_app.c#L385) | 菜单右侧把 0/1 显示成“关/开”。仪表侧通过 `settings_override_units` 把同一字段复制到 `s_last_view.state.avg_fuel_on`，供当前风格绘制。 |

可以先在 `car_settings_set_avg_fuel_on` 下断点，再从行车信息页选中“平均油耗”按 OK。若刚进页面时第一次 OK 没进断点，观察 `page->st.drv_index`：初值 `NONE`（`0xFF`）代表还没有选中行，此时 OK 先选第一条可选行。移到“平均油耗”再按 OK 才会调用 setter。[列表选中与执行](../src/ui/settings/ui_settings_model.inc#L243)

### 什么时候能在文件里看到改动？

板端正常运行时，设置先改内存。保存线程在 ACC（车辆附件电源）由开转关时请求写入；首次收到的有效 ACC 状态已经是关时，也会请求保存。程序正常退出和升级保存回调另有显式刷新路径。保存代码将快照写到临时文件再替换目标，默认路径是 `/opt/car_dashboard/setting.cfg`。排查“界面已变，文件还是旧值”时，可依次看变更版本、ACC 状态和保存返回值。[保存触发](../src/car_settings_saver.c#L183) · [快照写盘](../src/car_settings.c#L947) · [应用接入](../main.c) · [默认路径](../include/carmw/car_settings.h#L24)

PC 模拟器使用 SDL 偏好目录中的 `dashboard.cfg`。启动时恢复仪表风格、车速显示开关和车辆颜色。“平均油耗”在本次运行中会生效，重新启动后按默认值初始化。对照 `load_dashboard_preferences` 和 `save_dashboard_preferences` 可以看出哪些字段跨启动保留。[PC 偏好读写](../main.c#L152)

## 3. 跟一次车辆回报：感应雨刷

在 **行程资讯 → 车辆设置 → 雨刷器** 选中“感应雨刷”。这一行也显示“开/关”，但它读的是仪表保存的最近一次车辆状态。调试时，把“请求发出去”和“新状态回来”作为两个观察点。

1. **确定读什么。** `UI_SETTINGS_WIPER_SPEED_SENSE` 的绑定类型为 `MODEL_MCU_SWITCH`，`bool_value` 指向页面缓存 `s_vs_wiper_speed`，`command_index` 为 20。这里的 20 是协议编号，移动菜单行时仍使用它。[感应雨刷绑定](../src/ui/settings/ui_settings_bindings.inc#L221)
2. **跟到发送。** 假设缓存为关，OK 会使 `model_key` 调用 `vehicle_send(20, 1)`。`car_cmd_set_vehicle_setting` 组装模块 `0x16` 的请求，三个载荷字节为 `86 54 00`（十六进制）。其中 `0x54` 的低六位是编号 20，高两位是状态 1。应用注册的 `settings_send_cmd` 将请求交给 `car_link_exec`。[按键](../src/ui/settings/ui_settings_model.inc#L243) · [页面发送](../src/ui/settings/ui_settings_page.c#L2372) · [命令编码](../src/car_command.c#L325) · [发送回调](../main.c#L209)
3. **跟到回读。** `car_decode_high_func` 解析 `0x86` 回报。单项回报的 `case 20U` 和全量位图分支都能更新 `state->vehicle_setting.rain_sensing_wipers`。因此抓到全量回报时也可以在这个字段上验证变化。[单项回报](../src/car_decode.c#L522) · [全量位图](../src/car_decode.c#L626)
4. **看文字何时改变。** `settings_apply_view` 把车辆设置交给 `ui_settings_page_set_vehicle_settings`。后者比较新旧值，更新 `s_vs_wiper_speed`，再刷新雨刷列表。若只命中发送断点，下一步就观察解码字段和页面缓存；模拟器也注册发送回调，画面翻转仍需要相应的车况更新。[快照分发](../src/ui/ui_app.c#L431) · [页面回读](../src/ui/settings/ui_settings_page.c#L3825)

**另一种交互是“点灯灵敏度”。** 进入“车辆设置 → 灯光设置”后，该项受工厂功能位 6 控制。它的绑定是 `MODEL_SELECT`：第一次在该行按 OK，把回读档位复制到选择页；上下键移动候选项，再按 OK 才由 `handle_select_key` 确认。发送使用扩展命令 `control = 2`。读这种设置时，要同时观察候选位置 `select_index` 和回读值 `s_vs_headlight_sensitivity`。[灵敏度绑定](../src/ui/settings/ui_settings_bindings.inc#L297) · [选择与发送](../src/ui/settings/ui_settings_page.c#L2476)

## 4. 打开、导航和刷新

| 想弄清的问题 | 顺着读 | 可观察的状态 |
| --- | --- | --- |
| 设置页何时创建？ | `map_key` → `ui_app_settings_open` → `ui_settings_page_create` | 首次打开才建控件；后续打开复用控件并重置导航。收到车况后，打开门限为车速低于 5 km/h。按键入口也允许尚无车况时发起打开。[按键入口](../src/ui/car_ui_key.c) · [首次创建](../src/ui/ui_app.c#L571) |
| 为什么菜单消失？ | `ui_app_apply` → `settings_sync` 或 `ui_app_settings_close` | 有效车况下，车速达到 5 km/h 会隐藏菜单；会话仍在时降速可恢复原位置。无操作达到 8 秒会关闭会话，重新打开从根页开始。[可见条件](../src/ui/ui_app.c#L66) · [超时与关闭](../src/ui/ui_app.c) |
| 一个键去了哪一页？ | `ui_app_handle_key` → `ui_settings_page_key` → 当前视图的处理函数 | 在 `switch(page->st.view)` 找页面。普通列表继续走 `model_key`；日期滚轮、保养里程编辑、车辆颜色等走各自的处理函数。[按键分派](../src/ui/settings/ui_settings_page.c#L3410) |
| 什么时候重画？ | 按键处理成功 → `ui_settings_page_apply` → `view_sync` 和当前列表的样式函数 | `page->st` 记录页面和光标；`model_render` 根据绑定读值、写标签、更新选中状态。车辆回读也能单独触发相关列表刷新。[页面刷新](../src/ui/settings/ui_settings_page.c#L1835) · [列表渲染](../src/ui/settings/ui_settings_model.inc#L197) |
| 按返回后光标去哪？ | `ui_app_settings_back` → `ui_settings_page_back` | 子页由当前视图决定父页及选中行。一路退到根页，没有上一级时由应用关闭会话。[逐页返回逻辑](../src/ui/settings/ui_settings_page.c#L2085) |

**手写页要读它自己的 OK 分支。** 例如“我的座驾 → 计量单位”在切换某行时已写入本地模型，底部确认只负责返回。“我的座驾 → 常规设置”的白天亮度则同时调用本地亮度 setter 和 `routine_send_backlight`。只读通用绑定表会漏掉这两种行为。[计量单位](../src/ui/settings/ui_settings_page.c#L2974) · [常规设置](../src/ui/settings/ui_settings_page.c#L3146) · [车辆颜色](../src/ui/settings/ui_settings_color.inc)

## 5. 找到实现，却在界面上看不到

按下面的顺序检查，通常可以直接定位是哪一层决定了可见性。

1. **先查父入口和本行是否都在菜单数组中。** 当前 `itinerary_menu` 注释了 `UI_SETTINGS_IT_ASSIST`，因此从根菜单走不到“驾驶员辅助 → 驻车辅助”。即便单独查看 `parking_menu`，前方雷达、倒车雷达、雷达音量也已注释。旧资料里的雷达音量仍可用来读协议绑定，但要从界面跟踪按键，请用上面的感应雨刷例子。[当前菜单定义](../src/ui/settings/ui_settings_menu.c#L7)
2. **再查功能位与仪表风格。** `model_item_visible` 检查工厂功能位；通用绑定里 `feature_bit = 0` 表示无此限制。比如“智能钥匙上锁”需要位 2。“车速显示”单独查询当前风格的 `has_digital_speed_setting`。隐藏行会被方向键跳过。[可见性与光标](../src/ui/settings/ui_settings_model.inc) · [车门绑定](../src/ui/settings/ui_settings_bindings.inc)
3. **若行存在但文字不符，查译文和字形。** 通用列表通过 `ui_settings_text_get` 查文案；当前已注册简体中文和英文，缺少资源时回退英文。中文标签还要经过字形检查。排查时先看返回的字符串，再看最终交给 LVGL 的标签文本。[语言表](../src/ui/settings/ui_settings_text.c) · [标签与字体](../src/ui/settings/ui_settings_language.c#L326)

### 读完后可以对照的测试

| 想验证的行为 | 对照位置 |
| --- | --- |
| 本地默认值、变更通知、保存后重新加载、首次 ACC 即为关 | [设置模型测试](../tests/test_settings.c) 中的 `test_defaults`、`test_dirty_and_notify`、`test_save_and_reload`、`test_saver_first_acc_off` |
| 一条车辆设置指令怎样编码 | [命令测试](../tests/test_command.c#L96) 中对 `req.payload` 的断言 |
| 移动选中行或重复注入相同数据时，LVGL 刷了多少 | [设置页渲染测试](../tests/test_settings_perf.c) 中的 `flushed_pixels`、`renders`、`repeat_input` |

需要实际增删功能时，可以接着读[设置菜单维护手册](SETTINGS_EDITING.md)。核对某个入口是否可达，以当前菜单数组和父页按键分支为准。
