/**
 * @file yaya_assets.h
 * @brief 芽芽真实立绘资源(源自小程序面板 src/assets/moods,即梦帧图,抠透明)
 *
 * 6 张 mood 立绘,与云端 DP120 pet_mood 枚举一一对应:
 *   happy / thirsty / cold / dark / sick / sleep
 * 格式 LV_COLOR_FORMAT_RGB565A8(带 8bit alpha),尺寸 124x185,由 LVGLImage.py 生成。
 * 生成来源与流程见本仓 README 与 scratchpad 记录;勿手改 *_map 数组。
 */
#ifndef __YAYA_ASSETS_H__
#define __YAYA_ASSETS_H__

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 6 态芽芽立绘(79x118, RGB565A8) */
extern const lv_image_dsc_t yaya_happy;
extern const lv_image_dsc_t yaya_thirsty;
extern const lv_image_dsc_t yaya_cold;
extern const lv_image_dsc_t yaya_dark;
extern const lv_image_dsc_t yaya_sick;
extern const lv_image_dsc_t yaya_sleep;

/* 场景背景(240x240, RGB565, 源自面板 scenes.ts sill 蓝天窗台;压暗交给磨砂卡) */
extern const lv_image_dsc_t scene_sill;

/* 中文养护提示子集字体(STHeiti 18px, 覆盖面板养护词汇 + ASCII) */
extern const lv_font_t font_tip_cjk;

#ifdef __cplusplus
}
#endif

#endif /* __YAYA_ASSETS_H__ */
