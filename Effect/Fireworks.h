#ifndef __FIREWORKS_H
#define __FIREWORKS_H

#include <stdint.h>

/*=========================================================================
 *  OLED 烟花动画库
 *  基于 0.96寸 OLED 驱动（128x64，软件 I2C），依赖 OLED.c / Delay.c
 *
 *  工作原理：
 *    - 使用一个粒子池模拟烟花，每发烟花先由一个“火箭”从屏幕底部升空，
 *      到达设定高度后在顶点爆炸成若干粒子；
 *    - 粒子带速度、重力、寿命，每帧做一次简单的定点积分，
 *      因此不同参数组合即可呈现出不同形态的烟花；
 *    - Fireworks_Update() 每调用一次 = 显示一帧，函数内部会自动
 *      清屏、绘制、刷新 OLED，因此直接在循环里调用即可。
 *
 *  使用示例（放在 main 里）：
 *      OLED_Init();
 *      Fireworks_Init();
 *      Fireworks_Demo();        // 依次演示所有烟花
 *   或：
 *      Fireworks_Play(FW_TYPE_HEART);   // 只放一发“心型”烟花
 *   或手动驱动：
 *      Fireworks_Launch(64, 20, FW_TYPE_RING);
 *      while (Fireworks_Update()) { Delay_ms(FW_FRAME_MS); }
 *=========================================================================*/

/*烟花类型*/
#define FW_TYPE_ROSE        0   /*玫瑰型：均匀散开，末端闪烁*/
#define FW_TYPE_RING        1   /*圆环型：规则的扩张圆环*/
#define FW_TYPE_WILLOW      2   /*垂柳型：向上散开后受重力下垂，带拖尾*/
#define FW_TYPE_PALM        3   /*棕榈型：粗壮的放射线条*/
#define FW_TYPE_DOUBLE      4   /*双层型：内外两层，寿命不同*/
#define FW_TYPE_HEART       5   /*心型：沿心形轮廓散开*/
#define FW_TYPE_COUNT       6   /*烟花类型总数*/

/*播放时每一帧的间隔时间(ms)，约 28fps*/
#define FW_FRAME_MS         35

/**
  * 函    数：烟花库初始化
  * 参    数：无
  * 返 回 值：无
  * 说    明：使用前调用一次（建议紧跟在 OLED_Init 之后），会清空粒子池
  *           注意：本函数不会清除已注册的叠加绘制函数
  */
void Fireworks_Init(void);

/**
  * 函    数：设置叠加绘制函数（可选）
  * 参    数：DrawFunc 用户自定义的绘制函数，每帧在烟花绘制完成后被自动调用
  *                   传入 0 可取消叠加
  * 返 回 值：无
  * 说    明：注册后，Fireworks_Update 每帧的流程变为：
  *             清屏 -> 画火箭/粒子 -> 调用 DrawFunc 叠加文字等内容 -> 刷新 OLED
  *           因此阻塞式的 Fireworks_Play / Fireworks_PlayBurst 也能同时显示文字；
  *           由于 DrawFunc 在烟花之后绘制，文字会叠加在烟花之上（更清晰）
  */
void Fireworks_SetOverlay(void (*DrawFunc)(void));

/**
  * 函    数：发射一发烟花
  * 参    数：X 爆炸中心的横坐标，范围：0~127
  * 参    数：Y 爆炸中心的纵坐标，范围：0~63
  * 参    数：Type 烟花类型，取值 FW_TYPE_xxx
  * 返 回 值：无
  * 说    明：调用后需持续调用 Fireworks_Update 才会播放动画
  *           支持多枚火箭同时升空，连续多次调用即可实现齐射
  *           （同时升空的火箭数量上限见 Fireworks.c 中 FW_MAX_ROCKET）
  */
void Fireworks_Launch(int16_t X, int16_t Y, uint8_t Type);

/**
  * 函    数：一次性齐射多枚烟花（同时升空）
  * 参    数：Count 本次齐射的火箭数量
  * 参    数：Type  烟花类型，取值 FW_TYPE_xxx
  *                 若传入 >= FW_TYPE_COUNT 的值，则每一发随机类型
  * 返 回 值：无
  * 说    明：每枚火箭使用随机爆炸位置，调用后需持续调用 Fireworks_Update
  */
void Fireworks_LaunchBurst(uint8_t Count, uint8_t Type);

/**
  * 函    数：处理一帧烟花动画并刷新 OLED
  * 参    数：无
  * 返 回 值：1=动画尚未结束，0=本轮动画已结束
  * 说    明：函数内部会先清屏，再绘制火箭/粒子，最后调用 OLED_Update
  */
uint8_t Fireworks_Update(void);

/**
  * 函    数：播放一发指定类型的烟花（阻塞）
  * 参    数：Type 烟花类型，取值 FW_TYPE_xxx
  * 返 回 值：无
  * 说    明：内部自动选择随机位置，播放完毕后再返回
  */
void Fireworks_Play(uint8_t Type);

/**
  * 函    数：播放一发随机类型的烟花（阻塞）
  * 参    数：无
  * 返 回 值：无
  */
void Fireworks_PlayRandom(void);

/**
  * 函    数：齐射多枚随机类型烟花（阻塞）
  * 参    数：Count 齐射数量
  * 返 回 值：无
  * 说    明：同时发射 Count 枚随机类型烟花，全部播放完毕后再返回
  */
void Fireworks_PlayBurst(uint8_t Count);

/**
  * 函    数：依次演示全部烟花类型（阻塞）
  * 参    数：无
  * 返 回 值：无
  * 说    明：每种类型依次播放一发，全部播完后返回
  */
void Fireworks_Demo(void);

/**
  * 函    数：无限循环播放随机烟花（不返回）
  * 参    数：无
  * 返 回 值：无
  */
void Fireworks_ShowForever(void);

#endif
