/***************************************************************************************
  * 程序名称：OLED粒子消散退场动画库
  * 说    明：基于江协科技 0.96寸OLED驱动（128x64，软件I2C）编写
  *           先完整显示字模图像并停留1s，随后按取模数据逐点生成粒子，
  *           每个粒子向四周扩散、分频闪烁渐隐，最终全部消失
  * 依赖文件：OLED.c / OLED.h / Delay.c / Delay.h
  ***************************************************************************************/

#include "stm32f10x.h"
#include "OLED.h"
#include "Delay.h"
#include "Pde.h"
#include <string.h>

/*=========================== 参数宏定义 ===========================*/

#define PDE_FRAME_MS       15          /*每帧间隔时间(ms)*/
#define PDE_HOLD_MS        300         /*完整图像停留时间(ms)*/
#define PDE_GAP_MS         200         /*消散结束后的空白间隔(ms)*/
#define PDE_QBITS          4           /*Q4定点：实际像素坐标×16*/

#define PDE_MAX_PARTICLE   512         /*粒子池容量（16x32大数字亮点约250~350个）*/

/*消散运动模型参数（已在数字5上验证，移植后只复用、不改动）*/
#define PDE_RAND_SPREAD    120         /*随机扰动区间宽度（±60）*/
#define PDE_RAND_OFFSET    60          /*随机扰动偏移*/
#define PDE_RADIAL_K       3           /*径向速度系数：离中心越远飞散越快*/
#define PDE_LIFE_MIN       22          /*最小寿命（帧）*/
#define PDE_LIFE_SPAN      12          /*寿命随机跨度：22~33帧*/

/*=========================== 数据结构 ===========================*/

/*单个粒子（共16字节）*/
typedef struct
{
	int16_t X;          /*当前X坐标，Q4定点数（实际像素×16）*/
	int16_t Y;          /*当前Y坐标，Q4定点数*/
	int16_t Vx;         /*每帧X方向速度，Q4定点数*/
	int16_t Vy;         /*每帧Y方向速度*/
	int16_t Tx;         /*目标X坐标，Q4定点数（汇聚动画用）*/
	int16_t Ty;         /*目标Y坐标，Q4定点数（汇聚动画用）*/
	uint8_t Life;       /*剩余生命（帧）；汇聚阶段=剩余到达帧数，消散阶段=剩余寿命*/
	uint8_t MaxLife;    /*总生命（帧）*/
} Pde_Particle;

/*=========================== 内部变量 ===========================*/

static Pde_Particle pde_pool[PDE_MAX_PARTICLE];   /*粒子池（全局静态，不占栈空间）*/
static uint16_t     pde_count = 0;                /*本次动画实际粒子数*/
static uint32_t     pde_seed = 0x20261009u;       /*随机数种子（跨次数持续演变，每次轨迹不同）*/
static void (*pde_overlay)(void) = 0;             /*用户注册的叠加绘制函数，0表示未注册*/

/*=========================== 随机数 ===========================*/

/**
  * 函    数：伪随机数（xorshift32）
  * 返 回 值：0~255的伪随机数
  */
static uint8_t Pde_Rand(void)
{
	uint32_t s = pde_seed;
	s ^= s << 13;
	s ^= s >> 17;
	s ^= s << 5;
	pde_seed = s;
	return (uint8_t)(s & 0xFFu);
}

/*=========================== 粒子生成 ===========================*/

/**
  * 函    数：按字模数据逐点提取亮像素，生成向四周扩散的粒子
  * 参    数：X,Y    图像左上角屏幕坐标
  * 参    数：Width  字模宽度
  * 参    数：Height 字模高度
  * 参    数：Image  字模数据（纵向8点/字节，低位在上，先列后页）
  * 说    明：运动方向 = 背离图像中心的径向方向(PDE_RADIAL_K倍) + ±60随机扰动
  *           速度和寿命均带随机区间，使粒子错峰消散，避免整齐平移
  */
static void Pde_Create(int16_t X, int16_t Y, uint8_t Width, uint8_t Height, const uint8_t *Image)
{
	uint8_t Page, Col, Bit, PageCount, Data;
	int16_t LocalY, Cx, Cy, Dx, Dy, Vx, Vy;
	Pde_Particle *p;
	/*字模中心列，16x32字模为8*/
	Cx = Width / 2;             /*字模中心列，16x32字模为8*/
	Cy = Height / 2;            /*字模中心行，16x32字模为16*/
	PageCount = (Height - 1) / 8 + 1;   /*字模占用的页数（向上取整）*/
	pde_count = 0;

	for (Page = 0; Page < PageCount; Page ++)
	{
		for (Col = 0; Col < Width; Col ++)
		{
			Data = Image[Page * Width + Col];    /*字模索引：页×宽+列*/
			for (Bit = 0; Bit < 8; Bit ++)
			{
				LocalY = Page * 8 + Bit;
				if (LocalY >= Height)            /*最后一页不足8像素时丢弃越界位*/
				{
					break;
				}
				if (Data & (0x01 << Bit))        /*该位为1，说明此像素点被点亮*/
				{
					if (pde_count >= PDE_MAX_PARTICLE)
					{
						return;
					}
					p = &pde_pool[pde_count];

					/*初始位置 = 字模亮像素对应的屏幕坐标，转Q4定点*/
					p->X = (int16_t)(X + Col) << PDE_QBITS;
					p->Y = (int16_t)(Y + LocalY) << PDE_QBITS;

					/*背离字模中心的径向分量 + 随机扰动*/
					Dx = (int16_t)Col - Cx;
					Dy = LocalY - Cy;
					Vx = (int16_t)((uint16_t)Pde_Rand() * PDE_RAND_SPREAD / 256 - PDE_RAND_OFFSET)
					     + Dx * PDE_RADIAL_K;
					Vy = (int16_t)((uint16_t)Pde_Rand() * PDE_RAND_SPREAD / 256 - PDE_RAND_OFFSET)
					     + Dy * PDE_RADIAL_K;
					p->Vx = Vx;
					p->Vy = Vy;

					/*寿命28~43帧随机，粒子错峰消失*/
					p->MaxLife = PDE_LIFE_MIN + Pde_Rand() % PDE_LIFE_SPAN;
					p->Life = p->MaxLife;
					p->Tx = 0;
					p->Ty = 0;

					pde_count ++;
				}
			}
		}
	}
}

/*=========================== 帧更新 ===========================*/

/**
  * 函    数：渲染并推进一帧粒子动画
  * 参    数：Frame 当前帧序号（用于闪烁相位）
  * 返 回 值：1：仍有粒子存活；0：全部消散完毕
  * 说    明：单色OLED无灰度，生命前60%常亮，20%~60%以50%概率闪烁，
  *           最后20%以25%概率稀疏闪烁，模拟粒子渐隐
  */
static uint8_t Pde_UpdateFrame(uint8_t Frame)
{
	uint16_t i;
	uint8_t Alive = 0;
	Pde_Particle *p;

	OLED_Clear();                           /*每帧先清空显存*/
	if (pde_overlay != 0)                   /*先绘制叠加层（静态背景）*/
	{
		pde_overlay();
	}
	for (i = 0; i < pde_count; i ++)
	{
		p = &pde_pool[i];
		if (p->Life > 0)
		{
			Alive = 1;

			/*渐隐：前60%生命常亮；中段50%闪烁；末段25%闪烁*/
			if (p->Life * 5 >= p->MaxLife * 3 ||
				(p->Life * 5 >= p->MaxLife && ((Frame + i) & 0x01) == 0) ||
				(p->Life * 5 <  p->MaxLife && ((Frame + i) & 0x03) == 0))
			{
				OLED_DrawPoint(p->X >> PDE_QBITS, p->Y >> PDE_QBITS);  /*Q4换算回像素坐标*/
			}

			/*位置推进，飞出屏幕的点由OLED_DrawPoint自动裁剪*/
			p->X += p->Vx;
			p->Y += p->Vy;
			p->Life --;
		}
	}
	OLED_Update();                          /*整屏刷新到OLED硬件*/

	return Alive;
}

/*=========================== 对外接口 ===========================*/

/**
  * 函    数：设置叠加绘制函数（可选）
  * 参    数：DrawFunc 每帧重绘的静态内容函数，传入 0 可取消叠加
  * 返 回 值：无
  * 说    明：因每帧都会清屏，屏幕上的静态文字必须每帧重绘才能保持显示；
  *           叠加层在粒子之前绘制，作为静态背景，数字与粒子叠加在其上
  */
void Pde_SetOverlay(void (*DrawFunc)(void))
{
	pde_overlay = DrawFunc;
}

/**
  * 函    数：字模图像粒子消散退场
  */
void Pde_DissipateImage(int16_t X, int16_t Y, uint8_t Width, uint8_t Height, const uint8_t *Image)
{
	uint8_t Frame = 0;
	uint8_t Alive;

	OLED_Clear();
	if (pde_overlay != 0)                   /*先绘制叠加层（静态背景）*/
	{
		pde_overlay();
	}
	OLED_ShowImage(X, Y, Width, Height, Image);
	OLED_Update();
	Delay_ms(PDE_HOLD_MS);                  /*完整图像停留1s*/

	Pde_Create(X, Y, Width, Height, Image); /*按取模数据逐点生成粒子*/
	do
	{
		Alive = Pde_UpdateFrame(Frame);     /*第0帧粒子在原位，图像保持完整，随后开始扩散*/
		Delay_ms(PDE_FRAME_MS);
		Frame ++;
	} while (Alive);

	OLED_Clear();                           /*消散结束，清屏*/
	if (pde_overlay != 0)                   /*保留叠加层，使背景在数字间隔期间不闪烁*/
	{
		pde_overlay();
	}
	OLED_Update();
	Delay_ms(PDE_GAP_MS);
}

/*大数字统一布局：128x64 屏幕居中，16x32 字模，左上角 (56,16)
  字模直接复用 OLED_F16x32 中对应的数字字模，索引为 '0'+Digit-' ' */
void Pde_PlayDigit(uint8_t Digit)
{
	if (Digit > 9) return;                              /*参数保护：仅接受 0~9*/
	Pde_DissipateImage(56, 16, 16, 32, OLED_F16x32['0' + Digit - ' ']);
}

/*=========================== 粒子汇聚动画 ===========================*/

/**
  * 函    数：根据字体大小获取单个字符的字模数据与尺寸
  * 参    数：String   字符串当前指针（ASCII 或中文首字节，编码由 OLED_CHARSET_* 决定）
  * 参    数：FontSize 字体大小
  * 参    数：OutW     输出：字符宽度
  * 参    数：OutH     输出：字符高度
  * 参    数：OutLen   输出：该字符在字符串中占用的字节数
  * 返 回 值：字模数据指针；未找到返回 0
  */
static const uint8_t *Pde_GetGlyph(char *String, uint8_t FontSize,
                                   uint8_t *OutW, uint8_t *OutH, uint8_t *OutLen)
{
	char single[4] = {0, 0, 0, 0};
	uint16_t idx;

	if ((uint8_t)String[0] < 0x80)
	{
		/*ASCII 字符*/
		*OutLen = 1;
		single[0] = String[0];
		switch (FontSize)
		{
			case OLED_6X8:   *OutW = 6;  *OutH = 8;  return OLED_F6x8[(uint8_t)String[0] - ' '];
			case OLED_8X16:  *OutW = 8;  *OutH = 16; return OLED_F8x16[(uint8_t)String[0] - ' '];
			case OLED_12X24: *OutW = 12; *OutH = 24; return OLED_F12x24[(uint8_t)String[0] - ' '];
			case OLED_16X32: *OutW = 16; *OutH = 32; return OLED_F16x32[(uint8_t)String[0] - ' '];
			default:         return 0;     /*OLED_6X12 无ASCII字库*/
		}
	}
	else
	{
#ifdef OLED_CHARSET_GB2312
		/*GB2312 中文（2字节）*/
		*OutLen = 2;
		single[0] = String[0];
		single[1] = String[1];
		single[2] = '\0';
#endif
#ifdef OLED_CHARSET_UTF8
		/*UTF-8 中文（3字节）*/
		*OutLen = 3;
		single[0] = String[0];
		single[1] = String[1];
		single[2] = String[2];
		single[3] = '\0';
#endif
		switch (FontSize)
		{
			case OLED_6X12:
			{
				*OutW = 12; *OutH = 12;
				for (idx = 0; strcmp(OLED_CF12x12[idx].Index, "") != 0; idx ++)
					if (strcmp(OLED_CF12x12[idx].Index, single) == 0) return OLED_CF12x12[idx].Data;
				return OLED_CF12x12[idx].Data;
			}
			case OLED_8X16:
			{
				*OutW = 16; *OutH = 16;
				for (idx = 0; strcmp(OLED_CF16x16[idx].Index, "") != 0; idx ++)
					if (strcmp(OLED_CF16x16[idx].Index, single) == 0) return OLED_CF16x16[idx].Data;
				return OLED_CF16x16[idx].Data;
			}
			case OLED_12X24:
			{
				*OutW = 24; *OutH = 24;
				for (idx = 0; strcmp(OLED_CF24x24[idx].Index, "") != 0; idx ++)
					if (strcmp(OLED_CF24x24[idx].Index, single) == 0) return OLED_CF24x24[idx].Data;
				return OLED_CF24x24[idx].Data;
			}
			case OLED_16X32:
			{
				*OutW = 32; *OutH = 32;
				for (idx = 0; strcmp(OLED_CF32x32[idx].Index, "") != 0; idx ++)
					if (strcmp(OLED_CF32x32[idx].Index, single) == 0) return OLED_CF32x32[idx].Data;
				return OLED_CF32x32[idx].Data;
			}
			default:
			{
				*OutW = 16; *OutH = 16;
				for (idx = 0; strcmp(OLED_CF16x16[idx].Index, "") != 0; idx ++)
					if (strcmp(OLED_CF16x16[idx].Index, single) == 0) return OLED_CF16x16[idx].Data;
				return OLED_CF16x16[idx].Data;
			}
		}
	}
}

/**
  * 函    数：粒子汇聚成文字动画（汇聚 -> 停留 -> 消散）
  */
void Pde_ConvergeString(int16_t X, int16_t Y, char *String, uint8_t FontSize,
                        int16_t StartX, int16_t StartY, uint16_t HoldMs)
{
	uint16_t i;
	int16_t  curX = X;
	uint8_t  alive, page, col, bit, pageCount, data, w, h, chLen, frames;
	int16_t  localY, sx, sy;
	const uint8_t *img;
	Pde_Particle *p;
	uint8_t  overflow = 0;

	pde_count = 0;

	/*遍历字符串，逐字符提取亮像素作为汇聚目标*/
	while (*String && !overflow)
	{
		img = Pde_GetGlyph(String, FontSize, &w, &h, &chLen);
		if (img)
		{
			pageCount = (h - 1) / 8 + 1;
			for (page = 0; page < pageCount && !overflow; page ++)
			{
				for (col = 0; col < w && !overflow; col ++)
				{
					data = img[page * w + col];
					for (bit = 0; bit < 8; bit ++)
					{
						localY = page * 8 + bit;
						if (localY >= h) break;
						if (data & (0x01 << bit))
						{
							if (pde_count >= PDE_MAX_PARTICLE)
							{
								overflow = 1;
								break;
							}
							p = &pde_pool[pde_count];

							/*目标位置 = 文字中的亮像素坐标*/
							p->Tx = (int16_t)((curX + col) << PDE_QBITS);
							p->Ty = (int16_t)((Y + localY) << PDE_QBITS);

							/*起点 = 爆炸中心附近大范围随机散布，模拟爆炸粒子*/
							sx = StartX + (int16_t)(Pde_Rand() % 100 - 50);
							sy = StartY + (int16_t)(Pde_Rand() % 50 - 25);
							p->X = (int16_t)(sx << PDE_QBITS);
							p->Y = (int16_t)(sy << PDE_QBITS);

							/*每粒子 14~27 帧到达目标，错峰汇聚*/
							frames = (uint8_t)(14 + Pde_Rand() % 14);
							p->Life = frames;
							p->MaxLife = frames;
							p->Vx = (int16_t)((p->Tx - p->X) / frames);
							p->Vy = (int16_t)((p->Ty - p->Y) / frames);

							pde_count ++;
						}
					}
				}
			}
		}
		curX += w;
		String += chLen;
	}

	if (pde_count == 0) return;

	/*========== 阶段1：粒子向目标汇聚 ==========*/
	do
	{
		alive = 0;
		OLED_Clear();
		if (pde_overlay) pde_overlay();
		for (i = 0; i < pde_count; i ++)
		{
			p = &pde_pool[i];
			if (p->Life > 0)
			{
				alive = 1;
				p->X += p->Vx;
				p->Y += p->Vy;
				p->Life --;
				if (p->Life == 0)          /*到达目标，吸附到目标像素*/
				{
					p->X = p->Tx;
					p->Y = p->Ty;
				}
			}
			OLED_DrawPoint(p->X >> PDE_QBITS, p->Y >> PDE_QBITS);
		}
		OLED_Update();
		Delay_ms(PDE_FRAME_MS);
	} while (alive);

	/*========== 阶段2：文字完整停留 ==========*/
	OLED_Clear();
	if (pde_overlay) pde_overlay();
	for (i = 0; i < pde_count; i ++)
	{
		p = &pde_pool[i];
		OLED_DrawPoint(p->X >> PDE_QBITS, p->Y >> PDE_QBITS);
	}
	OLED_Update();
	Delay_ms(HoldMs);

	/*========== 阶段3：粒子向四周消散退场 ==========*/
	for (i = 0; i < pde_count; i ++)
	{
		p = &pde_pool[i];
		p->Vx = (int16_t)((uint16_t)Pde_Rand() * PDE_RAND_SPREAD / 256 - PDE_RAND_OFFSET);
		p->Vy = (int16_t)((uint16_t)Pde_Rand() * PDE_RAND_SPREAD / 256 - PDE_RAND_OFFSET);
		p->MaxLife = PDE_LIFE_MIN + Pde_Rand() % PDE_LIFE_SPAN;
		p->Life = p->MaxLife;
	}
	while (Pde_UpdateFrame(0))
	{
		Delay_ms(PDE_FRAME_MS);
	}

	/*消散结束，清屏并保留叠加层*/
	OLED_Clear();
	if (pde_overlay) pde_overlay();
	OLED_Update();
}
