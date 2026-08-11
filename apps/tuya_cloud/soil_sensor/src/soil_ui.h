/**
 * @file soil_ui.h
 * @brief 植物宠物屏幕界面（ST7789 240x240 + LVGL v9）
 *
 * 屏幕展示：宠物脸(按 pet_mood 变表情) + 传感器读数 + 成长进度 + 养护提示。
 * 数据来源：读数=本地传感器(soil_ui_set_readings)；心情/成长/提示=云端下发 DP。
 */
#ifndef __SOIL_UI_H__
#define __SOIL_UI_H__

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** 初始化：注册板级(含ST7789) + LVGL + 建屏 + 起 LVGL 任务 */
OPERATE_RET soil_ui_init(void);

/** 刷新传感器读数（温度×10、含水率整数%、EC×100、光照lux；sensor_ok=FALSE 时显示占位） */
void soil_ui_set_readings(int temp_x10, int moist_pct, int ec_x100, int light_lux, BOOL_T sensor_ok);

/** 云端下发 pet_mood: happy/thirsty/cold/dark/sick/sleep */
void soil_ui_set_mood(const char *mood);

/** 云端下发 growth_stage(seed/sprout/growing/mature/flowering) + 成长百分比(0-100) */
void soil_ui_set_growth(const char *stage, int level_pct);

/** 云端下发养护提示文字 */
void soil_ui_set_tip(const char *tip);

/** 设备本地自评估:按实测读数判定 pet_mood + 中文养护提示并刷屏(不依赖云端下发) */
void soil_ui_auto_care(int temp_x10, int moist_pct, int ec_x100);

/** 传感器读取失败时的屏幕提示(蔫脸 + 检查接线) */
void soil_ui_sensor_lost(void);

#ifdef __cplusplus
}
#endif

#endif /* __SOIL_UI_H__ */
