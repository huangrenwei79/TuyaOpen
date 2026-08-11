/**
 * @file soil_ui.c
 * @brief 植物宠物界面（ST7789 240x240 + LVGL v9）
 *
 * 布局(B 方向·形象上移)：
 *   全屏场景背景(sill 蓝天窗台) → 芽芽真实立绘悬浮在上半区(呼吸+漂浮,按 pet_mood 切帧)
 *   底部磨砂卡专放读数:3 tile(TEMP/SOIL/EC,金线分隔) + 一行「mood 圆点 + 中文养护提示」。
 *   无顶栏、无等级。心情由本地自评估(soil_ui_auto_care)驱动,圆点颜色随 mood 变。
 */
#include <string.h>
#include "tal_api.h"
#include "board_com_api.h"
#include "lvgl.h"
#include "lv_vendor.h"
#include "soil_ui.h"
#include "assets/yaya_assets.h"

#ifndef DISPLAY_NAME
#define DISPLAY_NAME "display"
#endif

#define FONT_VAL (&lv_font_montserrat_16)
#define FONT_KEY (&lv_font_montserrat_14)
#define FONT_TIP (&font_tip_cjk)

/* 配色主题:清透白霜 Frost(sill 蓝天窗台 + 白玻璃浅卡 + 绿线 + 墨绿字) */
#define C_WHITE lv_color_hex(0x1a2620)   /* 读数值(墨绿) */
#define C_MUTE  lv_color_hex(0x5a7065)   /* 单位/标签 */
#define C_GOLD  lv_color_hex(0x7ce38b)   /* 分隔线(绿) */
#define C_TIP   lv_color_hex(0x2f6b52)   /* 养护提示(深绿) */
#define C_PANEL lv_color_hex(0xdbe6df)   /* 磨砂卡底(淡青灰,不太白) */
#define PANEL_OPA 226                    /* 浅卡半透明(偏实,不太透) */

/* 精灵尺寸 + 站位(悬浮上半区,脚落 y≈146) */
#define PET_W 87
#define PET_H 130
#define PET_Y 16

static lv_obj_t *s_pet, *s_dot, *s_t1, *s_t2, *s_t3, *s_tip;

static const lv_image_dsc_t *mood_img(const char *m)
{
    if (m == NULL) return &yaya_happy;
    if (!strcmp(m, "thirsty")) return &yaya_thirsty;
    if (!strcmp(m, "cold"))    return &yaya_cold;
    if (!strcmp(m, "dark"))    return &yaya_dark;
    if (!strcmp(m, "sick"))    return &yaya_sick;
    if (!strcmp(m, "sleep"))   return &yaya_sleep;
    return &yaya_happy;
}

/* mood 圆点色调 */
static lv_color_t mood_color(const char *m)
{
    if (m && !strcmp(m, "thirsty")) return lv_color_hex(0xe39a64);
    if (m && !strcmp(m, "cold"))    return lv_color_hex(0x9ec3ff);
    if (m && !strcmp(m, "dark"))    return lv_color_hex(0x8caa96);
    if (m && !strcmp(m, "sick"))    return lv_color_hex(0xc9d98a);
    if (m && !strcmp(m, "sleep"))   return lv_color_hex(0x9db0e0);
    return lv_color_hex(0x7ce38b); /* happy */
}

/* 读数 tile：value(上,白) + key(下,灰)，返回 value 标签用于刷新 */
static lv_obj_t *mk_tile(lv_obj_t *par, lv_coord_t cx, const char *val, const char *key)
{
    lv_obj_t *v = lv_label_create(par);
    lv_obj_set_style_text_font(v, FONT_VAL, 0);
    lv_obj_set_style_text_color(v, C_WHITE, 0);
    lv_label_set_text(v, val);
    lv_obj_align(v, LV_ALIGN_TOP_MID, cx, 170);
    lv_obj_t *k = lv_label_create(par);
    lv_obj_set_style_text_font(k, FONT_KEY, 0);
    lv_obj_set_style_text_color(k, C_MUTE, 0);
    lv_label_set_text(k, key);
    lv_obj_align(k, LV_ALIGN_TOP_MID, cx, 194);
    return v;
}

static void mk_divider(lv_obj_t *par, lv_coord_t x)
{
    lv_obj_t *o = lv_obj_create(par);
    lv_obj_set_size(o, 1, 32);
    lv_obj_set_style_bg_color(o, C_GOLD, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_60, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_radius(o, 0, 0);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_OFF);
    lv_obj_align(o, LV_ALIGN_TOP_LEFT, x, 172);
}

static void anim_float_cb(void *obj, int32_t v) { lv_obj_set_style_translate_y(obj, v, 0); }
static void anim_breath_cb(void *obj, int32_t v) { lv_image_set_scale(obj, v); }

static void start_anim(lv_obj_t *obj, lv_anim_exec_xcb_t cb, int32_t a, int32_t b, uint32_t ms)
{
    static lv_anim_t an[2]; static int idx = 0;
    lv_anim_t *p = &an[idx++ & 1];
    lv_anim_init(p);
    lv_anim_set_var(p, obj);
    lv_anim_set_exec_cb(p, cb);
    lv_anim_set_values(p, a, b);
    lv_anim_set_time(p, ms);
    lv_anim_set_playback_time(p, ms);
    lv_anim_set_repeat_count(p, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(p, lv_anim_path_ease_in_out);
    lv_anim_start(p);
}

static void build_screen(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(scr, LV_SCROLLBAR_MODE_OFF);

    /* 场景背景铺满(sill 蓝天窗台) */
    lv_obj_t *bg = lv_image_create(scr);
    lv_image_set_src(bg, &scene_sill);
    lv_obj_align(bg, LV_ALIGN_TOP_LEFT, 0, 0);

    /* 芽芽立绘：悬浮上半区 */
    s_pet = lv_image_create(scr);
    lv_image_set_src(s_pet, &yaya_happy);
    lv_image_set_pivot(s_pet, PET_W / 2, PET_H / 2);
    lv_obj_align(s_pet, LV_ALIGN_TOP_MID, 0, PET_Y);

    /* 底部磨砂卡(上圆角;高出屏,下圆角落屏外) */
    lv_obj_t *panel = lv_obj_create(scr);
    lv_obj_set_size(panel, 240, 100);
    lv_obj_align(panel, LV_ALIGN_TOP_LEFT, 0, 158);
    lv_obj_set_style_bg_color(panel, C_PANEL, 0);
    lv_obj_set_style_bg_opa(panel, PANEL_OPA, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_radius(panel, 18, 0);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_OFF);

    /* 底部 3 读数 tile + 金线分隔 */
    s_t1 = mk_tile(scr, -80, "--C", "TEMP");
    s_t2 = mk_tile(scr, 0,   "--%", "SOIL");
    s_t3 = mk_tile(scr, 80,  "--",  "EC mS");
    mk_divider(scr, 80);
    mk_divider(scr, 160);

    /* mood 圆点 + 中文提示(flex 行,整体居中) */
    lv_obj_t *row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 214);
    s_dot = lv_obj_create(row);
    lv_obj_set_size(s_dot, 8, 8);
    lv_obj_set_style_radius(s_dot, 4, 0);
    lv_obj_set_style_border_width(s_dot, 0, 0);
    lv_obj_set_style_bg_color(s_dot, mood_color("happy"), 0);
    s_tip = lv_label_create(row);
    lv_obj_set_style_text_font(s_tip, FONT_TIP, 0);
    lv_obj_set_style_text_color(s_tip, C_TIP, 0);
    lv_label_set_text(s_tip, "土壤读取中…");

    start_anim(s_pet, anim_float_cb, 0, 5, 1500);
    start_anim(s_pet, anim_breath_cb, 256, 264, 2200);
}

OPERATE_RET soil_ui_init(void)
{
    if (OPRT_OK != board_register_hardware()) {
        PR_ERR("board_register_hardware failed");
    }
    lv_vendor_init(DISPLAY_NAME);
    build_screen();
    lv_vendor_start(5, 1024 * 8);
    PR_NOTICE("soil UI ready (240x240, yaya float + garden + readings card)");
    return OPRT_OK;
}
void soil_ui_set_readings(int temp_x10, int moist_pct, int ec_x100, int light_lux, BOOL_T sensor_ok)
{
    int ta = (temp_x10 < 0) ? -temp_x10 : temp_x10;
    (void)light_lux; (void)sensor_ok;
    lv_vendor_disp_lock();
    lv_label_set_text_fmt(s_t1, "%s%d.%dC", (temp_x10 < 0) ? "-" : "", ta / 10, ta % 10);
    lv_label_set_text_fmt(s_t2, "%d%%", moist_pct);
    lv_label_set_text_fmt(s_t3, "%d.%02d", ec_x100 / 100, ec_x100 % 100);
    lv_vendor_disp_unlock();
}

void soil_ui_set_mood(const char *mood)
{
    if (mood == NULL) return;
    lv_vendor_disp_lock();
    lv_image_set_src(s_pet, mood_img(mood));
    lv_obj_set_style_bg_color(s_dot, mood_color(mood), 0);
    lv_vendor_disp_unlock();
}

/* 等级已从界面移除:保留空实现,兼容云端 DP150 下发不报错 */
void soil_ui_set_growth(const char *stage, int level_pct)
{
    (void)stage; (void)level_pct;
}

void soil_ui_set_tip(const char *tip)
{
    if (tip == NULL) return;
    lv_vendor_disp_lock();
    lv_label_set_text(s_tip, tip);
    lv_vendor_disp_unlock();
}

/* 本地自评估阈值(demo 友好):湿度%、温度×10℃、EC×100(mS/cm) */
void soil_ui_auto_care(int temp_x10, int moist_pct, int ec_x100)
{
    const char *mood, *tip;
    if (moist_pct < 25)      { mood = "thirsty"; tip = "土壤有点干，该浇水啦"; }
    else if (moist_pct > 80) { mood = "sick";    tip = "水有点多，让土透透气"; }
    else if (temp_x10 < 120) { mood = "cold";    tip = "有点冷，挪到暖和的地方吧"; }
    else if (temp_x10 > 330) { mood = "thirsty"; tip = "太热啦，帮我遮点阴凉"; }
    else if (ec_x100 > 300)  { mood = "sick";    tip = "养分偏高，先停肥浇清水"; }
    else if (ec_x100 < 20)   { mood = "happy";   tip = "养分偏低，可以施点薄肥"; }
    else                     { mood = "happy";   tip = "土壤湿润，我状态好好的"; }
    lv_vendor_disp_lock();
    lv_image_set_src(s_pet, mood_img(mood));
    lv_obj_set_style_bg_color(s_dot, mood_color(mood), 0);
    lv_label_set_text(s_tip, tip);
    lv_vendor_disp_unlock();
}

void soil_ui_sensor_lost(void)
{
    lv_vendor_disp_lock();
    lv_image_set_src(s_pet, &yaya_sick);
    lv_obj_set_style_bg_color(s_dot, mood_color("sick"), 0);
    lv_label_set_text(s_tip, "传感器没连上，检查下接线");
    lv_vendor_disp_unlock();
}
