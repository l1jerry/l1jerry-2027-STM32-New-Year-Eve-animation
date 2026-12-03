# 2027 跨年动画 · STM32F103 + OLED

基于 **STM32F103C8T6** 与 **0.96 寸 SSD1306 OLED（128×64，软件 I2C）** 的跨年演出固件。

平时它是一块大字号滚动时钟；到了 **2026-12-31 23:59:55** 自动开演：倒计时数字粒子消散 → 5 秒连环烟花 → 粒子汇聚成「2027」「新年快乐」→「祝我们」像素凝聚打字 → 满屏祝福弹幕，演完自动回到 2027 年的正常走时界面。

所有动画均为**纯软件实现**，只依赖 OLED 显存与 `Delay`，不占用定时器中断，方便移植到其它 STM32F1 工程。

---

## 一、演出流程

| 顺序 | 画面 | 时长（约） | 实现 |
|---|---|---|---|
| 1 | 日期 + 大号滚动时钟（平时界面） | — | `Roll_Clock_Run()` |
| 2 | 数字 `5 → 4 → 3 → 2 → 1`，每位停留后炸成粒子消散 | 5 s | `Pde_PlayDigit()` |
| 3 | 连续齐射烟花，每 ~560 ms 补发一组，4~6 发交替，含心形专场 | 5 s + 余烬 | `Fireworks_LaunchBurst()` / `Fireworks_Update()` |
| 4 | 粒子从屏幕中心汇聚成 `2027`，停留 1 s 后消散 | ~3 s | `Pde_ConvergeString()` |
| 5 | 粒子汇聚成 `新年快乐`，停留 1 s 后消散 | ~3 s | `Pde_ConvergeString()` |
| 6 | `祝我们` 逐字像素凝聚（随机顺序点亮） | ~2 s | `Type_Assemble(TYPE_RANDOM)` |
| 7 | 5 条轨道祝福弹幕从右向左滚动铺满屏幕 | 9 s | `Popup_FillScreen()` |
| 8 | 清屏、重同步 RTC，回到 2027 正常时钟 | — | `Roll_Clock_Refresh()` |

整场演出约 **25~30 秒**，且**每次上电只播放一次**（`celebration_done` 标志位）。

---

## 二、硬件

| 器件 | 说明 |
|---|---|
| 主控 | STM32F103C8T6 最小系统板（64 KB Flash / 20 KB RAM，Cortex-M3 @72 MHz） |
| 显示 | 0.96 寸 SSD1306 OLED，128×64，4 针 I2C |
| 晶振 | 8 MHz 主晶振 + **32.768 kHz LSE 晶振**（RTC 必需） |
| 电池 | CR1220 纽扣电池接 VBAT，用于掉电保持 RTC |
| 下载器 | ST-Link V2 / DAP-Link（SWD） |

### 接线

| OLED | STM32 |
|---|---|
| VCC | 3.3 V |
| GND | GND |
| SCL | **PB8** |
| SDA | **PB9** |

> 软件 I2C 使用开漏输出（`GPIO_Mode_Out_OD`），模块自带上拉即可；若通信不稳，可在 SCL/SDA 到 3.3 V 之间各加 4.7 kΩ 上拉。
> 引脚定义在 `Hardware/OLED.c` 的 `OLED_W_SCL` / `OLED_W_SDA` 宏中，改引脚只需改这两处和 `OLED_GPIO_Init()`。

---

## 三、软件环境

| 项目 | 版本 / 配置 |
|---|---|
| IDE | Keil MDK 5（µVision） |
| 编译器 | ARM Compiler 5，`V5.06 update 5 (build 528)` |
| 库 | STM32F10x 标准外设库 V3.5.0（`Library/`） |
| 工程文件 | `Project.uvprojx`，Target 名 `Target 1` |
| 器件 | `STM32F103C8` |
| 预处理宏 | `USE_STDPERIPH_DRIVER` |
| 启动文件 | `Start/startup_stm32f10x_md.s`（中容量） |
| 存储配置 | IROM `0x08000000` 起 64 KB，IRAM `0x20000000` 起 20 KB |
| 输出 | `Objects/Project.axf`（未勾选生成 hex） |

系统时钟 72 MHz：`Delay` 基于 SysTick 实现 µs/ms/s 延时；`Timer` 模块初始化了 TIM2（1 ms 时基），但当前演出逻辑未使用中断，全部为阻塞式帧循环。

---

## 四、目录结构

```
2027跨年动画/
├── Project.uvprojx          # Keil 工程
├── User/
│   ├── main.c               # 主流程：平时时钟 / 跨年演出调度
│   ├── stm32f10x_it.c/.h    # 中断向量（默认空实现）
│   └── stm32f10x_conf.h     # 外设库裁剪配置
├── System/
│   ├── Delay.c/.h           # SysTick 延时
│   ├── Timer.c/.h           # TIM2 1ms 时基（预留）
│   └── MyRTC.c/.h           # RTC 走时（LSE + BKP 魔数）
├── Hardware/
│   ├── OLED.c/.h            # SSD1306 驱动 + 绘图/字库接口（128×64 显存）
│   └── OLED_Data.c/.h       # ASCII 与 GB2312 中文字模
├── Effect/                  # 四个独立动画模块
│   ├── Fireworks.c/.h       # 粒子烟花，6 种形态
│   ├── Pde.c/.h             # 像素粒子消散 / 汇聚
│   ├── Type.c/.h            # 像素凝聚打字
│   ├── Popup.c/.h           # 祝福弹窗 / 弹幕
│   └── Roll_Clock.c/.h      # 大号滚动时钟
├── Library/                 # STM32F10x 标准外设库 V3.5.0
├── Start/                   # 启动文件、CMSIS 内核文件、system_stm32f10x
├── Objects/  Listings/      # 编译产物（可删）
├── DebugConfig/             # Keil 调试配置
└── keilkill.bat             # 一键清理编译中间文件
```

---

## 五、快速开始

1. **打开工程**：双击 `Project.uvprojx`（Keil MDK 5）。
2. **确认工具链**：`Options for Target → Target` 中编译器为 ARMCC 5；若提示缺少器件包，安装 `Keil.STM32F1xx_DFP`。
3. **编译**：`F7` 全编译，应为 `0 Error(s), 0 Warning(s)`。
4. **下载**：接好 SWD（SWDIO/SWCLK/GND/3.3V），`F8` 烧录并复位运行。
5. **首次上电即触发**：RTC 初始时间被设为 `2026-12-31 23:59:50`，因此开机约 **5 秒**后就会看到完整演出——**这时候演出跨过了零点**，所以之后显示的是 2027 年正常时钟。

### 上电时序说明

`Roll_Clock_Init()` → `MyRTC_Init()`：

- 首次上电（`BKP_DR1 != 0xA5A5`）：配置 **LSE 32.768 kHz** 为 RTC 时钟源，预分频 `32768-1` 得到 1 Hz，把 `MyRTC_Time` 写入计数器，并写魔数 `0xA5A5`。
- 之后复位/重新上电：**不再重设时间**，RTC 由纽扣电池继续走时——这是故意设计，避免每次烧录都把时间重置回 12 月 31 日。

> 调试时如果想再次触发演出，可任选其一：
> - 断电后短接 VBAT 或拆电池放电，清掉备份域；
> - 临时把 `MyRTC_Init()` 中的魔数判断改掉（如改成 `0xA5A6`）；
> - 在调试器里改 `RTC` 计数器。

---

## 六、关键配置

| 想改什么 | 位置 | 说明 |
|---|---|---|
| 初始时间 | `System/MyRTC.c` 第 6 行 `MyRTC_Time[]` | `{年, 月, 日, 时, 分, 秒, 星期}`，默认 `{2026,12,31,23,59,50}` |
| 演出触发时刻 | `User/main.c` 的 `Is_NewYear_Trigger()` | 默认 `2026-12-31 23:59:55~59`；必须带完整日期，否则复位后每年同一时刻都会重播 |
| 倒计时数字 | `main.c` 中 `Pde_PlayDigit(5…1)` 序列 | 增删调用即可改变倒计时长度 |
| 演出文案 | `main.c` 中 `Pde_ConvergeString(... "2027" ...)`、`"新年快乐"`、`Type_Assemble(... "祝我们" ...)` | 改字符串前确认字模存在（见第七节） |
| 祝福语列表 | `Effect/Popup.c` 顶部 `Popup_Blessings[]` | 每条固定 4 字，字符需在 `OLED_CF12x12` 字库中 |
| 烟花形态 / 参数 | `Effect/Fireworks.h`、`Effect/Fireworks.c` | 类型宏 `FW_TYPE_*`；`FW_FRAME_MS`（默认 35 ms ≈ 28 fps）、`FW_MAX_PARTICLE`（256）、`FW_MAX_ROCKET`（6） |
| 粒子消散参数 | `Effect/Pde.c` 顶部宏 | `PDE_HOLD_MS` 停留、`PDE_FRAME_MS` 帧间隔、`PDE_LIFE_MIN/SPAN` 寿命、`PDE_MAX_PARTICLE`（512） |
| 打字动画速度 | `Effect/Type.c` | `TYPE_GAP_MS`（字符间停顿）、`Type_Assemble` 的 `SpeedMs` 参数 |
| 弹幕参数 | `Effect/Popup.c` | `DANMAKU_TRACKS`（5 轨）、`DANMAKU_COUNT`（10 条）、`DANMAKU_FRAMES`（600 帧 ≈ 9 s） |
| 时钟字号 / 位置 | `Effect/Roll_Clock.c` | 16×32 字模，滚动 32 帧/位 |

---

## 七、动画模块 API

### Fireworks —— 粒子烟花

```c
void    Fireworks_Init(void);
void    Fireworks_SetOverlay(void (*DrawFunc)(void));  // 每帧叠加静态文字
void    Fireworks_Launch(int16_t X, int16_t Y, uint8_t Type);
void    Fireworks_LaunchBurst(uint8_t Count, uint8_t Type);  // Type>=FW_TYPE_COUNT 时随机
uint8_t Fireworks_Update(void);                        // 每帧调用，返回 0 表示结束
void    Fireworks_Play(uint8_t Type);                  // 阻塞播放一发
void    Fireworks_PlayRandom(void);
void    Fireworks_PlayBurst(uint8_t Count);
void    Fireworks_Demo(void);
void    Fireworks_ShowForever(void);
```

类型：`FW_TYPE_ROSE / RING / WILLOW / PALM / DOUBLE / HEART`。

### Pde —— 粒子消散与汇聚

```c
void Pde_SetOverlay(void (*DrawFunc)(void));
void Pde_DissipateImage(int16_t X, int16_t Y, uint8_t Width, uint8_t Height, const uint8_t *Image);
void Pde_PlayDigit(uint8_t Digit);                     // 屏幕中央 16×32 大数字
void Pde_ConvergeString(int16_t X, int16_t Y, char *String, uint8_t FontSize,
                        int16_t StartX, int16_t StartY, uint16_t HoldMs);
```

### Type —— 像素凝聚打字

```c
void Type_Assemble(int16_t X, int16_t Y, char *String, uint8_t FontSize,
                   uint8_t Mode, uint16_t SpeedMs);
```

`Mode`：`TYPE_SCAN`（按列扫描）/ `TYPE_RANDOM`（随机点亮，观感像粒子凝聚而成）。

### Popup —— 弹窗与弹幕

```c
void Popup_Show(int16_t X, int16_t Y, char *String);   // 宽度自适应的窗口
void Popup_FillScreen(void);                           // 9 秒祝福弹幕
```

### Roll_Clock —— 滚动时钟

```c
void Roll_Clock_Init(void);
void Roll_Clock_Refresh(void);   // 重同步 RTC 并重画（跨零点后恢复界面）
void Roll_Clock_Run(void);       // 每秒检测一次，变化时滚动
```

---

## 八、实现要点

- **叠加层（Overlay）机制**：粒子动画每帧都会 `OLED_Clear()`，因此日期、分隔线等静态内容必须每帧重绘。`Pde_SetOverlay()` / `Fireworks_SetOverlay()` 注册一个绘制回调，帧循环里先画背景再画粒子，避免背景闪烁。
- **定点运算**：粒子坐标与速度用 Q4 定点（`x16`）表示，避免在 Cortex-M3 上跑浮点，同时保证慢速漂移不丢精度。`Pde.c` 用 `PDE_QBITS`，`Fireworks.c` 用 `FW_FP`。
- **单色屏的“渐隐”**：OLED 没有灰度，粒子寿命末段用 1/2、1/4 分频闪烁模拟透明度衰减（`Pde.c` 中 `Life*5` 比例判断）。
- **局部刷新**：滚动时钟只刷新 `(0,16)-(128,48)` 区域（`OLED_UpdateArea`），并清掉上下 16 像素，帧率高且无整屏闪烁。
- **防重复播放**：触发条件带完整年月日时分；`celebration_done` 保证一次上电只演一场；演出跨过零点后调用 `Roll_Clock_Refresh()`，否则滚动动画会从 23:59:xx 错乱地滚到 00:00:xx。
- **祝福不重样**：`Popup.c` 用 Fisher–Yates “洗牌袋”，一轮 23 条祝福取完才重洗，避免随机重复。
- **字符编码**：工程使用 **GB2312** 字库（`OLED_Data.h` 中 `OLED_CHARSET_GB2312`）。源码中的中文必须是 GB2312/ANSI 编码保存，改成 UTF-8 会显示乱码；且只能显示 `OLED_Data.c` 中已有字模的汉字。

---

## 九、资源占用

最近一次编译（ARMCC 5.06）：

```
Code = 23342    RO-data = 14978    RW-data = 52    ZI-data = 16580
0 Error(s), 0 Warning(s)
```

| 项 | 占用 | 容量 |
|---|---|---|
| Flash（Code + RO + RW） | ≈ 37.5 KB | 64 KB |
| RAM（RW + ZI） | ≈ 16.2 KB | 20 KB |

RAM 余量不大（OLED 显存 1 KB + 两套粒子池），继续加效果时注意栈与全局变量。

---

## 十、常见问题

**屏幕全黑 / 花屏**

- 确认 OLED 为 SSD1306、I2C 地址 `0x78`（部分模块为 `0x7A`，改 `OLED.c` 中 `OLED_WriteCommand/WriteData` 的地址字节）。
- 检查 PB8/PB9 接线与共地；软件 I2C 对杜邦线长度敏感，线太长会丢帧。

**时间不走 / 每次上电都回到 23:59:50**

- LSE 起振失败：检查 32.768 kHz 晶振与负载电容（一般 6~12 pF），`while (RCC_GetFlagStatus(RCC_FLAG_LSERDY) != SET);` 会死等在这里。
- 没装纽扣电池：掉电后备份域丢失，`BKP_DR1` 魔数失效，下次上电会重新初始化时间。

**中文显示成 `?` 或乱码**

- 源文件不是 GB2312 编码，或所用汉字不在 `OLED_Data.c` 字库中。字号也要匹配：`OLED_6X12` 用 12×12 汉字，`OLED_12X24` 用 24×24，`OLED_16X32` 用 32×32。

**演出不触发**

- 检查 RTC 当前时间是否真的走到了 `2026-12-31 23:59:55`；用调试器看 `MyRTC_Time[]`。
- 已经播过一次（`celebration_done = 1`）后不会重播，需复位。

**只想看动画，不想等到跨年**

把 `main()` 里的 `Is_NewYear_Trigger()` 调用临时改成 `1`，或在 `main` 开头直接调用 `NewYear_Fireworks()` / `Pde_ConvergeString()` 等接口做单独调试。

---

## 十一、说明

- OLED 驱动与字库基于**江协科技**（jiangxiekeji.com）的 0.96 寸 OLED 例程，遵循其原始版权说明；`Effect/` 下的四个动画模块为本项目实现。
- 工程仅供学习交流，未附带开源许可证，如需商用请自行确认字库与驱动代码的授权。

---

如果这个项目帮你做出了满意的跨年仪式感，欢迎 Star ⭐