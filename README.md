# IronLink-DAQ 采集控制卡

按 PCB 版本选择工程。V1.4 配备 4 路继电器和 4 路晶体管输出，V2.0 各有 2 路，并提供 ESP32-C3 无线接入和独立的舵机、4G 测试工程。

| 常用入口 | [V1.4](V1.4/) | [V2.0](V2.0/) |
| --- | --- | --- |
| STM32 主控 | [Keil 工程](V1.4/01_主控固件/IronLink-DAQ-code/MDK-ARM/F430VI.uvprojx) · [引脚表](V1.4/01_主控固件/IronLink-DAQ-code/Docs/board_pin_map.md) | [Keil 工程](V2.0/01_主控固件/IronLink-DAQ-code_V2/MDK-ARM/F430VI.uvprojx) · [引脚表](V2.0/01_主控固件/IronLink-DAQ-code_V2/Docs/board_pin_map.md) |
| Windows 上位机 | [运行目录](V1.4/02_上位机/IronLink-DAQ-上位机/运行程序/) · [源码](V1.4/02_上位机/IronLink-DAQ-上位机/) | [运行目录](V2.0/02_上位机/IronLink-DAQ-上位机/运行程序/) · [源码](V2.0/02_上位机/IronLink-DAQ-上位机/) |
| 控制示例 | [示例工程](V1.4/02_上位机/IronLink-DAQ-上位机/Projects/) | [示例工程](V2.0/02_上位机/IronLink-DAQ-上位机/Projects/) |
| 功能测试 | [板卡测试](V1.4/03_测试程序/) | [LED、晶振、舵机与 4G](V2.0/03_测试程序/) |
| 硬件资料 | [物料清单](V1.4/04_硬件资料/物料清单/) · [亚克力结构草案](V1.4/04_硬件资料/亚克力结构/) | [物料清单](V2.0/04_硬件资料/物料清单/) · [W5500 焊点定位](V2.0/04_硬件资料/调试定位/) |
| 说明文档 | [说明书和板卡标注图](V1.4/05_说明文档/) | [产品参数](V2.0/05_说明文档/) · [WiFi 接入](V2.0/06_WiFi/WIFI_code_源码快照/README.md) |
| 开发记录 | [早期工程和 TCP 修改前版本](V1.4/06_历史版本/) · [界面演进](V1.4/90_开发记录/) | [分阶段代码与测试记录](V2.0/90_开发记录/) |

## 使用工程

- **主控固件**　用 Keil 打开所选版本的 `MDK-ARM/F430VI.uvprojx`。两代沿用同一工程名，打开前请核对所在版本目录。单项测试工程单独放在 `03_测试程序`。
- **上位机**　完整下载仓库后，保留对应版本的整个 `运行程序` 文件夹，安装 Windows 的 .NET 9 桌面运行时，启动 `DeviceWorkbench.Wpf.exe`。开发时用 .NET 9 SDK 打开 `WpfWorkbench/DeviceWorkbench.Wpf.csproj`。两代软件可能共用本机设备设置，下载控制程序前请核对板卡与输出通道。
- **V2.0 WiFi**　[ESP32-C3 源码](V2.0/06_WiFi/WIFI_code_源码快照/)与 [STM32 联调说明](V2.0/01_主控固件/IronLink-DAQ-code_V2/WIFI联调.md)配套使用。控制密钥与 WiFi 私有配置在本机管理。小程序示例使用占位 AppID。
- **共用资料**　[误差分析示例数据](共用资料/示例数据/)和[工作台图标](共用资料/软件素材/)由两个版本共用。下载后可打开 [00_资料导航.html](00_资料导航.html) 浏览本地文件。

## 历史版本

`main` 按板卡版本同时保存固件与上位机。整理前的 [主控提交](https://github.com/emptyzcb/DAQ_Card/tree/ca900a6bd674a00fb6ed04f056e15b4b6b23348a) 和 [上位机提交](https://github.com/emptyzcb/DAQ_Card/tree/89cbc3a5c52d36e9f1ba5c2794895cb56b3dd1d7) 可用于对照。

`06_历史版本` 和 `90_开发记录` 用于查阅开发过程。早期结构草案、V1.3 物料表和历史测试记录仅供追溯。旧测试 `LogicPreviewSmoke` 引用的 `IoLogicPreview.cs` 在原始工程中缺失，单独编译该测试需要补齐此文件。两版上位机主工程均不依赖它。
