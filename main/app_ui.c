#include "app_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_ai_config.h"
#include "app_finder.h"
#include "app_network.h"
#include "box_bsp.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "iot_button.h"
#include "lvgl.h"
#include "ui_fonts.h"

static const char *TAG = "app_ui";

/* Palette approved in docs/ui-concept-v2/design-spec.md. */
#define C_BG          0x071321
#define C_PANEL       0x0F2134
#define C_PANEL2      0x142A40
#define C_BORDER      0x203D57
#define C_LINE        0x173149
#define C_TEXT        0xF3F8FF
#define C_MUTED       0x94AEC6
#define C_DIM         0x617D98
#define C_TEAL        0x43D9C4
#define C_GREEN       0x5AE5A5
#define C_BLUE        0x66BEFF
#define C_AMBER       0xFFC56B
#define C_RED         0xFF8590

/* Tints from the concept sheet (kept as solid LVGL colours, no shadows). */
#define C_GREEN_SOFT      0x143536
#define C_BLUE_SOFT       0x162E45
#define C_AMBER_SOFT      0x2F2F2D
#define C_RED_SOFT        0x2F2533
#define C_TEAL_SOFT       0x11333B
#define C_GREEN_CARD      0x1C4247
#define C_GREEN_CARD_EDGE 0x3F9881
#define C_AMBER_ICON      0x2E363B
#define C_AMBER_ICON_EDGE 0x908161
#define C_RED_ICON        0x333042
#define C_RED_ICON_EDGE   0x946275
#define C_SEARCH_EDGE     0x386A92

typedef enum {
    UI_STATE_IDLE = 0,
    UI_STATE_SEARCHING,
    UI_STATE_FOUND,
    UI_STATE_NOT_FOUND,
    UI_STATE_ERROR,
    UI_STATE_SETUP,
    UI_STATE_COUNT,
} ui_state_t;

static lv_display_t *s_display;
static lv_obj_t *s_states[UI_STATE_COUNT];
static ui_state_t s_state = UI_STATE_COUNT;
static bool s_ui_ready;

/* Shared/always-visible header. */
static lv_obj_t *s_header_pill;
static lv_obj_t *s_header_dot;
static lv_obj_t *s_header_status;

/* Idle */
static lv_obj_t *s_idle_ip;
static lv_obj_t *s_idle_inv_label;
static lv_obj_t *s_idle_ai_dot;
static lv_obj_t *s_idle_ai_label;

/* Searching */
static lv_obj_t *s_search_query;
static lv_obj_t *s_search_spinner;
static lv_obj_t *s_search_bar;

/* Found */
static lv_obj_t *s_found_candidates;
static lv_obj_t *s_found_model;
static lv_obj_t *s_found_name;
static lv_obj_t *s_found_slot;
static lv_obj_t *s_found_package;
static lv_obj_t *s_found_qty;
static lv_obj_t *s_found_min;
static lv_obj_t *s_found_led_dot;
static lv_obj_t *s_found_led;
static lv_obj_t *s_found_value;
static lv_obj_t *s_found_ip;
static lv_obj_t *s_found_latency;

/* Not found / error */
static lv_obj_t *s_notfound_query;
static lv_obj_t *s_error_ip;

/* Setup */
static lv_obj_t *s_setup_ssid;
static lv_obj_t *s_setup_url;
static lv_obj_t *s_setup_qr;

/* Network + state caches. */
static bool s_net_cached;
static bool s_net_config_ap;
static bool s_net_connected;
static char s_ip[16] = "--";
static char s_ap_ssid[33] = "";
static char s_portal_url[48] = "http://192.168.4.1";

static uint8_t s_bl_step;
static const uint8_t s_bl_levels[] = {60, 30, 100};
static uint32_t s_boot_clicks;
static uint32_t s_user_clicks;

static lv_obj_t *make_box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    return obj;
}

static void add_border(lv_obj_t *obj, uint32_t color, int width)
{
    lv_obj_set_style_border_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_border_width(obj, width, 0);
    lv_obj_set_style_border_opa(obj, LV_OPA_COVER, 0);
}

static lv_obj_t *make_label(lv_obj_t *parent, int x, int y, const char *text,
                            const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_pad_all(label, 0, 0);
    lv_obj_set_style_border_width(label, 0, 0);
    lv_label_set_text(label, text);
    lv_obj_set_clickable(label, false);
    return label;
}

static lv_obj_t *make_centered_label(lv_obj_t *parent, int x, int w, int y,
                                     const char *text, const lv_font_t *font,
                                     uint32_t color)
{
    lv_obj_t *label = make_label(parent, x, y, text, font, color);
    lv_obj_set_width(label, w);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    return label;
}

static void add_badge(lv_obj_t *parent, int x, int y, const char *text,
                      const lv_font_t *font, uint32_t color, uint32_t soft_color)
{
    lv_point_t size;
    lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int w = size.x + 28;
    lv_obj_t *box = make_box(parent, x, y, w, 22, soft_color);
    lv_obj_set_style_radius(box, LV_RADIUS_CIRCLE, 0);
    lv_obj_t *dot = make_box(box, 0, 0, 5, 5, color);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(dot, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_t *label = make_label(box, 0, 0, text, font, color);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 17, 0);
}

static void button_event_cb(void *handle, void *user_data)
{
    (void)handle;
    const box_button_id_t id = (box_button_id_t)(intptr_t)user_data;
    if (id == BOX_BUTTON_BOOT) {
        ++s_boot_clicks;
        s_bl_step = (s_bl_step + 1) % (sizeof(s_bl_levels) / sizeof(s_bl_levels[0]));
        const uint8_t level = s_bl_levels[s_bl_step];
        esp_err_t err = box_backlight_set(level);
        ESP_LOGI(TAG, "SW1 BOOT single-click count=%lu, backlight -> %u%% (%s)",
                 (unsigned long)s_boot_clicks, (unsigned)level, esp_err_to_name(err));
    } else if (id == BOX_BUTTON_USER) {
        ++s_user_clicks;
        ESP_LOGI(TAG, "SW3 USER single-click count=%lu", (unsigned long)s_user_clicks);
    }
}

static void boot_long_press_cb(void *handle, void *user_data)
{
    (void)handle;
    (void)user_data;
    ESP_LOGW(TAG, "SW1 long press: enter Wi-Fi provisioning mode (keep saved networks)");
    app_network_request_reprovision();
}

static void register_button_callbacks(void)
{
    button_handle_t boot = box_input_get_button(BOX_BUTTON_BOOT);
    button_handle_t user = box_input_get_button(BOX_BUTTON_USER);
    if (boot) {
        esp_err_t err = iot_button_register_cb(boot, BUTTON_SINGLE_CLICK, NULL, button_event_cb,
                                               (void *)(intptr_t)BOX_BUTTON_BOOT);
        if (err != ESP_OK) ESP_LOGW(TAG, "BOOT callback: %s", esp_err_to_name(err));
        err = iot_button_register_cb(boot, BUTTON_LONG_PRESS_START, NULL, boot_long_press_cb, NULL);
        if (err != ESP_OK) ESP_LOGW(TAG, "BOOT long-press callback: %s", esp_err_to_name(err));
    }
    if (user) {
        esp_err_t err = iot_button_register_cb(user, BUTTON_SINGLE_CLICK, NULL, button_event_cb,
                                               (void *)(intptr_t)BOX_BUTTON_USER);
        if (err != ESP_OK) ESP_LOGW(TAG, "USER callback: %s", esp_err_to_name(err));
    }
}

static lv_obj_t *make_state_container(void)
{
    lv_obj_t *obj = make_box(lv_screen_active(), 0, 0, 320, 240, C_BG);
    lv_obj_set_hidden(obj, true);
    return obj;
}

static void set_header_status(const char *text, uint32_t color, uint32_t soft)
{
    lv_label_set_text(s_header_status, text);
    lv_obj_set_style_text_color(s_header_status, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(s_header_pill, lv_color_hex(soft), 0);
    lv_obj_set_style_border_color(s_header_pill, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(s_header_dot, lv_color_hex(color), 0);
}

static void build_header(void)
{
    lv_obj_t *header = make_box(lv_screen_active(), 0, 0, 320, 34, C_BG);
    make_box(header, 0, 33, 320, 1, C_LINE);

    lv_obj_t *logo = make_box(header, 10, 7, 20, 20, C_TEAL);
    lv_obj_set_style_radius(logo, 5, 0);
    for (int i = 0; i < 4; ++i) {
        lv_obj_t *cell = make_box(logo, 4 + (i & 1) * 8, 4 + (i >> 1) * 8, 5, 5, C_BG);
        lv_obj_set_style_radius(cell, 1, 0);
    }
    lv_obj_t *title = make_label(header, 0, 0, "智能元器件收纳盒", &ui_font_b14, C_TEXT);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 38, 0);

    s_header_pill = make_box(header, 248, 7, 62, 20, 0x133235);
    lv_obj_set_style_radius(s_header_pill, LV_RADIUS_CIRCLE, 0);
    add_border(s_header_pill, C_GREEN, 1);
    s_header_dot = make_box(s_header_pill, 0, 0, 5, 5, C_GREEN);
    lv_obj_set_style_radius(s_header_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(s_header_dot, LV_ALIGN_LEFT_MID, 8, 0);
    s_header_status = make_label(s_header_pill, 0, 0, "离线", &ui_font_b12, C_RED);
    lv_obj_align(s_header_status, LV_ALIGN_LEFT_MID, 16, 0);
    set_header_status("离线", C_RED, C_RED_SOFT);
}

static void build_idle(void)
{
    lv_obj_t *s = s_states[UI_STATE_IDLE];
    add_badge(s, 12, 45, "已就绪", &ui_font_b12, C_GREEN, C_GREEN_SOFT);
    make_label(s, 12, 72, "等待找料", &ui_font_b30, C_TEXT);
    make_label(s, 13, 113, "打开手机页面，输入想找的元器件", &ui_font_12, C_MUTED);

    lv_obj_t *card = make_box(s, 12, 136, 296, 54, C_PANEL);
    lv_obj_set_style_radius(card, 12, 0);
    add_border(card, C_BORDER, 1);
    lv_obj_t *phone = make_box(card, 16, 14, 13, 21, C_PANEL);
    lv_obj_set_style_bg_opa(phone, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(phone, 3, 0);
    add_border(phone, C_TEAL, 1);
    make_box(phone, 4, 17, 5, 1, C_TEAL);
    make_label(card, 41, 8, "手机端控制台", &ui_font_12, C_MUTED);
    s_idle_ip = make_label(card, 41, 22, "192.168.110.99", &ui_font_b18, C_TEAL);

    lv_obj_t *inv_tile = make_box(s, 12, 198, 142, 27, C_PANEL2);
    lv_obj_set_style_radius(inv_tile, 9, 0);
    add_border(inv_tile, C_LINE, 1);
    lv_obj_t *inv_caption = make_label(inv_tile, 0, 0, "库存", &ui_font_12, C_MUTED);
    lv_obj_align(inv_caption, LV_ALIGN_LEFT_MID, 12, 0);
    s_idle_inv_label = make_label(inv_tile, 0, 0, "--", &ui_font_b14, C_TEXT);
    lv_obj_align(s_idle_inv_label, LV_ALIGN_LEFT_MID, 44, 0);

    lv_obj_t *ai_tile = make_box(s, 164, 198, 144, 27, C_PANEL2);
    lv_obj_set_style_radius(ai_tile, 9, 0);
    add_border(ai_tile, C_LINE, 1);
    s_idle_ai_dot = make_box(ai_tile, 12, 0, 5, 5, C_BLUE);
    lv_obj_set_style_radius(s_idle_ai_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(s_idle_ai_dot, LV_ALIGN_LEFT_MID, 12, 0);
    s_idle_ai_label = make_label(ai_tile, 0, 0, "AI 未配置", &ui_font_12, C_MUTED);
    lv_obj_align(s_idle_ai_label, LV_ALIGN_LEFT_MID, 22, 0);
}

static void bar_animation_cb(void *var, int32_t value)
{
    lv_bar_set_value((lv_obj_t *)var, value, LV_ANIM_OFF);
}

static void build_searching(void)
{
    lv_obj_t *s = s_states[UI_STATE_SEARCHING];
    add_badge(s, 12, 45, "正在找料", &ui_font_b12, C_BLUE, C_BLUE_SOFT);

    lv_obj_t *card = make_box(s, 12, 71, 296, 64, C_PANEL);
    lv_obj_set_style_radius(card, 12, 0);
    add_border(card, C_SEARCH_EDGE, 1);
    lv_obj_t *accent = make_box(card, 12, 12, 3, 37, C_BLUE);
    lv_obj_set_style_radius(accent, 2, 0);
    make_label(card, 23, 8, "你的问题", &ui_font_10, C_MUTED);
    s_search_query = make_label(card, 23, 22, "帮我找 STM32F103C8T6", &ui_font_common15, C_TEXT);
    lv_obj_set_width(s_search_query, 254);
    lv_obj_set_height(s_search_query, 38);
    lv_label_set_long_mode(s_search_query, LV_LABEL_LONG_MODE_WRAP);

    s_search_spinner = lv_spinner_create(s);
    lv_obj_set_pos(s_search_spinner, 14, 146);
    lv_obj_set_size(s_search_spinner, 22, 22);
    lv_spinner_set_anim_duration(s_search_spinner, 1000);
    lv_spinner_set_arc_sweep(s_search_spinner, 270);
    lv_obj_set_style_arc_width(s_search_spinner, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_search_spinner, lv_color_hex(0x1E4163), LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_search_spinner, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_search_spinner, lv_color_hex(C_BLUE), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_search_spinner, true, LV_PART_INDICATOR);

    make_label(s, 51, 143, "正在理解描述", &ui_font_b20, C_TEXT);
    make_label(s, 51, 171, "模型匹配物料 id，设备核对本地库存", &ui_font_12, C_MUTED);

    s_search_bar = lv_bar_create(s);
    lv_obj_set_pos(s_search_bar, 12, 199);
    lv_obj_set_size(s_search_bar, 296, 7);
    lv_bar_set_range(s_search_bar, 0, 100);
    lv_bar_set_value(s_search_bar, 18, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_search_bar, lv_color_hex(0x143149), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_search_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_search_bar, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_search_bar, lv_color_hex(C_BLUE), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_search_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_search_bar, 4, LV_PART_INDICATOR);
    lv_obj_set_style_pad_all(s_search_bar, 0, 0);
    lv_obj_set_style_border_width(s_search_bar, 0, 0);

    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, s_search_bar);
    lv_anim_set_exec_cb(&anim, bar_animation_cb);
    lv_anim_set_values(&anim, 18, 92);
    lv_anim_set_duration(&anim, 1200);
    lv_anim_set_reverse_duration(&anim, 1200);
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&anim);

    make_centered_label(s, 12, 296, 216, "通常需要 1–2 秒，请稍候", &ui_font_12, C_MUTED);
}

static void build_found(void)
{
    lv_obj_t *s = s_states[UI_STATE_FOUND];
    add_badge(s, 12, 43, "已找到最佳匹配", &ui_font_b12, C_GREEN, C_GREEN_SOFT);
    s_found_candidates = make_label(s, 0, 48, "1 个候选", &ui_font_12, C_MUTED);
    lv_obj_align(s_found_candidates, LV_ALIGN_TOP_RIGHT, -12, 48);

    s_found_model = make_label(s, 12, 72, "STM32F103C8T6", &ui_font_b24, C_TEXT);
    lv_obj_set_width(s_found_model, 296);
    lv_label_set_long_mode(s_found_model, LV_LABEL_LONG_MODE_DOTS);
    s_found_name = make_label(s, 13, 103, "STM32F103C8T6 Blue Pill", &ui_font_12, C_MUTED);
    lv_obj_set_width(s_found_name, 294);
    lv_label_set_long_mode(s_found_name, LV_LABEL_LONG_MODE_DOTS);

    lv_obj_t *slot_card = make_box(s, 12, 124, 99, 82, C_GREEN_CARD);
    lv_obj_set_style_radius(slot_card, 14, 0);
    add_border(slot_card, C_GREEN_CARD_EDGE, 1);
    make_label(slot_card, 13, 6, "格位", &ui_font_b12, C_GREEN);
    s_found_slot = make_label(slot_card, 11, 23, "A1", &ui_font_b42, 0xFFFFFF);
    lv_obj_set_width(s_found_slot, 78);
    lv_label_set_long_mode(s_found_slot, LV_LABEL_LONG_MODE_DOTS);

    make_label(s, 124, 123, "封装", &ui_font_10, C_MUTED);
    s_found_package = make_label(s, 124, 139, "LQFP-48", &ui_font_b18, C_TEXT);
    lv_obj_set_width(s_found_package, 112);
    lv_label_set_long_mode(s_found_package, LV_LABEL_LONG_MODE_DOTS);
    make_label(s, 244, 123, "库存", &ui_font_10, C_MUTED);
    s_found_qty = make_label(s, 238, 136, "5 件", &ui_font_b24, C_TEXT);
    lv_obj_set_width(s_found_qty, 72);
    lv_label_set_long_mode(s_found_qty, LV_LABEL_LONG_MODE_DOTS);
    s_found_min = make_label(s, 246, 163, "最低 2", &ui_font_10, C_MUTED);
    lv_obj_set_width(s_found_min, 64);
    lv_label_set_long_mode(s_found_min, LV_LABEL_LONG_MODE_DOTS);

    make_box(s, 124, 177, 184, 1, C_LINE);
    s_found_led_dot = make_box(s, 125, 188, 5, 5, C_GREEN);
    lv_obj_set_style_radius(s_found_led_dot, LV_RADIUS_CIRCLE, 0);
    s_found_led = make_label(s, 136, 183, "灯带定位  #0", &ui_font_b12, C_GREEN);
    s_found_value = make_label(s, 124, 198, "Cortex-M3 72MHz 64KB Flash", &ui_font_10, C_DIM);
    lv_obj_set_width(s_found_value, 184);
    lv_label_set_long_mode(s_found_value, LV_LABEL_LONG_MODE_DOTS);

    make_box(s, 12, 213, 296, 1, C_LINE);
    s_found_ip = make_label(s, 12, 217, "手机端  192.168.110.99", &ui_font_12, C_TEAL);
    lv_obj_set_width(s_found_ip, 214);
    lv_label_set_long_mode(s_found_ip, LV_LABEL_LONG_MODE_DOTS);
    s_found_latency = make_label(s, 0, 217, "AI 1.2s", &ui_font_10, C_MUTED);
    lv_obj_align(s_found_latency, LV_ALIGN_TOP_RIGHT, -12, 217);
}

static void build_not_found(void)
{
    lv_obj_t *s = s_states[UI_STATE_NOT_FOUND];
    add_badge(s, 12, 43, "没有匹配项", &ui_font_b12, C_AMBER, C_AMBER_SOFT);
    lv_obj_t *top_right = make_label(s, 0, 0, "本地库存", &ui_font_12, C_MUTED);
    lv_obj_align(top_right, LV_ALIGN_TOP_RIGHT, -12, 48);

    lv_obj_t *icon = make_box(s, 128, 67, 64, 58, C_AMBER_ICON);
    lv_obj_set_style_radius(icon, 15, 0);
    add_border(icon, C_AMBER_ICON_EDGE, 1);
    lv_obj_t *ring = make_box(s, 143, 76, 30, 30, C_AMBER_ICON);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
    add_border(ring, C_AMBER, 2);
    lv_obj_t *qmark = make_label(ring, 0, 0, "?", &ui_font_b24, C_AMBER);
    lv_obj_center(qmark);
    lv_obj_t *handle = lv_line_create(s);
    lv_obj_set_pos(handle, 166, 101);
    lv_obj_set_size(handle, 17, 17);
    static const lv_point_precise_t handle_points[] = {{0, 0}, {11, 11}};
    lv_line_set_points(handle, handle_points, 2);
    lv_obj_set_style_line_color(handle, lv_color_hex(C_AMBER), 0);
    lv_obj_set_style_line_width(handle, 3, 0);
    lv_obj_set_style_line_rounded(handle, true, 0);

    make_centered_label(s, 12, 296, 138, "没有找到匹配物料", &ui_font_b24, C_TEXT);
    s_notfound_query = make_centered_label(s, 12, 296, 168, "“找 TPS61088 升压芯片”",
                                           &ui_font_common15, C_AMBER);
    lv_label_set_long_mode(s_notfound_query, LV_LABEL_LONG_MODE_DOTS);
    make_centered_label(s, 12, 296, 196, "换个型号、封装或功能关键词再试试", &ui_font_12, C_MUTED);
    lv_obj_t *hint = make_box(s, 52, 217, 216, 20, C_AMBER_SOFT);
    lv_obj_set_style_radius(hint, LV_RADIUS_CIRCLE, 0);
    add_border(hint, C_AMBER_ICON_EDGE, 1);
    lv_obj_t *hint_text = make_label(hint, 0, 0, "可以到手机端补充库存", &ui_font_12, C_AMBER);
    lv_obj_center(hint_text);
}

static void build_error(void)
{
    lv_obj_t *s = s_states[UI_STATE_ERROR];
    add_badge(s, 12, 43, "AI 请求失败", &ui_font_b12, C_RED, C_RED_SOFT);
    lv_obj_t *top_right = make_label(s, 0, 0, "找料未完成", &ui_font_12, C_MUTED);
    lv_obj_align(top_right, LV_ALIGN_TOP_RIGHT, -12, 48);

    lv_obj_t *icon = make_box(s, 130, 65, 60, 60, C_RED_ICON);
    lv_obj_set_style_radius(icon, LV_RADIUS_CIRCLE, 0);
    add_border(icon, C_RED_ICON_EDGE, 1);
    lv_obj_t *bang = make_label(icon, 0, 0, "!", &ui_font_b42, C_RED);
    lv_obj_center(bang);

    make_centered_label(s, 12, 296, 140, "AI 找料暂时不可用", &ui_font_b24, C_TEXT);
    make_centered_label(s, 12, 296, 172, "请检查手机端的 API Key、模型名和网络", &ui_font_12, C_MUTED);
    make_centered_label(s, 12, 296, 191, "修正后再次发起找料", &ui_font_12, C_MUTED);
    lv_obj_t *link = make_box(s, 60, 214, 200, 22, 0x1B3750);
    lv_obj_set_style_radius(link, LV_RADIUS_CIRCLE, 0);
    add_border(link, C_SEARCH_EDGE, 1);
    s_error_ip = make_label(link, 0, 0, "手机端  192.168.110.99", &ui_font_b12, C_BLUE);
    lv_obj_center(s_error_ip);
}

static void build_setup(void)
{
    lv_obj_t *s = s_states[UI_STATE_SETUP];
    add_badge(s, 12, 43, "配网模式", &ui_font_b12, C_TEAL, C_TEAL_SOFT);
    make_label(s, 12, 73, "设备热点", &ui_font_12, C_MUTED);
    s_setup_ssid = make_label(s, 12, 89, "Box-2315", &ui_font_b24, C_TEAL);
    lv_obj_set_width(s_setup_ssid, 200);
    lv_label_set_long_mode(s_setup_ssid, LV_LABEL_LONG_MODE_DOTS);
    make_label(s, 12, 123, "用手机连接此 Wi-Fi", &ui_font_12, C_MUTED);
    make_box(s, 12, 142, 198, 1, C_LINE);
    make_label(s, 12, 149, "然后在浏览器打开", &ui_font_12, C_MUTED);
    s_setup_url = make_label(s, 12, 165, "192.168.4.1", &ui_font_b24, C_TEXT);
    lv_obj_set_width(s_setup_url, 198);
    lv_label_set_long_mode(s_setup_url, LV_LABEL_LONG_MODE_DOTS);

    lv_obj_t *qr_card = make_box(s, 221, 61, 87, 87, 0xFFFFFF);
    lv_obj_set_style_radius(qr_card, 10, 0);
    add_border(qr_card, 0xD9E8F3, 1);
    s_setup_qr = lv_qrcode_create(s);
    lv_obj_set_pos(s_setup_qr, 225, 65);
    lv_qrcode_set_size(s_setup_qr, 79);
    lv_qrcode_set_dark_color(s_setup_qr, lv_color_hex(0x000000));
    lv_qrcode_set_light_color(s_setup_qr, lv_color_hex(0xFFFFFF));
    lv_qrcode_set_quiet_zone(s_setup_qr, true);
    (void)lv_qrcode_update(s_setup_qr, "http://192.168.4.1", strlen("http://192.168.4.1"));

    lv_obj_t *hint = make_box(s, 12, 207, 296, 22, 0x103139);
    lv_obj_set_style_radius(hint, LV_RADIUS_CIRCLE, 0);
    add_border(hint, 0x206665, 1);
    lv_obj_t *hint_text = make_label(hint, 0, 0, "连接后自动打开配网页面", &ui_font_12, C_TEAL);
    lv_obj_center(hint_text);
}

static void show_state_locked(ui_state_t state)
{
    if (state >= UI_STATE_COUNT) return;
    if (s_state == state) return;
    if (s_state < UI_STATE_COUNT && s_states[s_state] != NULL) {
        lv_obj_set_hidden(s_states[s_state], true);
    }
    lv_obj_set_hidden(s_states[state], false);
    s_state = state;
}

static void update_ip_labels_locked(void)
{
    if (s_idle_ip) lv_label_set_text(s_idle_ip, s_ip);
    if (s_found_ip) {
        char text[40];
        snprintf(text, sizeof(text), "手机端  %s", s_ip);
        lv_label_set_text(s_found_ip, text);
    }
    if (s_error_ip) {
        char text[40];
        snprintf(text, sizeof(text), "手机端  %s", s_ip);
        lv_label_set_text(s_error_ip, text);
    }
}

static void truncate_utf8_copy(char *dst, size_t dst_size, const char *src, int max_codepoints)
{
    if (dst_size == 0) return;
    dst[0] = '\0';
    if (src == NULL) return;
    const unsigned char *p = (const unsigned char *)src;
    size_t used = 0;
    int count = 0;
    while (*p != '\0' && count < max_codepoints) {
        size_t n = 1;
        if ((*p & 0xF8) == 0xF0) n = 4;
        else if ((*p & 0xF0) == 0xE0) n = 3;
        else if ((*p & 0xE0) == 0xC0) n = 2;
        if (used + n + 4 > dst_size) break;
        for (size_t i = 0; i < n; ++i) {
            if (p[i] == '\0') { n = i; break; }
            dst[used++] = (char)p[i];
        }
        p += n;
        ++count;
    }
    if (*p != '\0' && used + 3 < dst_size) {
        memcpy(dst + used, "...", 3);
        used += 3;
    }
    dst[used] = '\0';
}

static void set_idle_ai_status_locked(bool configured)
{
    lv_label_set_text(s_idle_ai_label, configured ? "AI 模型已配置" : "AI 未配置");
    lv_obj_set_style_bg_color(s_idle_ai_dot,
                              lv_color_hex(configured ? C_BLUE : C_AMBER), 0);
}

void app_ui_refresh_summary(void)
{
    app_inventory_t *inv = calloc(1, sizeof(*inv));
    app_ai_config_t cfg;
    app_ai_config_load(&cfg);
    unsigned total_qty = 0;
    size_t kinds = 0;
    if (inv != NULL && app_inventory_load(inv) == ESP_OK) {
        kinds = inv->count;
        for (size_t i = 0; i < inv->count; ++i) total_qty += inv->items[i].quantity;
    }
    free(inv);
    if (!s_ui_ready || !lvgl_port_lock(200)) return;
    if (s_idle_inv_label != NULL) {
        lv_label_set_text_fmt(s_idle_inv_label, "%u 种 / %u 件", (unsigned)kinds, total_qty);
    }
    set_idle_ai_status_locked(cfg.api_key[0] != '\0');
    lvgl_port_unlock();
}

void app_ui_set_network_state(bool config_ap, bool connected, const char *ip,
                              const char *ap_ssid, const char *portal_url)
{
    const char *new_ip = (connected && ip != NULL && ip[0] != '\0') ? ip : "--";
    const char *new_ssid = ap_ssid ? ap_ssid : "";
    const char *new_url = (portal_url && portal_url[0] != '\0') ? portal_url : "http://192.168.4.1";
    if (s_net_cached && s_net_config_ap == config_ap && s_net_connected == connected &&
        strcmp(s_ip, new_ip) == 0 && strcmp(s_ap_ssid, new_ssid) == 0 &&
        strcmp(s_portal_url, new_url) == 0) return;
    s_net_cached = true;
    s_net_config_ap = config_ap;
    s_net_connected = connected;
    strlcpy(s_ip, new_ip, sizeof(s_ip));
    strlcpy(s_ap_ssid, new_ssid, sizeof(s_ap_ssid));
    strlcpy(s_portal_url, new_url, sizeof(s_portal_url));

    if (!s_ui_ready || !lvgl_port_lock(200)) return;
    update_ip_labels_locked();
    if (config_ap) {
        set_header_status("配网中", C_AMBER, 0x2C2E2C);
        if (s_setup_ssid != NULL) lv_label_set_text(s_setup_ssid, s_ap_ssid);
        const char *url_no_scheme = s_portal_url;
        if (strncmp(url_no_scheme, "http://", 7) == 0) url_no_scheme += 7;
        else if (strncmp(url_no_scheme, "https://", 8) == 0) url_no_scheme += 8;
        if (s_setup_url != NULL) lv_label_set_text(s_setup_url, url_no_scheme);
        if (s_setup_qr != NULL) {
            (void)lv_qrcode_update(s_setup_qr, s_portal_url, strlen(s_portal_url));
        }
        show_state_locked(UI_STATE_SETUP);
    } else {
        if (connected) set_header_status("在线", C_GREEN, 0x133235);
        else set_header_status("离线", C_RED, 0x2C2432);
        if (s_state == UI_STATE_SETUP) show_state_locked(UI_STATE_IDLE);
    }
    lvgl_port_unlock();
}

void app_ui_show_searching(const char *query)
{
    char short_query[128];
    truncate_utf8_copy(short_query, sizeof(short_query), query, 30);
    if (!s_ui_ready || !lvgl_port_lock(200)) return;
    lv_label_set_text(s_search_query, short_query);
    show_state_locked(UI_STATE_SEARCHING);
    lvgl_port_unlock();
}

static void set_found_led_text(bool has_led, int led_index)
{
    char text[40];
    if (has_led) snprintf(text, sizeof(text), "灯带定位  #%d", led_index);
    else strlcpy(text, "灯带未分配", sizeof(text));
    lv_label_set_text(s_found_led, text);
    lv_obj_set_style_text_color(s_found_led, lv_color_hex(has_led ? C_GREEN : C_DIM), 0);
    lv_obj_set_style_bg_color(s_found_led_dot,
                              lv_color_hex(has_led ? C_GREEN : C_DIM), 0);
}

void app_ui_show_found(const app_inventory_item_t *item, int match_count, int latency_ms)
{
    if (item == NULL) return;
    char cand[32];
    snprintf(cand, sizeof(cand), "%d 个候选", match_count);
    char qty[32];
    snprintf(qty, sizeof(qty), "%lu 件", (unsigned long)item->quantity);
    char minimum[32];
    snprintf(minimum, sizeof(minimum), "最低 %lu", (unsigned long)item->min_quantity);
    char latency[20];
    if (latency_ms < 0) {
        strlcpy(latency, "本地查找", sizeof(latency));
    } else {
        const int tenths = (latency_ms + 50) / 100;
        snprintf(latency, sizeof(latency), "AI %d.%ds", tenths / 10, tenths % 10);
    }
    if (!s_ui_ready || !lvgl_port_lock(200)) return;
    lv_label_set_text(s_found_candidates, cand);
    lv_label_set_text(s_found_model, item->model);
    lv_label_set_text(s_found_name, item->name);
    lv_label_set_text(s_found_slot, item->slot);
    lv_label_set_text(s_found_package, item->package[0] ? item->package : "-");
    lv_label_set_text(s_found_qty, qty);
    lv_point_t qty_size;
    lv_text_get_size(&qty_size, qty, &ui_font_b24, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (qty_size.x > 72) {
        lv_text_get_size(&qty_size, qty, &ui_font_b20, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        lv_obj_set_style_text_font(s_found_qty,
                                   qty_size.x > 72 ? &ui_font_b18 : &ui_font_b20, 0);
    } else {
        lv_obj_set_style_text_font(s_found_qty, &ui_font_b24, 0);
    }
    lv_label_set_text(s_found_min, minimum);
    set_found_led_text(item->led_index >= 0 && item->led_index < box_led_count(),
                       item->led_index);
    lv_label_set_text(s_found_value, item->value[0] ? item->value : "-");
    lv_label_set_text(s_found_latency, latency);
    update_ip_labels_locked();
    show_state_locked(UI_STATE_FOUND);
    lvgl_port_unlock();
}

void app_ui_show_not_found(const char *query)
{
    char quoted[APP_FIND_QUERY_MAX + 8];
    snprintf(quoted, sizeof(quoted), "“%s”", query ? query : "");
    if (!s_ui_ready || !lvgl_port_lock(200)) return;
    lv_label_set_text(s_notfound_query, quoted);
    show_state_locked(UI_STATE_NOT_FOUND);
    lvgl_port_unlock();
}

void app_ui_show_error(void)
{
    if (!s_ui_ready || !lvgl_port_lock(200)) return;
    update_ip_labels_locked();
    show_state_locked(UI_STATE_ERROR);
    lvgl_port_unlock();
}

void app_ui_show_idle(void)
{
    if (!s_ui_ready || !lvgl_port_lock(200)) return;
    show_state_locked(UI_STATE_IDLE);
    lvgl_port_unlock();
}

static void put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

esp_err_t app_ui_capture_bmp(uint8_t **bitmap, size_t *bitmap_len)
{
    if (bitmap == NULL || bitmap_len == NULL) return ESP_ERR_INVALID_ARG;
    *bitmap = NULL;
    *bitmap_len = 0;
    if (!s_ui_ready || !lvgl_port_lock(1000)) {
        ESP_LOGE(TAG, "snapshot: ui_ready=%d, could not lock LVGL", s_ui_ready);
        return ESP_ERR_TIMEOUT;
    }
    lv_obj_t *root = lv_screen_active();
    const uint32_t snap_w = (uint32_t)lv_obj_get_width(root);
    const uint32_t snap_h = (uint32_t)lv_obj_get_height(root);
    const size_t snap_bytes = (size_t)snap_w * snap_h * 2;
    /* LVGL's default draw-buf allocator has a 64 KiB heap and cannot hold a
     * full frame. Use PSRAM explicitly and bind it to an lv_draw_buf_t. */
    uint8_t *psram = heap_caps_aligned_alloc(64, snap_bytes,
                                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (psram == NULL) {
        ESP_LOGE(TAG, "snapshot: could not allocate %u PSRAM bytes", (unsigned)snap_bytes);
        lvgl_port_unlock();
        return ESP_ERR_NO_MEM;
    }
    lv_draw_buf_t snap_buf;
    if (lv_draw_buf_init(&snap_buf, snap_w, snap_h, LV_COLOR_FORMAT_RGB565, 0,
                         psram, (uint32_t)snap_bytes) != LV_RESULT_OK) {
        ESP_LOGE(TAG, "snapshot: lv_draw_buf_init failed");
        heap_caps_free(psram);
        lvgl_port_unlock();
        return ESP_FAIL;
    }
    lv_draw_buf_t *snap = &snap_buf;
    lv_result_t result = lv_snapshot_take_to_draw_buf(root, LV_COLOR_FORMAT_RGB565, snap);
    if (result != LV_RESULT_OK) {
        ESP_LOGE(TAG, "snapshot: render failed (%d)", (int)result);
        heap_caps_free(psram);
        lvgl_port_unlock();
        return ESP_FAIL;
    }
    const uint32_t w = snap->header.w;
    const uint32_t h = snap->header.h;
    const uint32_t stride = snap->header.stride;
    const uint32_t row_bytes = (w * 3 + 3) & ~3U;
    const size_t total = 54u + (size_t)row_bytes * h;
    uint8_t *bmp = malloc(total);
    if (bmp == NULL) {
        ESP_LOGE(TAG, "snapshot: BMP malloc %u failed", (unsigned)total);
        heap_caps_free(psram);
        lvgl_port_unlock();
        return ESP_ERR_NO_MEM;
    }
    memset(bmp, 0, 54);
    bmp[0] = 'B';
    bmp[1] = 'M';
    put_le32(bmp + 2, (uint32_t)total);
    put_le32(bmp + 10, 54);
    put_le32(bmp + 14, 40);
    put_le32(bmp + 18, w);
    put_le32(bmp + 22, h);
    put_le16(bmp + 26, 1);
    put_le16(bmp + 28, 24);
    put_le32(bmp + 34, row_bytes * h);
    for (uint32_t y = 0; y < h; ++y) {
        const uint16_t *src = (const uint16_t *)(snap->data + (h - 1 - y) * stride);
        uint8_t *dst = bmp + 54 + y * row_bytes;
        for (uint32_t x = 0; x < w; ++x) {
            const uint16_t p = src[x];
            const uint16_t r5 = (p >> 11) & 0x1F;
            const uint16_t g6 = (p >> 5) & 0x3F;
            const uint16_t b5 = p & 0x1F;
            dst[x * 3 + 0] = (uint8_t)((b5 * 255 + 15) / 31);
            dst[x * 3 + 1] = (uint8_t)((g6 * 255 + 31) / 63);
            dst[x * 3 + 2] = (uint8_t)((r5 * 255 + 15) / 31);
        }
    }
    heap_caps_free(psram);
    lvgl_port_unlock();
    *bitmap = bmp;
    *bitmap_len = total;
    return ESP_OK;
}

esp_err_t app_ui_start(bool led_ok, bool input_ok)
{
    lvgl_port_cfg_t port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    port_cfg.task_stack = 8192;
    port_cfg.task_priority = 5;
    ESP_RETURN_ON_FALSE(lvgl_port_init(&port_cfg) == ESP_OK, ESP_FAIL, TAG, "lvgl_port_init");

    const lvgl_port_display_cfg_t display_cfg = {
        .io_handle = box_display_io(),
        .panel_handle = box_display_panel(),
        .buffer_size = BOX_LCD_H_RES * 40,
        .double_buffer = true,
        .hres = BOX_LCD_H_RES,
        .vres = BOX_LCD_V_RES,
        .monochrome = false,
        .rotation = {
            .swap_xy = true,
            .mirror_x = true,
            .mirror_y = false,
        },
        .color_format = LV_COLOR_FORMAT_RGB565,
        .flags = {
            .buff_dma = true,
            .swap_bytes = true,
        },
    };
    s_display = lvgl_port_add_disp(&display_cfg);
    ESP_RETURN_ON_FALSE(s_display != NULL, ESP_FAIL, TAG, "lvgl_port_add_disp");

    if (!lvgl_port_lock(1000)) return ESP_ERR_TIMEOUT;
    lv_obj_t *root = lv_screen_active();
    lv_obj_set_style_bg_color(root, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    for (int i = 0; i < UI_STATE_COUNT; ++i) s_states[i] = make_state_container();
    build_idle();
    build_searching();
    build_found();
    build_not_found();
    build_error();
    build_setup();
    build_header();
    show_state_locked(UI_STATE_IDLE);
    if (!led_ok || !input_ok) {
        ESP_LOGW(TAG, "driver warning: LED RMT=%s input=%s", led_ok ? "OK" : "FAIL",
                 input_ok ? "OK" : "FAIL");
    }
    lvgl_port_unlock();

    if (input_ok) register_button_callbacks();
    s_ui_ready = true;
    app_ui_refresh_summary();
    return ESP_OK;
}
