# MSPM0G3507 Insect Sound Synthesis & Recognition System

基于 TI **LP-MSPM0G3507**（ARM Cortex-M0+）实现的离线昆虫鸣声合成与实时声学识别系统。系统支持蚊子、蟋蟀、蝉、螽斯四类昆虫（含蚊+蟀双虫混音）的片内 DAC 外放、实时空气拾音、1024 点定点 FFT 频谱分析、分带包络节奏与抗误报多标签识别，并在 320×240 ILI9341 彩屏与 128×64 SH1106 OLED 上同步展示图文与实时频谱。

## 系统特性

- **同步精准采播**：40 MHz 外部高频晶振（HFXT），TIMG0 以 24,009.6 S/s 硬件事件同步触发 ADC0（DMA 双缓冲）与 DAC0（FIFO 中断供数）。
- **实时频谱与多特征识别**：1024 点 CMSIS Q15 FFT（频点间隔 23.45 Hz，帧长 42.65 ms），融合带内能量占比、谱形（窄带集中度/宽带离散度）、5 ms 分带包络节奏、蚊子 2/3 次谐波门控、140–350 Hz 人声基频排斥以及蟋蟀脉冲门控，支持双虫同窗识别与纯音/风声/人声拒识。
- **五页面交互与防断音刷屏**：支持主菜单、音响输出选虫、虫类详情放音、麦克风实时识别与输出自识别五种页面；采用 ADC1 双轴摇杆 + S5 按键操控；通过 `View_setAudioPump` 回调在 SPI 刷图间隙持续向 DAC 供数，实现放音不断音、双虫 44×32 并排卡片与 2 s 独立保持。
- **紧凑存储占用**：4 类 IMA-ADPCM 虫鸣、4 张 16 色 RLE 压缩 88×64 彩色虫图及 110 个 16×16 中文点阵全部编译入片内资源，`-Os` 优化下占用 FLASH `121,728 / 131,072 B`（剩余 `9,344 B`），SRAM `24,250 / 32,768 B`（剩余 `8,518 B`）。

## 硬件连接概览

| 模块 | 接口与关键引脚 | 说明 |
| --- | --- | --- |
| 核心主控 | TI LP-MSPM0G3507 + 紫色扩展板 V1.0 | 40 MHz HFXT，TIMG0 事件同步 ADC0/DAC0 |
| 彩屏底板 | DY-IoT-LPB V1.0（ILI9341 320×240） | SPI1: `PB9(SCLK)` / `PB8(MOSI)` / `PB7(MISO)`；控制: `PB17(CS)` / `PB15(DC)` / `PB16(RST)`；`PB0(FONT_CS)` 恒置高 |
| OLED 屏 | 1.3 寸 SH1106（128×64） | 软件开漏 I²C: `PA28(SDA)` / `PA31(SCL)` |
| 音频采集 | DY-IOT-Stereo V1.0（TLV320AIC3254） | 共用 I²C 配置内部 AVDD LDO（`P1_R2=0x01`）与 +44 dB 模拟旁路；耳机左声道经隔直与 1.65 V 分压偏置接紫板 `H8 A0入`（`JP4 3–4` 闭合，`1–2` 断开，经运放射随接入 `PA24 / ADC0.3`） |
| 音频输出 | 片内 DAC0 (`PA15`) | 经隔直电容与限流电阻接 3.5 mm 有源音箱 |
| 人机交互 | 紫板双轴摇杆 + S5 | `PA16(ADC1.1)` / `PA17(ADC1.2)` 摇杆上下左右，`PA18(S5)` 短按确认 / 长按返回 |

详细接线图见 [docs/wiring/](docs/wiring/)。

## 目录结构

```text
.
├── firmware/                 # CCS 21.0.1 / TI Arm Clang 完整固件工程
│   ├── main.c                # 主循环、5 页面交互状态机与音频供数调度
│   ├── board.c / board.h     # 时钟、TIMG0、ADC0 DMA、DAC0 FIFO、ADC1 摇杆、I2C TLV320AIC3254
│   ├── insect.c / insect.h   # IMA-ADPCM 回放、1024 点 Q15 FFT、包络节奏与多标签分类器
│   ├── view.c / view.h       # ILI9341 五页面 UI、频谱切片绘制与 OLED 同步
│   ├── media.c / media.h     # SPI1 驱动、ILI9341 初始化与 W25Q128 探测
│   ├── ui_assets.c / .h      # 16 色 RLE 虫图与 16×16 中文点阵字库
│   ├── display.c / .h        # SH1106 OLED 绘制驱动
│   └── build.ps1             # TI Arm Clang 命令行一键构建脚本
├── docs/
│   ├── wiring/               # DY-IoT-LPB 与 DY-IOT-Stereo 接线图
│   ├── test_records.md       # 实机测试数据记录
│   └── troubleshooting_log.md # 软硬件故障排查日志（BUG-01 ~ BUG-11）
└── LICENSE
```

## 构建与烧录

- **工具链**：Code Composer Studio 21.0.1 + TI Arm Clang `5.1.1.LTS` + MSPM0 SDK `2.11.00.07` + CMSIS-DSP。
- **CCS 导入**：在 CCS 中选择 `Import Project(s)` 导入 `firmware/` 目录后构建并 Debug 烧录。
- **命令行构建**：按本机 TI 工具链路径核对 `firmware/build.ps1` 中的 `$toolchain` 与 `$sdk` 后执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .irmwareuild.ps1
```

## 实测指标摘要

- **单音频率精度**：500 Hz 实测主峰 `492 Hz`（误差 0.34 频点），4500 Hz 实测主峰 `4502 Hz`（误差 0.09 频点），纯单音均正确拒识。
- **系统实时性**：单帧分析最大耗时 `26.73 ms`（占 42.65 ms 帧周期的 62.7%），硬件 `dacFifoUnderruns = 0`，实测静态偏置 `adcDc = 2058`（1.658 V），动态峰峰值 `adcPtp = 3638`（2.93 Vpp）。
- **独立录音与抗噪**：两套 8 段独立开源虫鸣录音及 +10 dB / +5 dB 叠加风声测试均完成实机验证，纯风声 0 误报，支持 `蚊+蟀` 同窗双虫识别。
