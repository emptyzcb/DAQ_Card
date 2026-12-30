# V2 WiFi 联调

无线模块工程位于同级 [WIFI_code](../WIFI_code/README.md)。先核对 WiFi 配置，操作方法见该说明。

- Keil 工程为 `MDK-ARM/F430VI.uvprojx`，目标 F430VI。主控默认使用内部 HSI + PLL，开关在 `Core/Inc/main.h` 的 `BOARD_V2_INTERNAL_CLOCK`。
- USART3 为 115200 8N1，启用 SWAP。PB10 从 ESP32-C3 GPIO21 接收，PB11 发往 GPIO20。初始化见 `Core/Src/usart.c`。
- `Services/Src/wifi_link.c` 接收中断只处理字节，`Application/Src/Task_eth.c` 负责主循环中的请求处理。未插网线时也可以查询。串口帧协议在两端同名的 `wifi_frame.h`。
- 上位机在设备页点“连接 WiFi”，使用路由器分配的无线 IP，端口 5000、Unit 1。采集、RS485 配置、IOCF、网口和 4G 参数共用 `AppTask_HandleTcpAdu`。ESP32-C3 验证写入签名，主控按 `wifi_frame.h` 限制串口指令。网口 IP 修改与设备发现仍针对有线接口。
- `tests/host/run_v2.py` 包含 USART3 模拟中断、超时丢弃、程序重启和寄存器检查。
