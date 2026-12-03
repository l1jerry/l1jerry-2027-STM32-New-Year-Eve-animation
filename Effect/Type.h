#ifndef __TYPE_H
#define __TYPE_H

#include <stdint.h>

/*=========================================================================
 *  OLED 像素凝聚打字动画库
 *  基于 0.96寸 OLED 驱动（128x64，软件 I2C），依赖 OLED.c / Delay.c
 *
 *  工作原理：
 *    - 字符串像打字一样从左到右逐字出现；
 *    - 每个字符不是整个蹦出，而是其字模像素逐个点亮、凝聚成型；
 *    - 实现时先把单字渲染到显存（不刷新屏幕），用 OLED_GetPoint
 *      逐点读回亮像素坐标，再还原该区域，最后按帧逐步点亮；
 *    - 所有操作只发生在当前字符的格子内，已打出的文字及屏幕上
 *      的其它内容保持原样，无需清屏，也不需要背景叠加回调。
 *
 *  两种凝聚方式（Type_Assemble 的 Mode 参数）：
 *    TYPE_SCAN    打印头扫描：字符像素按列从左到右依次点亮
 *    TYPE_RANDOM  像素凝聚：字符像素以随机顺序逐个点亮
 *                 （Pde 粒子消散的逆过程，信号干扰后凝聚成型的观感）
 *
 *  使用示例（放在 main 里，OLED_Init 之后）：
 *      Type_Assemble(16, 16, "2027", OLED_16X32, TYPE_RANDOM, 25);
 *      Type_Assemble(0, 0, "Happy New Year", OLED_8X16, TYPE_SCAN, 40);
 *
 *  备注：字符串编码与 OLED_ShowString 一致，本工程字符集为 GB2312，
 *        可直接显示 OLED_Data.c 中已定义字模的中英文混合字符串。
 *=========================================================================*/

/*凝聚方式参数（Type_Assemble 的 Mode 参数）*/
#define TYPE_SCAN				0		/*打印头扫描：字符像素按列从左到右依次点亮*/
#define TYPE_RANDOM			1		/*像素凝聚：字符像素以随机顺序逐个点亮*/

/**
  * 函    数：像素凝聚打字
  * 参    数：X        字符串左上角的横坐标，屏幕范围：0~127
  * 参    数：Y        字符串左上角的纵坐标，屏幕范围：0~63
  * 参    数：String   要打出的字符串（ASCII 或中文，编码同 OLED_ShowString）
  * 参    数：FontSize 字体大小，取值：
  *                       OLED_6X8 / OLED_6X12 / OLED_8X16 /
  *                       OLED_12X24 / OLED_16X32
  * 参    数：Mode     凝聚方式：TYPE_SCAN（列扫描）/ TYPE_RANDOM（随机凝聚）
  * 参    数：SpeedMs  每一步的间隔时间(ms)
  *                     TYPE_SCAN  ：每列的点亮间隔
  *                     TYPE_RANDOM：每帧的点亮间隔（每帧点亮约 亮点数/字宽 个点）
  *                   数值越大打字越慢，参考取值：20~80
  * 返 回 值：无
  * 说    明：阻塞式播放（内部用 Delay_ms 定时），播完后字符串完整保留在屏幕上
  */
void Type_Assemble(int16_t X, int16_t Y, char *String, uint8_t FontSize,
                   uint8_t Mode, uint16_t SpeedMs);

#endif
