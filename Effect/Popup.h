#ifndef __POPUP_H
#define __POPUP_H

#include <stdint.h>

/**
  * 函    数：在指定位置绘制一个弹窗
  * 参    数：X,Y    弹窗左上角坐标
  * 参    数：String 弹窗显示的字符串（中文/ASCII）
  * 返 回 值：无
  * 说    明：弹窗宽度自适应文字，高度=标题栏4px+文字16px=20px
  */
void Popup_Show(int16_t X, int16_t Y, char *String);

/**
  * 函    数：弹幕滚动铺满屏幕动画
  * 参    数：无
  * 返 回 值：无
  * 说    明：多条祝福语分成4条水平轨道，从右往左滚动，互不重叠。
  *           弹幕移出左侧后自动从右侧重新进入并随机更换祝福语，
  *           持续约9秒后停止，屏幕保留最终画面。
  *           祝福语列表定义在 Popup.c 顶部的 Popup_Blessings 数组，
  *           修改数组即可更换/增减祝福内容。
  */
void Popup_FillScreen(void);

#endif
