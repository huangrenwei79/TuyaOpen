/**
 * @file soil_sensor_task.c
 * @brief 周期采集 MST 土壤传感器：读 Modbus → 打日志(UART0/CH340) → 上报 DP
 */
#include "tal_api.h"
#include "tuya_iot.h"
#include "tuya_iot_dp.h"
#include "soil_modbus.h"
#include "soil_sensor_task.h"
#include "soil_ui.h"

/* 真实 DP（PID qwzgscyuonauskhh，2026-07-08 平台确认）：
 *  DP5   temp_current  value scale1(×10, ℃)     —— 传感器 temp_raw 就是 ×10，直接报
 *  DP101 soil_humidity value scale0(整数 %)      —— 传感器 moist_raw(×10) → /10 四舍五入
 *  DP102 soil_ec       value scale3(×1000, mS/cm)—— 传感器 ec_raw(×100) → ×10
 * MST 测不了、预留口子：ph(1) / illuminance(104) / bright_value(6) / battery(15) */
#define DPID_TEMP_CURRENT    5
#define DPID_SOIL_HUMIDITY   101
#define DPID_SOIL_EC         102
#define DPID_BATTERY         15    /* battery_percentage(整数 %)——产品 schema 用 15，非 104/105 */

#define POLL_PERIOD_MS   5000
#define MAX_RETRY        3

/* 低功耗:仅在读数变化(超死区)或心跳到期时上报，连续一致不上报，减少射频唤醒/上行流量 */
#define HEARTBEAT_POLLS  60        /* 60 × 5s = 5min：无变化也至少上报一次(保活 + 云端刷新，防判离线) */
#define DB_TEMP          2         /* 温度死区，×10 → 0.2℃ */
#define DB_HUMI          1         /* 湿度死区 1% */
#define DB_EC            20        /* EC 死区，上报值×1000 → 0.02 mS/cm */
#define DB_BAT           1         /* 电量死区 1% */
#define ABS_DIFF(a, b)   ((a) > (b) ? (a) - (b) : (b) - (a))

extern tuya_iot_client_t client;             /* 定义在 tuya_main.c */
extern volatile BOOL_T   g_soil_cloud_ready; /* 云端就绪后才上报 */

static THREAD_HANDLE s_soil_thrd = NULL;

/* 电量:本 demo USB 供电、无电池，返回占位 100%。
 * 真机电池版:在此用 tkl_adc 读 VBAT / 电量计芯片，换算成 0~100 返回。 */
static int soil_read_battery(void)
{
    return 100;  /* TODO 真机:读 ADC/电量计 */
}

static void soil_report(int temp_x10, int humi_pct, int ec_x1000, int bat_pct)
{
    dp_obj_t dps[4] = {0};
    int rt;

    if (!g_soil_cloud_ready) {   /* IoT 还没初始化完，别碰 client */
        return;
    }

    dps[0].id = DPID_TEMP_CURRENT;  dps[0].type = PROP_VALUE; dps[0].value.dp_value = temp_x10;   /* ×10 ℃ */
    dps[1].id = DPID_SOIL_HUMIDITY; dps[1].type = PROP_VALUE; dps[1].value.dp_value = humi_pct;   /* 整数 % */
    dps[2].id = DPID_SOIL_EC;       dps[2].type = PROP_VALUE; dps[2].value.dp_value = ec_x1000;   /* ×1000 mS/cm */
    dps[3].id = DPID_BATTERY;       dps[3].type = PROP_VALUE; dps[3].value.dp_value = bat_pct;    /* 整数 % */

    rt = tuya_iot_dp_obj_report(&client, NULL, dps, 4, 0);
    PR_DEBUG("soil dp report rt=%d (T=%d H=%d EC=%d BAT=%d)", rt, temp_x10, humi_pct, ec_x1000, bat_pct);
}

static void soil_thread(void *arg)
{
    OPERATE_RET ir;
    /* 变化上报状态(跨轮保持):last_* = 上次已上报值；reported = 是否报过；polls_since_report = 距上次上报的轮数 */
    BOOL_T reported = FALSE;
    int last_temp = 0, last_humi = 0, last_ec = 0, last_bat = 0;
    int polls_since_report = 0;
    int fail_streak = 0;   /* 连续读失败轮数;达阈值才提示检查接线 */
    (void)arg;
    PR_NOTICE("[soil] thread enter");
    ir = soil_modbus_init();
    PR_NOTICE("[soil] modbus_init rt=%d (UART1 9600 8N1, DIR=P22)", ir);

    for (;;) {
        soil_data_t d = {0};
        OPERATE_RET rt = OPRT_COM_ERROR;
        int i;
        for (i = 0; i < MAX_RETRY && rt != OPRT_OK; i++) {
            rt = soil_modbus_read(&d);
            if (rt != OPRT_OK) {
                tal_system_sleep(150); /* 帧间隔，别贴太紧 */
            }
        }
        if (rt == OPRT_OK) {
            int temp_x10 = d.temp_raw;
            int humi_pct = (d.moist_raw + 5) / 10;
            int ec_x1000 = (int)d.ec_raw * 10;
            int bat_pct  = soil_read_battery();
            int t_abs = (temp_x10 < 0) ? -temp_x10 : temp_x10;
            PR_NOTICE("SOIL  T=%s%d.%d C  H=%d %%  EC=%d.%02d mS/cm  BAT=%d%%",
                      (temp_x10 < 0) ? "-" : "", t_abs / 10, t_abs % 10,
                      humi_pct, d.ec_raw / 100, d.ec_raw % 100, bat_pct);
            /* 屏幕本地展示:不受上报节流影响，每轮都刷 */
            soil_ui_set_readings(d.temp_raw, humi_pct, (int)d.ec_raw, -1, TRUE);
            /* 设备本地自评估:按实测读数判定心情立绘 + 中文养护提示(不依赖云端) */
            soil_ui_auto_care(d.temp_raw, humi_pct, (int)d.ec_raw);
            fail_streak = 0;

            /* 低功耗:超死区(有变化)或心跳到期才上报，连续一致跳过 */
            BOOL_T changed = !reported
                || ABS_DIFF(temp_x10, last_temp) >= DB_TEMP
                || ABS_DIFF(humi_pct, last_humi) >= DB_HUMI
                || ABS_DIFF(ec_x1000, last_ec)   >= DB_EC
                || ABS_DIFF(bat_pct,  last_bat)  >= DB_BAT;
            if (changed || polls_since_report >= HEARTBEAT_POLLS) {
                soil_report(temp_x10, humi_pct, ec_x1000, bat_pct);
                last_temp = temp_x10; last_humi = humi_pct; last_ec = ec_x1000; last_bat = bat_pct;
                reported = TRUE;
                polls_since_report = 0;
                PR_NOTICE("  -> 上报 (%s)", changed ? "有变化" : "心跳");
            } else {
                polls_since_report++;
                PR_DEBUG("  -> 无变化，跳过上报 (%d/%d 到心跳)", polls_since_report, HEARTBEAT_POLLS);
            }
        } else {
            /* 读失败:保留屏幕上次读数,不上报云端;连失 3 轮(15s)才提示检查接线,防单次抖动闪屏 */
            PR_WARN("soil read fail (已重试 %d 次; 查 5V/DIR/AB/共地/波特率)", MAX_RETRY);
            if (++fail_streak == 3) {
                soil_ui_sensor_lost();
            }
        }
        tal_system_sleep(POLL_PERIOD_MS);
    }
}

OPERATE_RET soil_task_start(void)
{
    THREAD_CFG_T cfg = {0};
    cfg.stackDepth = 1024 * 4;
    cfg.priority   = THREAD_PRIO_2;
    cfg.thrdname   = "soil";
    OPERATE_RET rt = tal_thread_create_and_start(&s_soil_thrd, NULL, NULL, soil_thread, NULL, &cfg);
    PR_NOTICE("[soil] task_start rt=%d", rt);
    return rt;
}
