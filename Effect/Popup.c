#include "stm32f10x.h"
#include "OLED.h"
#include "Delay.h"
#include "Popup.h"
#include <stdlib.h>

/*============================== 祝福语列表 ==============================*/
/* 在此数组中增改祝福语，Popup_FillScreen 会随机选取。
   所有祝福语均使用 OLED_CF12x12 中已有的汉字，共4字。 */
static char *Popup_Blessings[] = {
	"岁岁安康",
	"福启新岁",
	"喜乐长安",
	"吉庆有余",
	"顺遂无忧",
	"前程似锦",
	"步步高升",
	"青云直上",
	"学有所成",
	"大展宏图",
	"蒸蒸日上",
	"财源广进",
	"金玉满堂",
	"纳福迎祥",
	"富贵安康",
	"生意兴隆",
	"财福双收",
	"平安喜乐",
	"阖家欢畅",
	"暖意常伴",
	"笑口常开",
	"福气盈门",
	"四季皆安",
};

#define POPUP_BLESSING_COUNT  (sizeof(Popup_Blessings) / sizeof(Popup_Blessings[0]))

/*============================== 弹窗样式参数 ==============================*/
#define POPUP_TITLE_H    4      /*标题栏高度*/
#define POPUP_PADDING    2      /*文字左右内边距*/
#define POPUP_FONT       OLED_6X12

/* 计算字符串显示宽度（中文12px，ASCII 12px，基于 OLED_6X12）*/
static uint16_t Popup_StringWidth(char *String)
{
	uint16_t w = 0;
	while (*String)
	{
		if ((uint8_t)*String < 0x80) { w += 12; String ++; }
		else
		{
			w += 12;
#ifdef OLED_CHARSET_GB2312
			String += 2;          /*GB2312：每个汉字 2 字节*/
#endif
#ifdef OLED_CHARSET_UTF8
			String += 3;          /*UTF-8：常用汉字 3 字节*/
#endif
		}
	}
	return w;
}

/*============================== 祝福随机袋（Shuffle Bag，降低出重率）==============================*/
/* 将所有祝福索引打乱成一个"袋子"，每次顺序取下一个，取完重新打乱。
   保证连续 POPUP_BLESSING_COUNT 次抽取不重复，大幅降低同屏/连续出重概率。*/
static uint8_t  blessingBag[POPUP_BLESSING_COUNT];
static uint8_t  bagPos;

/* Fisher-Yates 打乱袋子并重置指针到开头*/
static void Bag_Shuffle(void)
{
	uint8_t i, j, tmp;
	for (i = POPUP_BLESSING_COUNT - 1; i > 0; i --)
	{
		j = (uint8_t)(rand() % (i + 1));
		tmp = blessingBag[i];
		blessingBag[i] = blessingBag[j];
		blessingBag[j] = tmp;
	}
	bagPos = 0;
}

/* 初始化袋子：填充 0~N-1 并打乱*/
static void Bag_Init(void)
{
	uint8_t i;
	for (i = 0; i < POPUP_BLESSING_COUNT; i ++)
	{
		blessingBag[i] = i;
	}
	Bag_Shuffle();
}

/* 从袋中取下一个祝福索引（保证连续一整袋不重复，用完自动重洗）*/
static uint8_t Bag_NextIndex(void)
{
	uint8_t idx = blessingBag[bagPos];
	bagPos ++;
	if (bagPos >= POPUP_BLESSING_COUNT)
	{
		Bag_Shuffle();
	}
	return idx;
}

/**
  * 函    数：绘制单个弹窗
  * 说    明：外框 + 实心标题栏 + 文字，宽度自适应内容
  */
void Popup_Show(int16_t X, int16_t Y, char *String)
{
	uint16_t textW = Popup_StringWidth(String);
	uint8_t  boxW  = (uint8_t)(textW + POPUP_PADDING * 2);
	uint8_t  boxH  = (uint8_t)(POPUP_TITLE_H + 12);    /*标题栏 + 文字高度(12px)*/

	OLED_DrawRectangle(X, Y, boxW, boxH, OLED_UNFILLED);   /*外框*/
	OLED_DrawRectangle(X, Y, boxW, POPUP_TITLE_H, OLED_FILLED);  /*标题栏*/
	OLED_ShowString(X + POPUP_PADDING, Y + POPUP_TITLE_H, String, POPUP_FONT);

	OLED_Update();
}

/*============================== 弹幕滚动参数 ==============================*/
#define DANMAKU_TRACKS      5     /*水平轨道数（每轨道高12px，5*12=60，底部留4px）*/
#define DANMAKU_TRACK_H     12    /*每条轨道高度（对应OLED_6X12字体，中文12x12）*/
#define DANMAKU_COUNT       10    /*同屏弹幕数（每轨道2条）*/
#define DANMAKU_GAP         40    /*同轨道前后弹幕最小间距(px)，避免重叠*/
#define DANMAKU_FRAMES      600   /*总帧数，每帧15ms -> 约9秒*/
#define DANMAKU_FRAME_MS    15    /*每帧间隔(ms)*/
#define DANMAKU_RESPAWN_FRAMES  280  /*到此帧数后停止从右侧生成新弹幕，剩余帧全部滑出留白*/

/*单条弹幕状态*/
typedef struct {
	char    *text;     /*祝福语指针*/
	int16_t  x;        /*当前横坐标（允许为负或超出屏幕，出屏后从右侧重新进入）*/
	uint8_t  track;    /*所在轨道 0~DANMAKU_TRACKS-1*/
	uint8_t  speed;    /*每帧左移像素数（1或2，制造错落感）*/
} Danmaku_t;

/**
  * 函    数：弹幕滚动铺满屏幕动画
  * 说    明：
  *   多条祝福语分成5条水平轨道，从右往左滚动，互不重叠。
  *   前 DANMAKU_RESPAWN_FRAMES 帧弹幕移出左侧后会从右侧重新进入，
  *   之后停止生成，所有弹幕陆续从左侧滑出，动画结束时屏幕为空白。
  */
void Popup_FillScreen(void)
{
	Danmaku_t dmk[DANMAKU_COUNT];
	uint16_t  i, frame;
	uint16_t  textW;
	int16_t   xStart;

	OLED_Clear();
	OLED_Update();

	Bag_Init();   /*初始化祝福随机袋，保证连续抽取不重复*/

	/*初始化10条弹幕：轮流分配到5个轨道，每轨道2条，错开起始位置*/
	for (i = 0; i < DANMAKU_COUNT; i ++)
	{
		dmk[i].track = i % DANMAKU_TRACKS;
		dmk[i].text  = Popup_Blessings[Bag_NextIndex()];
		dmk[i].speed = (dmk[i].track & 1) ? 2 : 1;   /*奇数轨道快，偶数轨道慢*/

		/*每轨道第1条从屏幕右边缘开始，第2条再往后错开一个字宽+间距*/
		textW  = Popup_StringWidth(dmk[i].text);
		xStart = 128 + (i / DANMAKU_TRACKS) * (textW + DANMAKU_GAP);
		dmk[i].x = xStart;
	}

	/*逐帧滚动*/
	for (frame = 0; frame < DANMAKU_FRAMES; frame ++)
	{
		OLED_Clear();

		for (i = 0; i < DANMAKU_COUNT; i ++)
		{
			/*左移*/
			dmk[i].x -= dmk[i].speed;

			/*完全移出左侧后，从右侧重新进入并换一句祝福（仅在前360帧内循环）*/
			textW = Popup_StringWidth(dmk[i].text);
			if (dmk[i].x + (int16_t)textW <= 0)   /*刚好完全移出屏幕即触发重生成*/
			{
				if (frame < DANMAKU_RESPAWN_FRAMES)
				{
					dmk[i].text = Popup_Blessings[Bag_NextIndex()];   /*从随机袋取，保证不重复*/
					textW = Popup_StringWidth(dmk[i].text);
					dmk[i].x = 128 + (rand() % DANMAKU_GAP);   /*随机错开入场时机*/
				}
				/*超过重生成帧数后不再复活，弹幕保持在屏幕外，最终全部滑出留白*/
			}

			/*绘制：轨道y = track * 12，直接显示文字不加边框，清爽不杂乱*/
			OLED_ShowString(dmk[i].x, (int16_t)(dmk[i].track * DANMAKU_TRACK_H),
			                dmk[i].text, POPUP_FONT);
		}

		OLED_Update();
		Delay_ms(DANMAKU_FRAME_MS);
	}
}
