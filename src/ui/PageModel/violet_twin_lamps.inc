/*
 * 顶部灯排
 * 顺序与宽度对应 QML：自动远光 56、示廓 56、近光 56、远光 56、前雾 40、后雾 40。
 * 近光灯同时接受 15（正常）与 229（远光辅助故障图），有 229 时优先故障图。
 */
static const ui_lamp_row_item_t s_top_lamps[] = {
    {"WarnIcon/auto_lamp.png",       NULL,                            16U, 0U,   56, 56},
    {"WarnIcon/width_lemp.png",      NULL,                            12U, 0U,   56, 56},
    {"WarnIcon/low_beam.png",        "WarnIcon/low_beam_faulty.png",  15U, 229U, 56, 56},
    {"WarnIcon/high_lamp.png",       NULL,                             9U, 0U,   56, 56},
    {"WarnIcon/FrontFogLights.png",  NULL,                            11U, 0U,   40, 40},
    {"WarnIcon/rear_fog_lights.png", NULL,                            10U, 0U,   40, 40},
};

/*
 * 左表盘灯群（ 中为 ForesterSpeed1 的子项）
 * 表项顺序与  声明顺序一致，保证重叠灯的 z 序相同。
 * group 用 static：跨样式切换重建页面时复用已加载的图片 RAM。
 */
static ui_lamp_group_t s_left_lamps;

static const ui_lamp_group_item_t s_left_lamp_items[] = {
    /* 制动液位低（ 水平居中 y=226）46×46，码 5 */
    { .variants = {{"WarnIcon/brake_r.png", 5U, 0U}}, .variant_count = 1,
      .x = 962, .y = 68, .w = 42, .h = 42 },

    /* 电子手刹 (340,226) 46×46，码 23 */
    { .variants = {{"WarnIcon/park.png", 23U, 0U}}, .variant_count = 1,
      .x = 698, .y = 68, .w = 42, .h = 42 },

    /* 自动驻车 (400,226) 46×46，码 46 / 91 共用一张图 */
    { .variants = {{"WarnIcon/park_auto.png", 46U, 91U}}, .variant_count = 1,
      .x = 742, .y = 68, .w = 42, .h = 42 },

    /* 胎压 (234,220) 52×52，码 24 */
    { .variants = {{"WarnIcon/tire_faulty.png", 24U, 0U}}, .variant_count = 1,
      .x = 786, .y = 68, .w = 42, .h = 42 },

    /* 前大灯随动转向 (122,216) 64×64，码 210 */
    { .variants = {{"WarnIcon/210.png", 210U, 0U}}, .variant_count = 1,
      .x = 830, .y = 68, .w = 42, .h = 42 },

    /* EyeSight 警告/暂停 (176,216) 64×64，码 216 / 228 */
    // { .variants = {{"WarnIcon/216.png", 216U, 0U},
    //                {"WarnIcon/228.png", 228U, 0U}},
    //   .variant_count = 2, .x = 874, .y = 68, .w = 42, .h = 42 },

    /* 防碰撞关闭/警告 (288,112) 52×52，码 107 / 108 */
    { .variants = {{"WarnIcon/anti-collision_r.png", 107U, 0U},
                   {"WarnIcon/anti-collision.png", 108U, 0U}},
      .variant_count = 2, .x = 1138, .y = 214, .w = 42, .h = 42 },

      //车内有钥匙
    { .variants = {{"WarnIcon/70.png", 70U, 0U}}, .variant_count = 1,
      .x = 654, .y = 68, .w = 42, .h = 42 },

      //下坡辅助故障
    { .variants = {{"WarnIcon/153.png", 153U, 0U}}, .variant_count = 1,
      .x = 1182, .y = 214, .w = 42, .h = 42 },

    // { .variants = {{"WarnIcon/186.png", 186U, 0U}}, .variant_count = 1,
    //   .x = 1050, .y = 68, .w = 42, .h = 42 },

      //油量低
    { .variants = {{"WarnIcon/198.png", 198U, 0U}}, .variant_count = 1,
      .x = 1094, .y = 68, .w = 52, .h = 52 },

    //212
    // { .variants = {{"WarnIcon/212.png", 212U, 0U}}, .variant_count = 1,
    //   .x = 1138, .y = 68, .w = 52, .h = 52 },

    //209
    // { .variants = {{"WarnIcon/209.png", 209U, 0U}}, .variant_count = 1,
    //   .x = 1182, .y = 68, .w = 52, .h = 52 },

    /* 坡路自动驻车报警 (226,112) 64×64，码 207 */
    // { .variants = {{"WarnIcon/207.png", 207U, 0U}}, .variant_count = 1,
    //   .x = 1226, .y = 68, .w = 42, .h = 42 },

    /* ESC 故障 (180,162) 52×52，码 19 */
    { .variants = {{"WarnIcon/19.png", 19U, 0U}}, .variant_count = 1,
      .x = 195 + DIAL_INSET_X, .y = 512 + DIAL_DROP_Y, .w = 52, .h = 52 },

    /* ESC 关闭 (230,166) 52×52，码 20 */
    { .variants = {{"WarnIcon/ESCOFF.png", 20U, 0U}}, .variant_count = 1,
      .x = 247 + DIAL_INSET_X, .y = 512 + DIAL_DROP_Y, .w = 52, .h = 52 },

    /* LAS 车道偏离 (286,166) 52×52，码 49/52 黄、50 灰、51 绿 */
    // { .variants = {{"WarnIcon/LAS-y.png", 49U, 52U},
    //                {"WarnIcon/LAS-2.png", 50U, 0U},
    //                {"WarnIcon/LAS-1.png", 51U, 0U}},
    //   .variant_count = 3, .x = 742, .y = 171, .w = 42, .h = 42 },

    /* 变速箱温度高 (130,270) 64×64，码 8 */
    // { .variants = {{"WarnIcon/8.png", 8U, 0U}}, .variant_count = 1,
    //   .x = 786, .y = 171, .w = 42, .h = 42 },

    // { .variants = {{"WarnIcon/211.png", 211U, 0U}}, .variant_count = 1,
    //   .x = 830, .y = 171, .w = 42, .h = 42 },

    /* 智能模式 (136,340) 52×52，码 232 绿 / 233 黄 / 234 红 */
    // { .variants = {{"WarnIcon/smart_g.png", 232U, 0U},
    //                {"WarnIcon/smart_y.png", 233U, 0U},
    //                {"WarnIcon/smart_r.png", 234U, 0U}},
    //   .variant_count = 3, .x = 874, .y = 171, .w = 42, .h = 42 },

    /* EV 模式 (186,340) 52×52，码 235 */
    // { .variants = {{"WarnIcon/EV.png", 235U, 0U}}, .variant_count = 1,
    //   .x = 918, .y = 171, .w = 42, .h = 42 },

    /* AVH 自动车辆保持 (148,384) 64×64，码 220 */
    // { .variants = {{"WarnIcon/220.png", 220U, 0U}}, .variant_count = 1,
    //   .x = 962, .y = 171, .w = 42, .h = 42 },

    /* 外灯损坏 (188,428) 54×54，码 13 / 14 */
    // { .variants = {{"WarnIcon/outer_faulty.png", 13U, 0U},
    //                {"WarnIcon/14.png", 14U, 0U}},
    //   .variant_count = 2, .x = 1006, .y = 171, .w = 42, .h = 42 },

    // { .variants = {{"WarnIcon/64.png", 64U, 0U}},
    //   .variant_count = 1, .x = 1050, .y = 171, .w = 42, .h = 42 },

    // { .variants = {{"WarnIcon/44.png", 44U, 0U}},
    //   .variant_count = 1, .x = 1094, .y = 171, .w = 42, .h = 42 },

    /* EPS 助力转向（Item 40,480 内）52×52，码 6 */
    { .variants = {{"WarnIcon/eps_faulty.png", 6U, 0U}}, .variant_count = 1,
      .x = 403 + DIAL_INSET_X, .y = 512 + DIAL_DROP_Y, .w = 52, .h = 52 },

    /* ABS（Item 40,480 内 y=52）46×46，码 4 */
    { .variants = {{"WarnIcon/abs.png", 4U, 0U}}, .variant_count = 1,
      .x = 455 + DIAL_INSET_X, .y = 512 + DIAL_DROP_Y, .w = 52, .h = 52 },

    /* 雷达（Item 40,480 内 60,110）52×52，码 59 绿 / 129 黄 / 173 红 */
    // { .variants = {{"WarnIcon/P59_g.png", 59U, 0U},
    //                {"WarnIcon/P59_y.png", 129U, 0U},
    //                {"WarnIcon/P59_r.png", 173U, 0U}},
    //   .variant_count = 3, .x = 1226, .y = 171, .w = 42, .h = 42 },

    {.variants={{"WarnIcon/203.png",203U,0U}},.variant_count=1,
       .x = 424 + DIAL_INSET_X, .y = 214 + DIAL_DROP_Y, .w = 52, .h = 52},
};

/*
 * 右表盘灯群（ 中为 ForesterRotate1 的子项，表盘原点 1134,79）
 * 表项顺序与  声明顺序一致，保证重叠灯的 z 序相同。
 * 未接入的俩项：
 *   baoyang（保养， 码 290 超出 uint8_t 故障码范围）
 *   coolant（冷却液， 中码 232 同时绑定 coolant 与 smart，后定义者生效，实际由智能模式灯占用）
 */
static ui_lamp_group_t s_right_lamps;

static const ui_lamp_group_item_t s_right_lamp_items[] = {
    /* 机油液位低 (290,216) 64×64，码 206 */
    { .variants = {{"WarnIcon/oil_y.png", 206U, 0U}}, .variant_count = 1,
      .x = 1419 - DIAL_INSET_X, .y = 512 + DIAL_DROP_Y, .w = 42, .h = 42 },

    /* 机油压力 (356,216) 64×64，码 25 */
    { .variants = {{"WarnIcon/oil.png", 25U, 0U}}, .variant_count = 1,
      .x = 1471 - DIAL_INSET_X, .y = 512 + DIAL_DROP_Y, .w = 42, .h = 42 },

    /* READY 指示灯 (358,266) 64×64，码 139 绿 / 140 红 / 241 白 */
    // { .variants = {{"WarnIcon/READY_g.png", 139U, 0U},
    //                {"WarnIcon/READY_r.png", 140U, 0U},
    //                {"WarnIcon/acc_ready.png", 241U, 0U}},
    //   .variant_count = 3, .x = 786, .y = 214, .w = 42, .h = 42 },

      //后差速锁
    // { .variants = {{"WarnIcon/four_35.png", 35U, 0U}}, .variant_count = 1,
    //   .x = 830, .y = 214, .w = 42, .h = 42 },

    /* 全时四驱 AWD (428,216) 64×64，码 203 */
    // { .variants = {{"WarnIcon/203.png", 203U, 0U}}, .variant_count = 1,
    //   .x = 874, .y = 214, .w = 42, .h = 42 },

    /* 四驱故障 (286,180) 52×52，码 36； visible: SettingsMgr.show4h */
    // { .variants = {{"WarnIcon/4WD_l.png", 36U, 0U}}, .variant_count = 1,
    //   .gate = (uint8_t)UI_LAMP_GATE_SHOW_4H,
    //   .x = 918, .y = 214, .w = 42, .h = 42 },

    /* 四驱打开 (226,180) 52×52，码 33； visible: SettingsMgr.show4h */
    // { .variants = {{"WarnIcon/four_g.png", 33U, 0U}}, .variant_count = 1,
    //   .gate = (uint8_t)UI_LAMP_GATE_SHOW_4H,
    //   .x = 962, .y = 214, .w = 42, .h = 42 },

    /* hole 指示灯 (406,180) 52×52，码 238 */
    // { .variants = {{"WarnIcon/hole_w.png", 238U, 0U}}, .variant_count = 1,
    //   .x = 1006, .y = 214, .w = 42, .h = 42 },

    /* 行人接近警告 (434,333) 52×52，码 236 开启 / 237 关闭 */
    // { .variants = {{"WarnIcon/people_close_g.png", 236U, 0U},
    //                {"WarnIcon/people_close_r.png", 237U, 0U}},
    //   .variant_count = 2, .x = 1050, .y = 214, .w = 42, .h = 42 },

    /* 自动车辆保持工作 (434,273) 52×52，码 222 */
    // { .variants = {{"WarnIcon/222.png", 222U, 0U}}, .variant_count = 1,
    //   .x = 1094, .y = 214, .w = 42, .h = 42 },

    /* 主驾安全带 (280,442) 42×42，码 17 */
    { .variants = {{"WarnIcon/belt1.png", 17U, 0U}}, .variant_count = 1,
      .x = 1623 - DIAL_INSET_X, .y = 512 + DIAL_DROP_Y, .w = 42, .h = 42 },

    /* 副驾安全带 (325,442) 42×42，码 18 */
    { .variants = {{"WarnIcon/belt2.png", 18U, 0U}}, .variant_count = 1,
      .x = 1675 - DIAL_INSET_X, .y = 512 + DIAL_DROP_Y, .w = 42, .h = 42 },

    /* 安全气囊 (370,442) 42×42，码 3 */
    { .variants = {{"WarnIcon/airbag_faulty.png", 3U, 0U}}, .variant_count = 1,
      .x = 1727 - DIAL_INSET_X, .y = 512 + DIAL_DROP_Y, .w = 42, .h = 42 },
};

/*
 * 底部灯排。
 */
static ui_lamp_group_t s_bottom_lamps;

static const ui_lamp_group_item_t s_bottom_lamp_items[] = {
    /* 发动机故障 (0,0) 52×52，码 2 */
    { .variants = {{"WarnIcon/engine_faulty.png", 2U, 0U}}, .variant_count = 1,
      .x = 660, .y = 577, .w = 52, .h = 52 },

    /*
     * 自动启停警告 (64×64 容器内居中) 64×64，码 27。
     *  容器 visible: originalCarId!==NissanXTrail16 && enableAutoStop；
     * 码 27 特判为 300ms/3000ms 快慢闪（见 ui_lamp_group）。
     */
    { .variants = {{"WarnIcon/217.png", 27U, 0U}}, .variant_count = 1,
      .gate = UI_LAMP_GATE_AUTO_STOP,
      .x = 712, .y = 577, .w = 64, .h = 64 },

    /* 自动启停未检测到操作，与上一盏完全重叠，码 219（同受自动启停可见性门控） */
    { .variants = {{"WarnIcon/219.png", 219U, 0U}}, .variant_count = 1,
      .gate = UI_LAMP_GATE_AUTO_STOP,
      .x = 712, .y = 577, .w = 64, .h = 64 },

    /* 智能怠速不可用，与上一盏完全重叠，码 28（ icon28 在该容器内） */
    { .variants = {{"WarnIcon/219.png", 28U, 0U}}, .variant_count = 1,
      .gate = UI_LAMP_GATE_AUTO_STOP,
      .x = 712, .y = 577, .w = 64, .h = 64 },

    /* 智能怠速正在工作 (52×52) ，码 26 */
    { .variants = {{"WarnIcon/26.png", 26U, 0U}}, .variant_count = 1,
      .x = 776, .y = 577, .w = 52, .h = 52 },

    /*
     * 紧急制动 (828,630) 58×58： jinw/jiny，白图常显（受 emergencyBraking 门控），
     * 黄图在 showcar > 0 时覆盖白图。
     */
    { .variants = {{"WarnIcon/jin_w.png", 0U, 0U},
                   {"WarnIcon/jin_y.png", 0U, 0U}},
      .variant_count = 2, .gate = UI_LAMP_GATE_EMERGENCY_BRAKING,
      .x = 828, .y = 577, .w = 58, .h = 58 },

    /* 盲区检测 (886,630) 58×58： hidew/hidey（BSD），黄图在 showarea > 0 时显示 */
    { .variants = {{"WarnIcon/BSD_w.png", 0U, 0U},
                   {"WarnIcon/BSD_y.png", 0U, 0U}},
      .variant_count = 2, .gate = UI_LAMP_GATE_BLIND_SPOT,
      .x = 886, .y = 577, .w = 58, .h = 58 },

    /* 车道偏离开关 (944,630) 58×58： ldaw/lday（real_road），黄图在 carState > 1 时显示 */
    { .variants = {{"WarnIcon/real_road_w_n.png", 0U, 0U},
                   {"WarnIcon/real_road_y_n.png", 0U, 0U}},
      .variant_count = 2, .gate = UI_LAMP_GATE_LANE_DEPARTURE,
      .x = 944, .y = 577, .w = 58, .h = 58 },

    /* XMode (1002,630) 64×64： IconXMode，drive_mode 6/7/8 → xmode_w/snow/deepsnow */
    { .variants = {{"WarnIcon/xmode_w.png", 0U, 0U},
                   {"WarnIcon/snow.png", 0U, 0U},
                   {"WarnIcon/deepsnow.png", 0U, 0U}},
      .variant_count = 3, .gate = UI_LAMP_GATE_XMODE,
      .x = 1002, .y = 577, .w = 64, .h = 64 },

    /* 陡坡缓降 (58×58，行内垂直居中) ，码 30 / 94 */
    { .variants = {{"WarnIcon/steep_y.png", 30U, 94U}}, .variant_count = 1,
      .x = 1066, .y = 580, .w = 58, .h = 58 },
};
