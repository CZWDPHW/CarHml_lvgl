/* Manual fake-MCU inputs shared by the SDL simulator and board --demo. */
#include "demo_controls.h"

#include <time.h>
#include "carmw/car_protocol.h"
#include "ui/ui_app.h"
#include "ui/ui_boot.h"

static demo_send_frame_t send_frame;
static car_settings_t *demo_settings;
static lv_obj_t *feedback;

/* 每次点击仅提交该操作对应的帧 `__VA_ARGS__` 会被替换成调用时传入的所有字节 */
#define STATUS(cmd, ...) do { \
    const uint8_t payload[] = {__VA_ARGS__}; \
    send_frame(cmd, CAR_OP_STATUS, payload, sizeof(payload)); \
} while(0)

typedef enum {
    SPEED, RPM, STOP, GEAR, FUEL, COOLANT, UNITS, CLOCK, TEMP,
    DOOR_FL, DOOR_FR, DOOR_RL, DOOR_RR, TRUNK, HOOD,
    TIRE_FL, TIRE_FR, TIRE_RL, TIRE_RR,
    RADAR, CRUISE, DISTANCE, LANE, XMODE, CHASSIS,
    TURN_LEFT, TURN_RIGHT, HIGH_BEAM, LOW_BEAM, POSITION, FOG, LAMP, ALL_FAULTS,
    POPUP, WARN, TRIP, INSTANT, ECO, RADIO, MUSIC, PHONE, CONNECT,
    PREV, NEXT, SETTINGS, BACK, STYLE,ACCOFF,ACTION_COUNT
} action_t;

static const char *const titles[ACTION_COUNT] = {
    [SPEED]="Speed +10", [RPM]="RPM +50", [STOP]="Stop",
    [GEAR]="Gear", [FUEL]="Fuel", [COOLANT]="Coolant", [UNITS]="km / mi",
    [CLOCK]="Set clock", [TEMP]="Outside temp",
    [DOOR_FL]="Door FL", [DOOR_FR]="Door FR", [DOOR_RL]="Door RL", [DOOR_RR]="Door RR",
    [TRUNK]="Trunk", [HOOD]="Hood", [TIRE_FL]="Tire FL", [TIRE_FR]="Tire FR",
    [TIRE_RL]="Tire RL", [TIRE_RR]="Tire RR", [RADAR]="Radar",
    [CRUISE]="Cruise", [DISTANCE]="ACC gap", [LANE]="Lane", [XMODE]="XMode",
    [CHASSIS]="Chassis", [TURN_LEFT]="Turn L", [TURN_RIGHT]="Turn R",
    [HIGH_BEAM]="High beam", [LOW_BEAM]="Low beam", [POSITION]="Position",
    [FOG]="Fog", [LAMP]="Next lamp", [ALL_FAULTS]="All faults",
    [POPUP]="Popup", [WARN]="Warning",
    [TRIP]="Trip", [INSTANT]="Instant fuel", [ECO]="ECO", [RADIO]="Radio",
    [MUSIC]="Lyrics", [PHONE]="Call", [CONNECT]="CarPlay",
    [PREV]="Up / prev", [NEXT]="Down / next", [SETTINGS]="OK / setup",
    [BACK]="Back", [STYLE]="Style",[ACCOFF]="Acc off"
};

static uint16_t speed, rpm;
static uint8_t doors, turn_bits, tires[4] = {1, 1, 1, 1};
static uint8_t gear_index, distance, lane;
static bool cruise;
static const char gears[] = "DRNP";

static void send_motion(void)
{
    STATUS(0x04, speed >> 8, speed & 0xff, rpm >> 8, rpm & 0xff);
}

static void send_tires(void)
{
    static const uint16_t kpa[] = {0, 240, 180, 320, 120};
    uint8_t data[10] = {0};
    for(unsigned i = 0; i < 4; ++i) {
        uint16_t pressure = kpa[tires[i]];
        data[2*i] = (uint8_t)((tires[i] << 4) | (pressure >> 8));
        data[2*i+1] = (uint8_t)pressure;
    }
    send_frame(0x0A, CAR_OP_STATUS, data, sizeof(data));
}

static void send_clock(void)
{
    time_t now = time(NULL);
    const struct tm *t = localtime(&now);
    if(t) {
        STATUS(0x32, t->tm_year % 100, t->tm_mon + 1, t->tm_mday,
               t->tm_hour | 0x80, t->tm_min, t->tm_sec);
    }
}

static void run_action(action_t action)
{
    static unsigned clicks[ACTION_COUNT];
    /* Each counter belongs to one button. Toggles remain independent. */
    unsigned step = ++clicks[action];
    bool on = (step & 1U) != 0;
    lv_label_set_text(feedback, titles[action]);

    switch(action) {
    case SPEED:
        speed = speed >= 350 ? 0 : speed + 10;
        send_motion();
        break;
    case RPM:
        rpm = rpm >= 10000 ? 0 : rpm + 50;
        send_motion();
        break;
    case STOP:
        speed = rpm = 0;
        send_motion();
        break;
    case GEAR:
        gear_index = (gear_index + 1U) % 4U;
        STATUS(0x33, gear_index == 1 ? 5 : 1, gears[gear_index], 0, 0, 0);
        break;
    case FUEL:
        STATUS(0x06, on ? 0 : 2, on ? 50 : 8, on ? 8 : 78, on ? 2 : 1, 65, 0);
        break;
    case COOLANT:
        STATUS(0x15, on ? 96 : 60, on ? 165 : 138, on ? CAR_COOLANT_OVERHEAT : CAR_COOLANT_NORMAL);
        break;
    case UNITS: {
        const car_settings_values_t *v = &demo_settings->values;
        uint8_t mile = v->unit_mileage == CAR_UNIT_IMPERIAL ? CAR_UNIT_METRIC : CAR_UNIT_IMPERIAL;
        car_settings_set_unit(demo_settings, mile, v->unit_temperature, v->unit_fuel, v->unit_pressure);
        STATUS(0x39, mile == CAR_UNIT_IMPERIAL, 0, 0);
        break;
    }
    case CLOCK:
        send_clock();
        break;
    case TEMP:
        car_settings_set_out_temperature(demo_settings, true);
        STATUS(0x38, 60, 124, 40, on ? 0xC2 : 0xA8, 70, 138);
        break;
    case DOOR_FL: case DOOR_FR: case DOOR_RL: case DOOR_RR: case TRUNK: case HOOD:
        doors ^= (uint8_t)(1U << (action - DOOR_FL));
        STATUS(0x0B, doors);
        break;
    case TIRE_FL: case TIRE_FR: case TIRE_RL: case TIRE_RR: {
        unsigned i = action - TIRE_FL;
        tires[i] = tires[i] % 4U + 1U;
        send_tires();
        lv_label_set_text_fmt(feedback, "%s  %u", titles[action], (unsigned)tires[i]);
        break;
    }
    case RADAR: {
        uint8_t data[] = {0x94, 0x58, 0x16, 0x98, 0x94, 0x94, 0x58, 0x16, 0x98, 0x94, on};
        send_frame(0x22, CAR_OP_STATUS, data, sizeof(data));
        break;
    }
    case CRUISE: case DISTANCE:
        if(action == CRUISE) cruise = !cruise;
        else distance = (distance + 1U) % 5U;
        STATUS(0x13, 0, cruise, cruise ? 80 : 0, 0x48U | distance, 0);
        break;
    case LANE:
        lane = (lane + 1U) % 4U;
        STATUS(0x16, 0x0E, 0, lane != 0, 0, lane, lane == 2 ? 2 : 0, lane == 3);
        break;
    case XMODE:
        STATUS(0x19, step % 9);
        break;
    case CHASSIS:
        STATUS(0x26, on ? 0xC0 : 0, on ? 0x1F : 0);
        break;
    case TURN_LEFT: case TURN_RIGHT:
        turn_bits ^= action == TURN_LEFT ? 1U : 2U;
        STATUS(0x35, turn_bits);
        break;
    case HIGH_BEAM: case LOW_BEAM: case POSITION: {
        static const uint8_t codes[] = {9, 15, 12};
        STATUS(0x02, on, codes[action - HIGH_BEAM]);
        break;
    }
    case FOG:
        STATUS(0x02, on, 10, 11);
        break;
    case LAMP: {
        /* Dedicated light switches own their codes. A zero entry clears the last sample. */
        static const uint8_t codes[] = {
            0,16,229,22,31,99,239,240,241,5,23,46,24,210,216,228,107,108,207,19,20,
            49,52,50,51,8,204,232,233,234,235,220,13,14,6,4,59,129,173,35,212,70,209,
            153,186,198,206,25,139,140,203,36,33,238,236,237,222,17,18,3,2,26,27,219,28,30,94
        };
        static size_t index;
        if(codes[index]) STATUS(0x02, 0, codes[index]);
        index = (index + 1) % sizeof(codes);
        if(codes[index]) STATUS(0x02, codes[index] == 241 ? 2 : 1, codes[index]);
        lv_label_set_text_fmt(feedback, "Lamp  %u", (unsigned)codes[index]);
        break;
    }
    case ALL_FAULTS:
        /* A status byte without a code list applies to every 0x02 fault code. */
        STATUS(0x02, on ? CAR_WARN_ON : CAR_WARN_OFF);
        lv_label_set_text(feedback, on ? "All fault codes ON" : "All fault codes OFF");
        break;
    case POPUP: {
        static const uint8_t ids[] = {23, 35, 4};
        uint8_t id = ids[(step - 1U) % 3U];
        STATUS(0x03, 0, id, id, 3);
        break;
    }
    case WARN: {
        unsigned bit = (step - 1U) % 15U;
        uint16_t mask = (uint16_t)(1U << bit);
        STATUS(0x16, 0x40, mask & 255U, mask >> 8);
        lv_label_set_text_fmt(feedback, "Warning  %u", bit + 1);
        break;
    }
    case TRIP:
        STATUS(0x0C, 0, 85, 0, 62, 0, 0, 192, 0, 6, step);
        STATUS(0x0E, 0, 85, 0, 62, 0, 192, 0, step);
        break;
    case INSTANT: {
        static const uint16_t values[] = {85, 0x8050, 0x7FFF};
        uint16_t raw = values[(step - 1U) % 3U];
        STATUS(0x11, raw >> 8, raw & 255);
        break;
    }
    case ECO:
        STATUS(0x0F, on ? 0x10 : 0, on ? 128 : 0);
        break;
    case RADIO:
        ui_app_demo_media(0, "FM TP", "FM RADIO", "98.5");
        break;
    case MUSIC:
        ui_app_demo_media(4, "MEDIA", "Demo Song - Demo Artist", "Now playing: demo lyric line one, line two and line three.");
        break;
    case PHONE:
        ui_app_demo_media(2, "INCOMING CALL", "Demo Contact", "138 0000 0000");
        break;
    case CONNECT:
        ui_app_demo_connect(step % 4, "CarPlay", "DASH-BT");
        break;
    case PREV: case NEXT: case SETTINGS: case BACK: case STYLE: {
        static const uint8_t codes[] = {19, 20, 23, 13, 31};
        STATUS(0x20, codes[action - PREV], 1);
        break;
    }
    case ACCOFF:
        STATUS(0x34,0);
        ui_boot_set_acc(false);
        break;
    case ACTION_COUNT:
        break;
    }
}

static void action_clicked(lv_event_t *event)
{
    run_action((action_t)(uintptr_t)lv_event_get_user_data(event));
}

static void toggle_panel(lv_event_t *event)
{
    lv_obj_t *panel = lv_event_get_user_data(event);
    lv_obj_set_flag(panel, LV_OBJ_FLAG_HIDDEN, !lv_obj_has_flag(panel, LV_OBJ_FLAG_HIDDEN));
}

static lv_obj_t *add_button(lv_obj_t *parent, const char *title, lv_event_cb_t cb, void *data)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_size(button, 109, 38);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, title);
    lv_obj_center(label);
    return button;
}

void demo_controls_create(demo_send_frame_t send, car_settings_t *settings, bool settings_demo)
{
    send_frame = send;
    demo_settings = settings;
    send_motion();
    send_tires();
    STATUS(0x33, 1, gears[gear_index], 0, 0, 0);
    STATUS(0x39, settings->values.unit_mileage == CAR_UNIT_IMPERIAL, 0, 0);
    STATUS(0x06, 2, 8, 78, 1, 65, 0);
    STATUS(0x15, 60, 138, CAR_COOLANT_NORMAL);
    STATUS(0x38, 60, 124, 40, 0xA8, 70, 138);
    STATUS(0x16, 0x86, 0x41, 0);
    STATUS(0x16, 0x86, 0x42, 0);
    STATUS(0x16, 0x86, 0x43, 0);
    if(settings_demo) STATUS(0x05, 0, 0, 0, 0, 2);
    send_clock();

    lv_obj_t *layer = lv_layer_top();
    lv_obj_t *panel = lv_obj_create(layer);
    lv_obj_set_pos(panel, 8, 54);
    lv_obj_set_size(panel, 478, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(panel, 8, 0);
    lv_obj_set_style_pad_gap(panel, 5, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_ROW_WRAP);
    for(unsigned i = 0; i < ACTION_COUNT; ++i) {
        add_button(panel, titles[i], action_clicked, (void *)(uintptr_t)i);
    }
    feedback = lv_label_create(panel);
    lv_obj_set_width(feedback, LV_PCT(100));
    lv_label_set_text(feedback, "");
    lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(add_button(layer, "Demo", toggle_panel, panel), 8, 8);
}
