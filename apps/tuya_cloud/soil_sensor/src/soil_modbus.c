/**
 * @file soil_modbus.c
 * @brief MST 土壤三合一传感器 RS485/Modbus-RTU 驱动
 *
 * 硬件：野火 TTL→RS485(SIT3088E)。T5 侧走 UART1(GPIO0/1，排针 TX1/RX1)，
 *       DIR 用 P22(GPIO22)：高=发送、低=接收。
 * 协议：Modbus-RTU，9600 8-N-1，从机地址 0x01。
 *       轮询帧 01 03 00 0B 00 03 74 09 → 回 11 字节(温度/水分/电导率)。
 */
#include "tal_api.h"
#include "tkl_gpio.h"
#include "soil_modbus.h"

#define SOIL_UART        TUYA_UART_NUM_1      // 传感器走 UART1（避开 UART0=CH340烧录/日志口）
#define SOIL_DIR_PIN     TUYA_GPIO_NUM_22     // DIR：P22，排针 pin11
#define SOIL_ADDR        0x01
#define REQ_LEN          8
#define RSP_LEN          11                   // 01 03 06 + 6数据 + 2CRC
#define RSP_TIMEOUT_MS   300

/* 诊断：最近一次收到的字节数 + 前3字节（供任务打日志定位 无回应/波特率/AB） */
volatile int     g_soil_rx_n = -1;
volatile uint8_t g_soil_rx0 = 0, g_soil_rx1 = 0, g_soil_rx2 = 0;

/* CRC-16/MODBUS（低字节在前） */
static uint16_t crc16_modbus(const uint8_t *buf, uint32_t len)
{
    uint16_t crc = 0xFFFF;
    uint32_t i;
    int b;
    for (i = 0; i < len; i++) {
        crc ^= buf[i];
        for (b = 0; b < 8; b++) {
            crc = (crc & 0x0001) ? (uint16_t)((crc >> 1) ^ 0xA001) : (uint16_t)(crc >> 1);
        }
    }
    return crc;
}

static int s_baud = 9600;   /* 当前波特率，可运行时切换用于自动扫频 */

static OPERATE_RET uart_open(int baud)
{
    TAL_UART_CFG_T cfg = {0};
    cfg.base_cfg.baudrate = baud;
    cfg.base_cfg.databits = TUYA_UART_DATA_LEN_8BIT;
    cfg.base_cfg.stopbits = TUYA_UART_STOP_LEN_1BIT;
    cfg.base_cfg.parity   = TUYA_UART_PARITY_TYPE_NONE;
    cfg.rx_buffer_size    = 256;
    cfg.open_mode         = O_BLOCK;
    return tal_uart_init(SOIL_UART, &cfg);
}

OPERATE_RET soil_modbus_init(void)
{
    OPERATE_RET rt;
    TUYA_GPIO_BASE_CFG_T dir_cfg = {
        .mode   = TUYA_GPIO_PUSH_PULL,
        .direct = TUYA_GPIO_OUTPUT,
        .level  = TUYA_GPIO_LEVEL_LOW,
    };
    rt = tkl_gpio_init(SOIL_DIR_PIN, &dir_cfg);
    if (rt != OPRT_OK) {
        return rt;
    }
    tkl_gpio_write(SOIL_DIR_PIN, TUYA_GPIO_LEVEL_LOW); /* 默认接收态 */

    return uart_open(s_baud);
}

OPERATE_RET soil_modbus_set_baud(int baud)
{
    s_baud = baud;
    tal_uart_deinit(SOIL_UART);
    return uart_open(baud);
}

int soil_modbus_get_baud(void)
{
    return s_baud;
}

/* 发请求→等发完→切接收→按超时收满 rsp_len 字节 */
static int soil_txn(const uint8_t *req, uint8_t req_len, uint8_t *rsp, uint8_t rsp_len)
{
    uint8_t drain[32];
    int got = 0, waited = 0, avail, n, guard;

    /* 清接收缓存：先查可读字节再读，绝不阻塞；有界避免浮空 RX 噪声导致死循环 */
    for (guard = 0; guard < 64; guard++) {
        avail = tal_uart_get_rx_data_size(SOIL_UART);
        if (avail <= 0) {
            break;
        }
        n = (avail > (int)sizeof(drain)) ? (int)sizeof(drain) : avail;
        tal_uart_read(SOIL_UART, drain, n);
    }

    tkl_gpio_write(SOIL_DIR_PIN, TUYA_GPIO_LEVEL_HIGH); /* 发送态 */
    tal_uart_write(SOIL_UART, req, req_len);
    /* tal_uart_write 只等 FIFO 空、不等移位发完：按 9600 8N1 每字节~1.04ms 等发完再切收 */
    tal_system_sleep((req_len * 10 * 1000) / s_baud + 3);
    tkl_gpio_write(SOIL_DIR_PIN, TUYA_GPIO_LEVEL_LOW);  /* 接收态 */

    /* 收帧：只在有可读字节时读，取 min(需要, 可读)，全程非阻塞 */
    while (got < rsp_len && waited < RSP_TIMEOUT_MS) {
        avail = tal_uart_get_rx_data_size(SOIL_UART);
        if (avail > 0) {
            n = rsp_len - got;
            if (n > avail) {
                n = avail;
            }
            n = tal_uart_read(SOIL_UART, rsp + got, n);
            if (n > 0) {
                got += n;
                continue;
            }
        }
        tal_system_sleep(5);
        waited += 5;
    }
    return got;
}

OPERATE_RET soil_modbus_read(soil_data_t *out)
{
    uint8_t  req[REQ_LEN] = {SOIL_ADDR, 0x03, 0x00, 0x0B, 0x00, 0x03, 0x00, 0x00};
    uint8_t  rsp[RSP_LEN] = {0};
    uint16_t crc, rcrc;
    int      got;

    out->valid = FALSE;

    crc = crc16_modbus(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);          /* -> 0x74 */
    req[7] = (uint8_t)((crc >> 8) & 0xFF);   /* -> 0x09 */

    got = soil_txn(req, REQ_LEN, rsp, RSP_LEN);
    g_soil_rx_n = got;                 /* 诊断：本次收到字节数 */
    g_soil_rx0 = rsp[0];               /* rsp 已清零，不足时为 0 */
    g_soil_rx1 = rsp[1];
    g_soil_rx2 = rsp[2];
    if (got != RSP_LEN) {
        return OPRT_COM_ERROR;
    }
    if (rsp[0] != SOIL_ADDR || rsp[1] != 0x03 || rsp[2] != 0x06) {
        return OPRT_COM_ERROR;
    }
    rcrc = crc16_modbus(rsp, 9);
    if ((uint16_t)(rsp[9] | (rsp[10] << 8)) != rcrc) {
        return OPRT_COM_ERROR;
    }

    out->temp_raw  = (int16_t)((rsp[3] << 8) | rsp[4]);
    out->moist_raw = (uint16_t)((rsp[5] << 8) | rsp[6]);
    out->ec_raw    = (uint16_t)((rsp[7] << 8) | rsp[8]);
    out->valid     = TRUE;
    return OPRT_OK;
}
