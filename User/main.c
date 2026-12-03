#include "stm32f10x.h"                  // Device header
#include "Delay.h"
#include "OLED.h"
#include "MyRTC.h"
#include "Fireworks.h"
#include "Popup.h"
#include "Roll_Clock.h"
#include "Pde.h"
#include "Type.h"
#include <stdlib.h>                     // srand / rand

/*时钟背景：日期、底部说明文字和两条分隔线*/
/*平时、倒计时和跨年后都使用同一套界面，只有底部文字不同*/
/*同时作为Pde叠加层注册，粒子消散时每帧自动重绘，从而保持可见*/
static void Clock_Face(void)
{
	OLED_ShowNum(34, 0, MyRTC_Time[0], 4, OLED_6X8);   /*年*/
	OLED_ShowChar(58, 0, '-', OLED_6X8);
	OLED_ShowNum(64, 0, MyRTC_Time[1], 2, OLED_6X8);   /*月*/
	OLED_ShowChar(76, 0, '-', OLED_6X8);
	OLED_ShowNum(82, 0, MyRTC_Time[2], 2, OLED_6X8);   /*日*/

	if (MyRTC_Time[0]==2026 && MyRTC_Time[1]==12 && MyRTC_Time[2]==31)
	{
		OLED_ShowString(10, 55, "New Year Countdown", OLED_6X8);   /*跨年前：倒计时提示*/
	}
	else
	{
		OLED_Printf(4, 55, OLED_6X8, "Happy New Year %d", MyRTC_Time[0]);   /*跨年后：新年祝福*/
	}

	OLED_DrawLine(0, 10, 127, 10);
	OLED_DrawLine(0, 53, 127, 53);
}

/*是否到达跨年演出的触发时刻：2026-12-31 23:59:55~59*/
/*这里必须带完整日期判断：原版只判断“秒>54”，复位后2027年任意一分钟的55~59秒都会重播整场演出*/
static uint8_t Is_NewYear_Trigger(void)
{
	return (MyRTC_Time[0]==2026 && MyRTC_Time[1]==12 && MyRTC_Time[2]==31 &&
	        MyRTC_Time[3]==23 && MyRTC_Time[4]==59 && MyRTC_Time[5]>=55);
}

/*跨年烟花秀：连续多发齐射约5秒，画面始终保持密集热闹*/
static void NewYear_Fireworks(void)
{
	uint16_t frame = 0;
	uint16_t totalFrames = (uint16_t)(5000 / FW_FRAME_MS);    /*约5秒的总帧数*/
	uint16_t launchInterval = 16;                              /*每16帧(~560ms)补发一组齐射*/

	Fireworks_Init();
	Fireworks_LaunchBurst(4, FW_TYPE_COUNT);                   /*开场齐射*/

	while (frame < totalFrames)
	{
		if ((frame % launchInterval) == 0)
		{
			uint8_t count = (uint8_t)(4 + (frame / launchInterval) % 3);   /*4~6发交替*/
			if ((frame / launchInterval) % 4 == 3)
				Fireworks_LaunchBurst(count, FW_TYPE_HEART);
			else
				Fireworks_LaunchBurst(count, FW_TYPE_COUNT);
		}
		Fireworks_Update();
		Delay_ms(FW_FRAME_MS);
		frame ++;
	}

	/*5秒到点后，不再补发，让剩余火箭/粒子自然消散完毕*/
	while (Fireworks_Update())
	{
		Delay_ms(FW_FRAME_MS);
	}
}

int main()
{
	static uint8_t celebration_done = 0;     /*跨年动画只播放一次的标志*/

	OLED_Init();
	Roll_Clock_Init();
	Pde_SetOverlay(Clock_Face);              /*注册叠加层，消散时背景文本保持显示*/
	while (1)
	{
		MyRTC_ReadTime();                    /*每轮先读一次RTC，保证下面的判断使用最新时间*/

		/*到点且本次上电还没播过，才播放跨年演出，且只播一次*/
		if (!celebration_done && Is_NewYear_Trigger())
		{
			celebration_done = 1;
			Pde_PlayDigit(5);				//显示5，停留1s，粒子消散退场
			Pde_PlayDigit(4);				//然后是4
			Pde_PlayDigit(3);				//然后是3
			Pde_PlayDigit(2);				//然后是2
			Pde_PlayDigit(1);				//最后是1，全部消散后进入跨年动画

			/*===== 跨年动画：烟花秀 + 文字汇聚 =====*/
			Pde_SetOverlay(0);              /*取消倒计时背景叠加，庆祝阶段不显示倒计时*/
			NewYear_Fireworks();            /*纯5秒烟花秀*/
			OLED_Clear();
			OLED_Update();
			Delay_ms(300);                  /*烟花结束后短暂停顿*/

			/*"2027" 汇聚+消散：4*12=48px，X=(128-48)/2=40，Y=(64-24)/2=20；
			  汇聚起点(64,32)屏幕中心，粒子从中心散布区飞向文字*/
			Pde_ConvergeString(40, 20, "2027", OLED_12X24, 64, 32, 1000);
			Delay_ms(200);

			/*"新年快乐" 汇聚+消散：4*24=96px，X=(128-96)/2=16，Y=20*/
			Pde_ConvergeString(16, 20, "新年快乐", OLED_12X24, 64, 32, 1000);
			Delay_ms(200);

			/*"祝我们" 像素凝聚打字动画：3*24=72px，X=(128-72)/2=28，Y=(64-24)/2=20*/
			OLED_Clear();
			OLED_Update();
			Type_Assemble(28, 20, "祝我们", OLED_12X24, TYPE_RANDOM, 20);
			Delay_ms(1500);

			/*随机弹窗铺满屏幕：用RTC时间播种，每次位置不同*/
			srand((unsigned int)(MyRTC_Time[5] * 1000 + MyRTC_Time[4] * 60 + MyRTC_Time[3]));
			Popup_FillScreen();

			/*演出结束：清屏、重新同步时钟状态，回到2027年的正常走时界面*/
			/*演出跨过了零点，此时Roll_Clock内部还停在演出前的时间，必须先同步再显示，
			  否则会从23:59:5x向00:00:xx做一次错乱的滚动动画*/
			OLED_Clear();
			OLED_Update();
			Pde_SetOverlay(Clock_Face);
			Roll_Clock_Refresh();
			continue;
		}

		/*平时（包括跨年之后的2027年）：日期 + 大号滚动时间，每秒推进一次*/
		Clock_Face();
		OLED_Update();
		Roll_Clock_Run();
	}
}
