<div align="center">

# MSPM0G3507 昆虫鸣声合成与实时声学识别系统

**Standalone Insect Bioacoustic Synthesis & Real-Time Recognition System on TI LP-MSPM0G3507**

[![MCU](https://img.shields.io/badge/MCU-TI%20MSPM0G3507-C02026?style=flat-square)](https://www.ti.com/product/MSPM0G3507)
[![Core](https://img.shields.io/badge/Core-ARM%20Cortex--M0%2B%20%40%2040MHz-0091BD?style=flat-square)](#系统架构)
[![Display](https://img.shields.io/badge/Display-ILI9341%20320%C3%97240%20%2B%20SH1106-2563EB?style=flat-square)](#界面展示与交互)
[![Codec](https://img.shields.io/badge/Audio-TLV320AIC3254%20%2B44dB-D97706?style=flat-square)](#硬件设计与接线)
[![DSP](https://img.shields.io/badge/DSP-CMSIS--DSP%201024--pt%20Q15%20FFT-059669?style=flat-square)](#核心识别与抗误报算法)
[![License](https://img.shields.io/badge/License-MIT-4B5563?style=flat-square)](LICENSE)

[核心亮点](#核心亮点) · [界面展示](#界面展示与交互) · [系统架构](#系统架构) · [硬件与接线](#硬件设计与接线) · [识别算法](#核心识别与抗误报算法) · [实测指标](#实机性能与测试数据) · [快速构建](#快速开始构建与烧录)

<br/>

<img src="docs/images/hardware_overview.jpg" alt="MSPM0G3507 昆虫鸣声合成与识别系统整机实物图" width="760"/>

<sub>整机脱机运行实拍：LP-MSPM0G3507 + 课程紫色扩展板 + DY-IoT-LPB V1.0 彩屏（自识别模式实时显示蚊子图文与 844 Hz 频谱）+ DY-IOT-Stereo V1.0 音频板 + 1.65 V 偏置电路 + 有源音箱</sub>

</div>

---

## 项目简介

本项目基于 **TI LP-MSPM0G3507**（ARM Cortex-M0+，128 KB FLASH / 32 KB SRAM），在无上位机与无深度学习加速器的单芯片资源约束下，构建了一套可完全脱机运行的**昆虫鸣声合成外放与实时声学识别系统**。系统面向农田虫情初筛、生态声景演示及嵌入式实时信号处理实践，支持**蚊子（Mosquito）、蟋蟀（Cricket）、蝉（Cicada）、螽斯（Katydid）**四类代表性昆虫（含**蚊 + 蟀双虫同鸣**）的同步播放与空气传播闭环识别。

### 核心亮点

- **同步精准采播**：40 MHz 外部高频晶振（HFXT）经 TIMG0 833 周期分频产生 `24,009.6 S/s` 硬件事件，同步触发 ADC0（DMA 1024 点双缓冲）与 DAC0（FIFO 中断 + 1024 点环形缓冲）。
- **端侧多特征抗误报引擎**：单帧 1024 点 CMSIS Q15 FFT（频点间隔 `23.45 Hz`，帧长 `42.65 ms`，实测最大耗时 `26.73 ms`）结合 4 路 5 ms 二阶 IIR 带通包络，内置**蚊子 2/3 次谐波门控、140–350 Hz 人声基频排斥、蟋蟀脉冲占空比门控及 140 Hz 工频屏蔽**，兼顾多标签双虫识别与纯单音/风声/人声拒识。
- **防断音彩屏图文交互**：适配 320×240 ILI9341 彩屏与 128×64 SH1106 OLED 双屏同步显示，内置五页面状态机、ADC1 双轴摇杆自动零点校准及 `View_setAudioPump` 刷图供数回调，实现持续发声 0 硬件 FIFO 欠载、双虫 44×32 彩色缩略图并排显示与 2 s 独立保持。
- **极致片内存储压缩**：4 类实录 4-bit IMA-ADPCM 虫鸣、4 张 16 色调色板 RLE 压缩 88×64 彩色虫图及 110 个 16×16 中文点阵全部内嵌于片内 FLASH（图文与字库合计仅 `8.38 KB`），`-Os` 编译后仍留有 `9,344 B` FLASH 与 `8,518 B` SRAM 余量。

---

## 界面展示与交互

> 下方 6 幅彩屏界面均由本仓库最终固件 `firmware/view.c`、`firmware/ui_assets.c` 与 `firmware/oled_font.c` 中的真实 16 色 RLE 虫图、16×16 汉字点阵与真实音频 FFT 频谱按 `320×240` 像素 1:1 渲染生成，与实物屏显一致。

<table align="center">
  <tr>
    <td align="center" width="33%">
      <img src="docs/images/ui_01_home.png" alt="主界面模式选择" width="290"/><br/>
      <b>1. 主界面（模式选择）</b><br/>
      <sub>支持音响输出、麦克风识别与输出自识别三种模式</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/ui_02_synth_menu.png" alt="音响输出选虫菜单" width="290"/><br/>
      <b>2. 音响输出选虫菜单</b><br/>
      <sub>2×2 网格浏览四类昆虫中英文名与特征频段</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/ui_03_detail_cicada.png" alt="虫类图鉴与输出频谱" width="290"/><br/>
      <b>3. 虫类详情与输出频谱页</b><br/>
      <sub>88×64 RLE 彩图、目科简介与实时三色柱状频谱</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="33%">
      <img src="docs/images/ui_04_mic_listening.png" alt="麦克风监听与偏置诊断" width="290"/><br/>
      <b>4. 麦克风识别（监听/拒识态）</b><br/>
      <sub>实时监测直流偏置 DC、峰峰值 PP 与环境底噪频谱</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/ui_05_mic_cricket.png" alt="单虫实时识别命中" width="290"/><br/>
      <b>5. 麦克风单虫识别命中</b><br/>
      <sub>绿框锁定识别结果、88×64 虫图与 4.5 kHz 主峰</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/ui_06_self_dual.png" alt="输出自识别双虫同鸣" width="290"/><br/>
      <b>6. 输出自识别（蚊+蟀双虫并排）</b><br/>
      <sub>零额外 FLASH 2×2 降采样双缩略图与双峰共存频谱</sub>
    </td>
  </tr>
</table>

### 人机操控说明（双轴摇杆 + S5 按键）

| 当前页面 | 摇杆上下 / 左右 | S5 短按（`PA18`） | S5 长按（≥ 550 ms）/ `PB21` |
| :--- | :--- | :--- | :--- |
| **主界面** (`UI_PAGE_HOME`) | 循环切换 3 种工作模式 | 进入选中模式 | 进入选中模式 |
| **选虫菜单** (`UI_PAGE_SYNTH_MENU`) | 2×2 网格四向移动 / 返回栏 | 进入详情放音或返回主页 | 返回主界面 |
| **虫类详情** (`UI_PAGE_INSECT_DETAIL`) | 实时切换 4 类发声虫种 | 返回选虫菜单 | 返回主界面 |
| **麦克风识别** (`UI_PAGE_MIC_RECOG`) | 左右拨动：清零历史重新检测 | 返回主界面 | 返回主界面 |
| **输出自识别** (`UI_PAGE_SELF_RECOG`) | 循环切换 5 项外放预设（含 `蚊+蟀`） | 返回主界面 | 返回主界面 |

---

## 系统架构

<div align="center">
  <img src="docs/images/system_block.png" alt="系统总体架构框图" width="840"/>
</div>

系统整合 7 类片内外设与板载模块形成完整声学与交互闭环：

| 外设 / 模块 | 分类 | 核心职责与联动关系 |
| :--- | :---: | :--- |
| **TIMG0 + 40 MHz HFXT** | 定时同步 | 基于外部晶振 833 周期分频生成 `24,009.6 S/s` 硬件事件，同步触发 ADC0 与 DAC0 |
| **ADC0 + DMA 通道 0** | 音频输入 | 12 位连续采样 `PA24`，双 1024 点乒乓缓冲无阻塞向 FFT 分析引擎供帧 |
| **DAC0 (`PA15`) + FIFO** | 音频输出 | 最高中断优先级出队播放 4 类实录 ADPCM 与 `蚊+蟀` 混音，驱动有源音箱 |
| **ADC1 摇杆 + GPIO S5** | 人机输入 | `SysTick` 每 10 ms 软触发 ADC1 序列采样（自动零点校准），独立于 ADC0 DMA |
| **软件模拟 I²C (`PA28/PA31`)** | 控制总线 | 共用开漏总线初始化并回读 `TLV320AIC3254`，同时刷新 1.3 寸 `SH1106 OLED` |
| **SPI1 + ILI9341 彩屏** | 主显示 | 5 MHz（`BUSCLK/4`）驱动 `DY-IoT-LPB V1.0` 320×240 横屏图文与 48 柱实时频谱 |
| **SPI1 + W25Q128 接口** | 扩展存储 | 保留 `PB6` 片选与目录探测接口，支持按虫种 ID 扩展外部 24 kS/s PCM 与图片 |

---

## 硬件设计与接线

<div align="center">
  <img src="docs/images/hw_schematic.png" alt="系统硬件接口连接与 1.65V 偏置电路原理图" width="860"/>
</div>

### 引脚与跳帽总表

| MCU 引脚 | 外设功能 | 连接目标 | 跳帽与电气注意事项 |
| :--- | :--- | :--- | :--- |
| `PA5 / PA6` | HFXT 40 MHz | LaunchPad 板载外部晶振 | `MCLK = 40 MHz`，`ULPCLK = 20 MHz` |
| `PA24` | `ADC0.3` 音频输入 | 紫板 `H8 A0入` → `RS6332XK` 运放射随 | **`JP4 3–4` 闭合、`1–2` 断开**；偏置中点必须接 `H8 A0入` 而非直插 `PA24` |
| `PA15` | `DAC0` 音频输出 | `2.2 µF` + `4.7 kΩ` → 有源音箱左声道 Tip | 与红板分线连接，**禁止整板叠插**（避开 CC3200 `BP2_30` 冲突） |
| `PA16 / PA17` | `ADC1.1 / ADC1.2` | 紫色扩展板双轴摇杆 `JS-X / JS-Y` | **`JP4 13–14`、`15–16` 闭合** |
| `PA18 / PB21` | GPIO 按键输入 | 紫板 `S5` / LaunchPad 备用 `S2` | `PA18` 内部下拉高有效；`PB21` 内部上拉低有效 |
| `PA28 / PA31` | 软件开漏 I²C | `SH1106 OLED (0x3C)` + `DY-IOT-Stereo (0x18)` | 共用板载上拉电阻 |
| `PB9 / PB8 / PB7` | `SPI1` SCLK/MOSI/MISO | `DY-IoT-LPB` `BP1 P05 / P07 / P06` | **拔除紫板 `JP3 1–8`** 释放 SPI1 总线 |
| `PB17 / PB15 / PB16` | `LCD_CS / DC / RST` | `DY-IoT-LPB` `BP2 P17 / P16 / P15` | 推挽输出，低有效片选与硬件复位 |
| `PB0 / PB6` | `FONT_CS / FLASH_CS` | 红板字库 `BP1 P08` / 紫板 `W25Q128` | **`PB0` 恒置高**防止板载字库芯片抢占 SPI 总线 |

> **关键硬件避坑提示**：
> 1. **`TLV320AIC3254` 内部 AVDD LDO**：`DY-IOT-Stereo V1.0` 无外部 AVDD 供电，初始化时必须在关闭粗 AVDD（`P1_R1 = 0x08`）后向 `Page 1 Reg 2` 写入 **`0x01`** 开启内部 1.72 V AVDD LDO 并延时 20 ms 充电，否则 I²C 回读正常但模拟前端全无输出。
> 2. **1.65 V 偏置防塌陷**：音频板 `Headphone` 左声道经 `2.2 µF` 隔直、`1 kΩ` 限流和两只 `10 kΩ`（3.3 V 分压 `1.65 V`）后，必须接入紫板 `H8 A0入` 运放高阻输入端；直插 `PA24` 会与悬空运放的 `49.9 Ω` 输出端冲突导致偏置塌陷至 `0.11 V` 并放大 50 Hz 工频。

<details>
<summary><b>展开查看两块 DY 扩展模块的详细分线示意图（点击展开）</b></summary>
<br/>
<div align="center">
  <img src="docs/wiring/DY-IoT-LPB_接线图.png" alt="DY-IoT-LPB V1.0 彩屏接线图" width="760"/>
  <br/><br/>
  <img src="docs/wiring/DY-IOT-Stereo_V1.0_接线图.png" alt="DY-IOT-Stereo V1.0 音频板接线图" width="760"/>
</div>
</details>

---

## 核心识别与抗误报算法

### 1. 主程序与三级中断协同

<div align="center">
  <img src="docs/images/main_flow.png" alt="主程序循环与中断协同流程图" width="780"/>
</div>

- **中断优先级**：`DAC0_INT (0)` > `DMA_INT (1)` > `SysTick`，确保放音时序永不被抢占。
- **防断音供数钩子**：DAC 环形缓冲容量为 1024 点（`42.65 ms`），UI 在绘制 88×64 彩图每 8 行像素与卡片每行文字间隙均主动回调 `View_setAudioPump(feedDac)` 补水，实现实测 `dacFifoUnderruns = 0`。

### 2. 多特征融合分类与物理门控

<div align="center">
  <img src="docs/images/algo_flow.png" alt="昆虫鸣声多特征融合识别与抗误报算法流程图" width="760"/>
</div>

单帧处理执行**去直流 + 4 路 5 ms 二阶 IIR 带通包络（600 ms 历史）+ Hann 窗 + 1024 点 Q15 FFT**，显示层跳过 `k < 6`（`< 140 Hz`）滤除工频与直流泄漏。分类器采用 `band(40) + shape(30) + rhythm(30/15) >= 65` 评分体系（确保频带占比不达标最高仅 60 分，杜绝跨类误报），定版四类参数与防误报门控如下：

| 虫类 | 目标频段 (Hz) | 参考分母窗 (Hz) | `minPeak` | `minBand` / `minShape` | `confirmFrames` | 物理防误报门控 |
| :--- | :---: | :---: | :---: | :---: | :---: | :--- |
| **蚊子 (`MOS`)** | `375 – 1050` | `140 – 3000` | `24` | `54%` / `58%`（窄带） | `5`（约 213 ms） | 2/3 次谐波功率 ≥ 2.5% 基频峰；140–350 Hz 人声基频 `3×Vp ≤ P_best` |
| **蟋蟀 (`CRI`)** | `4180 – 4900` | `2800 – 6500` | `9` | `46%` / `30%`（窄带） | `3`（脉冲帧） | 要求 `periodTicks > 0` 且占空比 ≤ 85%；唯一允许 `inGap` 跨间隙累计 |
| **蝉 (`CIC`)** | `4950 – 8000` | `2000 – 10500` | `7` | `42%` / `48%`（宽带） | `9`（约 384 ms） | 禁用 `inGap`，须连续命中；避开 2 kHz 以下风声主能区 |
| **螽斯 (`KAT`)** | `8300 – 10800` | `2500 – 11800` | `7` | `48%` / `40%`（宽带） | `5`（约 213 ms） | 禁用 `inGap`，须连续命中；避开 2.5 kHz 以下风声主能区 |

---

## 实机性能与测试数据

### 1. 存储占用与实时性实测（CCS Debug `g_stats`）

<div align="center">
  <img src="docs/images/ccs_gstats.png" alt="CCS Debug Watch g_stats 实测读数" width="620"/>
</div>

| 指标项 | 实测值 | 说明 |
| :--- | :---: | :--- |
| **FLASH / SRAM 占用** | `121,728 / 131,072 B`（92.87%）<br/>`24,250 / 32,768 B`（74.01%） | TI Arm Clang `-Os -Wall -Wextra -Werror` 0 错误 0 警告，剩余 FLASH `9,344 B` / SRAM `8,518 B` |
| **单帧分析最大耗时 (`analysisMaxUs`)** | `26,728 µs`（**26.73 ms**） | 占 42.65 ms 帧周期的 62.7%，留有 **15.9 ms** 实时余量 |
| **硬件 DAC 欠载 (`dacFifoUnderruns`)** | **`0`** | 连续运行 `2471` 帧（约 105.4 s）播放连贯不断音 |
| **彩屏稳态刷新率 (`displayFrames`)** | `767` 帧（**8.5 – 9.6 Hz**） | 软件调度周期 100 ms，满足 ≥ 8 Hz 目标 |
| **ADC 偏置与动态范围 (`adcDc` / `adcPtp`)** | `2058`（**1.658 V**） / `3638`（**2.93 Vpp**） | 距理论 1.650 V 偏差仅 +8 mV，满量程利用率 88.8% 且无削波 |

### 2. 频率精度、独立真音与抗风声测试汇总

| 测试项 | 样本与条件 | 实测结果 | 结论 |
| :--- | :--- | :--- | :---: |
| **单音频率精度与拒识** | `T01` 500 Hz / `T02` 4500 Hz 标准正弦 | 实测主峰 **`492 Hz`**（0.34 频点）/ **`4502 Hz`**（0.09 频点），均正确拒识 | ✅ 通过 |
| **两套独立开源真音** | 组 1（USDA/Avisoft/FrogHome/OrthopteraCH）+ 组 2（Wikimedia）共 8 段 | 单虫检出 **8 / 8（100%）**，跨类误报 **0 次** | ✅ 通过 |
| **双虫同鸣与环境拒识** | 自识别 `蚊+蟀`、外部双虫、室内人声与 `T03` 纯风声 | 双虫稳定并排同屏；纯风声与人声交谈 **0 误触发** | ✅ 通过 |
| **叠加阵风噪声抗干扰** | `T04–T11`（4 类虫鸣 × `+10 dB` / `+5 dB` SNR） | **8 / 8 检出**；终版参数经 0.35× 与 0.15× 两档衰减定点回归全通过 | ✅ 通过 |

完整测试明细见 [docs/test_records.md](docs/test_records.md)，12 项软硬件排障历程（`BUG-01`–`BUG-12`）见 [docs/troubleshooting_log.md](docs/troubleshooting_log.md)。

---

## 快速开始：构建与烧录

### 环境依赖

- **IDE / 编译器**：Code Composer Studio `21.0.1` + TI Arm Clang `5.1.1.LTS`
- **SDK**：TI MSPM0 SDK `2.11.00.07`（内置 CMSIS-DSP `arm_cortexM0l_math.a`）

### 方式一：CCS 导入烧录

1. 克隆本仓库：
   ```bash
   git clone https://github.com/BaoesenZangsen/mspm0g3507-insect-audio.git
   ```
2. 打开 CCS，选择 **File → Import Project(s)**，导入仓库下的 `firmware/` 目录。
3. 执行 **Build Project** 生成 `Debug/InsectAudio.out`，连接 LP-MSPM0G3507（XDS110）点击 **Debug** 烧录运行。

### 方式二：PowerShell 命令行构建

根据本机 TI 工具链目录核对 `firmware/build.ps1` 顶部的 `$toolchain` 与 `$sdk` 路径后执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\firmware\build.ps1
```

### 可选：W25Q128 外部录音/图片资产打包

固件 `media.c` 保留了片外 W25Q128 目录解析能力，可用 `firmware/pack_assets.py` 将 24 kS/s 单声道 WAV 与图片打包为二进制镜像：

```powershell
python .\firmware\pack_assets.py insect_assets.bin --asset 1 mosquito.wav mosquito.png --asset 2 cricket.wav cricket.png
```

---

## 仓库目录结构

```text
mspm0g3507-insect-audio/
├── firmware/                       # TI CCS 21.0.1 完整固件工程
│   ├── main.c                      # 主循环、五页面交互状态机与音频供数调度
│   ├── board.c / board.h           # 40 MHz HFXT、TIMG0、ADC0 DMA、DAC0 FIFO、ADC1 摇杆、I²C 编解码器
│   ├── insect.c / insect.h         # 4 类 IMA-ADPCM 回放、1024 点 Q15 FFT、包络节奏与多标签分类器
│   ├── view.c / view.h             # ILI9341 五页面 UI、双虫并排卡片、频谱切片与 OLED 同步
│   ├── media.c / media.h           # SPI1 驱动、ILI9341 横屏初始化与 W25Q128 资产探测
│   ├── ui_assets.c / ui_assets.h   # 16 色 RLE 压缩 88×64 彩色虫图与 110 个 16×16 汉字点阵
│   ├── display.c / display.h       # 128×64 SH1106 OLED 驱动
│   ├── oled_font.c                 # 8×6 ASCII 点阵字库
│   ├── mspm0g3507.cmd              # 链接脚本（128 KB FLASH / 32 KB SRAM）
│   ├── build.ps1                   # TI Arm Clang 命令行一键构建脚本
│   └── pack_assets.py              # W25Q128 外部音频与图像打包工具
├── docs/
│   ├── images/                     # 整机实拍、6 幅 1:1 彩屏界面预览、系统框图/原理图/流程图与 CCS 截屏
│   ├── wiring/                     # DY-IoT-LPB 与 DY-IOT-Stereo 模块详细接线图
│   ├── test_records.md             # 完整实机测试数据与 12-14 定版回归记录
│   └── troubleshooting_log.md      # 软硬件故障排查日志（BUG-01 ~ BUG-12）
├── LICENSE                         # MIT License
└── README.md
```

---

## 开源协议

本项目基于 [MIT License](LICENSE) 开源。
