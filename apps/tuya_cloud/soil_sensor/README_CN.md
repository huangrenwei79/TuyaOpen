# soil_sensor —— T5AI + MST 土壤传感器 · 植物养成机「芽芽」固件

在 **T5AI-EVB** 上跑通「土壤三合一传感器 → 240×240 屏显真实植宠立绘 → 上报 DP 到涂鸦云」的植物养成 demo。设备端读 MST 传感器（温度/湿度/电导 EC），屏上渲染与小程序面板**同一套**芽芽真实立绘（6 态情绪），断网也能本地自评估养护提示。

- **主控**：T5AI-EVB（Beken BK7258），方屏 ST7789 240×240
- **传感器**：MST（敏源）土壤三合一，RS485 / Modbus-RTU，9600 8N1（**无光照**）
- **SDK**：TuyaOpen（本仓）+ LVGL v9
- **PID**：`qwzgscyuonauskhh`（通用品类，不绑 PID）

## ⚠️ 编译前必做两步

**1) 打 UART1 平台补丁（不打则传感器 rx=0，读不到数据）**

T5 上 UART1 默认被当作系统打印口，`tkl_uart.c` 会对打印口直接空转 return，导致 UART1 收不到传感器数据。必须打补丁强制 UART1 不被跳过：

```bash
cd platform/T5AI
git apply ../../apps/tuya_cloud/soil_sensor/patches/tkl_uart_uart1_fix.patch
cd ../..
```

**2) 填授权码（TuyaOpen 采购的授权码，切勿提交）**

```bash
cd apps/tuya_cloud/soil_sensor/src
cp tuya_config_secrets.h.example tuya_config_secrets.h
#   编辑 tuya_config_secrets.h，填 UUID / AUTHKEY / PRODUCT_ID
```

> `tuya_config_secrets.h` 已被 `.gitignore` 忽略，真密钥不会入仓。授权码需在开发者平台「采购 → TuyaOpen 授权码（IoT 连接）」购买（通用品类，不绑 PID）。

## 编译 & 烧录

```bash
. ./export.sh                      # 激活工具链（首次会装）
cd apps/tuya_cloud/soil_sensor
tos.py build                       # 产物 dist/soil_sensor_1.0.0/soil_sensor_QIO_1.0.0.bin
tyutool_cli write -d t5ai -b 1500000 -f dist/soil_sensor_1.0.0/soil_sensor_QIO_1.0.0.bin
```

> 烧录用 USB-TTL（3.3V 逻辑，CH340）接排针 **UART0**（TX0/RX0/GND）**+ 一根 RST 线接板子复位**（tyutool 靠 DTR/RTS 脉冲自动复位抢总线）；经扩展坞可能不透传 DTR，建议直插。日志波特率 115200（≠ 烧录 1500000）。

## 接线

- 传感器走 **UART1**（排针 GPIO0/1 = TX1/RX1），DIR 换向用 **P22**；日志/烧录走 UART0。
- 传感器供电 **5V**、RS485 模块 VCC **3.3V**、**全部共地**；TXD/RXD **同名相连**（非交叉）。
- 轮询帧 `01 03 00 0B 00 03 74 09`，回 11 字节（温度×10 / 水分×10 / EC×100），CRC-16/MODBUS。

## DP 与行为

| DP  | code | 含义 | 说明 |
| --- | ---- | ---- | ---- |
| 5   | temp_current | 温度 | ×10 ℃（复用平台标准 DP5） |
| 101 | soil_humidity | 土壤含水率 | 整数 % |
| 102 | soil_ec | 土壤养分 EC | ×1000 mS/cm |
| 15  | battery_percentage | 电量 | 整数 %（demo USB 供电，当前 mock 100） |
| 120 | pet_mood | 情绪（下发） | happy/thirsty/cold/dark/sick/sleep，云端下发刷屏 |
| 150 | growth_stage | 成长阶段（下发） | 云端下发 |
| 140 | diagnose_result | 养护提示（下发） | 中文提示串，云端下发 |

- **低功耗**：读数超死区（温 0.2℃/湿 1%/EC 0.02）或 5min 心跳才上报，连续一致跳过。
- **本地自评估**：断网时设备按实测读数本地判定情绪立绘 + 中文养护提示，不依赖云端下发。

## 目录结构

```
soil_sensor/
  src/
    soil_modbus.[ch]        MST Modbus 采集（UART1 + DIR/P22 + CRC16）
    soil_sensor_task.[ch]   周期采集 + 变化上报 + 本地自评估
    soil_ui.[ch]            240×240 LVGL 界面（真实芽芽立绘 + 场景 + 读数卡）
    assets/                 芽芽 6 态立绘 / 场景背景 / 中文子集字体（LVGL C 数组）
    tuya_main.c             主流程 + DP 收发
    tuya_config_secrets.h.example   授权码模板（真密钥本地自建，不入仓）
  patches/
    tkl_uart_uart1_fix.patch  平台补丁（编译前必打，否则传感器 rx=0）
  CMakeLists.txt · app_default.config
```
