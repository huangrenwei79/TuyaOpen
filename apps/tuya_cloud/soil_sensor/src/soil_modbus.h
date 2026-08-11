/**
 * @file soil_modbus.h
 * @brief MST 土壤三合一传感器 RS485/Modbus-RTU 驱动（T5 UART1 + DIR=P22）
 */
#ifndef __SOIL_MODBUS_H__
#define __SOIL_MODBUS_H__

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int16_t  temp_raw;   // 温度：有符号，×10（例 235 = 23.5℃，-101 = -10.1℃）
    uint16_t moist_raw;  // 土壤水分：×10（例 155 = 15.5%）
    uint16_t ec_raw;     // 电导率：×100，单位 0.01mS/cm（例 100 = 1.00mS/cm）
    BOOL_T   valid;
} soil_data_t;

/** 初始化 UART1(9600 8N1) + DIR 引脚(P22 推挽输出，默认接收) */
OPERATE_RET soil_modbus_init(void);

/** 发一次 Modbus 轮询帧(01 03 00 0B 00 03 74 09)，收 11 字节并解析 */
OPERATE_RET soil_modbus_read(soil_data_t *out);

/** 运行时切换波特率(deinit+init)，用于自动扫频定位传感器实际波特率 */
OPERATE_RET soil_modbus_set_baud(int baud);
int         soil_modbus_get_baud(void);

#ifdef __cplusplus
}
#endif

#endif /* __SOIL_MODBUS_H__ */
