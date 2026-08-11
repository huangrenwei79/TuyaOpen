/**
 * @file soil_sensor_task.h
 * @brief 土壤传感器周期采集任务（读 Modbus → 日志 → 上报 DP）
 */
#ifndef __SOIL_SENSOR_TASK_H__
#define __SOIL_SENSOR_TASK_H__

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** 启动采集线程：周期轮询 MST 传感器并上报 */
OPERATE_RET soil_task_start(void);

#ifdef __cplusplus
}
#endif

#endif /* __SOIL_SENSOR_TASK_H__ */
