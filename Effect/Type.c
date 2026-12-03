/***************************************************************************************
  * 程序名称：OLED像素凝聚打字动画库
  * 说    明：基于江协科技 0.96寸OLED驱动（128x64，软件I2C）编写
  *           字符串从左到右逐字出现，每个字符的字模像素逐步点亮、凝聚成型。
  *           先将单字渲染到显存（不刷新硬件），用OLED_GetPoint逐点读回亮像素，
  *           再将该区域还原，最后按帧逐步点亮，局部刷新。
  *           只操作当前字符格子区域，已打出的文字及其它屏幕内容保持原样。
  * 依赖文件：OLED.c / OLED.h / Delay.c / Delay.h
  ***************************************************************************************/

#include "stm32f10x.h"
#include "OLED.h"
#include "Delay.h"
#include "Type.h"

/*=========================== 参数宏定义 ===========================*/

#define TYPE_GAP_MS         30          /*每个字符凝聚完成后的短暂停顿(ms)，模拟打字节拍*/
#define TYPE_MAX_GLYPH      (32 * 32)   /*单字最大像素数（32x32中文）*/
#define TYPE_MAP_SIZE       (TYPE_MAX_GLYPH / 8) /*压缩位图大小(字节)*/

/*=========================== 内部变量 ===========================*/

static uint16_t type_order[TYPE_MAX_GLYPH];  /*本字模全部亮像素的线性序号（Row*W+Col）*/
static uint8_t  type_bg[TYPE_MAP_SIZE];      /*字模区域绘制前的背景快照（压缩位图）*/
static uint8_t  type_glyph[TYPE_MAP_SIZE];   /*字模亮像素掩码（压缩位图）*/
static uint32_t type_seed = 0x20270101u;     /*伪随机种子（跨字符持续演变）*/

/*=========================== 随机数 ===========================*/

/**
  * 函    数：伪随机数（xorshift32）
  * 返 回 值：32位伪随机数
  */
static uint32_t Type_Rand(void)
{
	uint32_t s = type_seed;
	s ^= s << 13;
	s ^= s >> 17;
	s ^= s << 5;
	type_seed = s;
	return s;
}

/*=========================== 压缩位图工具 ===========================*/

/**
  * 函    数：读取压缩位图的指定位
  */
static uint8_t Type_BitGet(const uint8_t *Map, uint16_t Index)
{
	return (Map[Index >> 3] >> (Index & 7)) & 0x01;
}

/**
  * 函    数：置位压缩位图的指定位
  */
static void Type_BitSet(uint8_t *Map, uint16_t Index)
{
	Map[Index >> 3] |= 0x01 << (Index & 7);
}

/*=========================== 单字符尺寸 ===========================*/

/**
  * 函    数：按OLED_ShowString的排版规则，解析单个字符所占格子的宽高
  * 参    数：Single   已提取好的单字符字符串（末尾带'\0'）
  * 参    数：Length   字符字节数，1：ASCII；其余：中文
  * 参    数：FontSize 字体大小
  * 参    数：Width    输出，字符格子宽度
  * 参    数：Height   输出，字符格子高度
  * 返 回 值：1：尺寸合法；0：字体参数非法，应跳过此字符
  * 说    明：宽高规则必须与OLED_ShowString完全一致：
  *             - ASCII的OLED_6X12显示12x12默认图形；
  *             - 中文按字体对应16x16/24x24/32x32/12x12；
  *             - OLED_6X8字体的中文显示6x8的'?'。
  */
static uint8_t Type_GlyphSize(char *Single, uint8_t Length, uint8_t FontSize,
                              uint8_t *Width, uint8_t *Height)
{
	if (Length == 1)                    /*单字节字符（ASCII）*/
	{
		if (FontSize == OLED_6X12)
		{
			*Width = 12;
			*Height = 12;
		}
		else
		{
			*Width = FontSize;
			if (FontSize == OLED_6X8)       {*Height = 8;}
			else if (FontSize == OLED_8X16) {*Height = 16;}
			else if (FontSize == OLED_12X24){*Height = 24;}
			else if (FontSize == OLED_16X32){*Height = 32;}
			else {return 0;}
		}
	}
	else                                /*多字节字符（中文）*/
	{
		if (FontSize == OLED_8X16)       {*Width = 16; *Height = 16;}
		else if (FontSize == OLED_12X24){*Width = 24; *Height = 24;}
		else if (FontSize == OLED_16X32){*Width = 32; *Height = 32;}
		else if (FontSize == OLED_6X12) {*Width = 12; *Height = 12;}
		else if (FontSize == OLED_6X8)  {*Width = 6;  *Height = 8;}
		else {return 0;}
	}
	(void)Single;
	return 1;
}

/*=========================== 局部刷新 ===========================*/

/**
  * 函    数：把字符格子与屏幕的交集区域刷新到OLED硬件
  * 参    数：X,Y 字符格子左上角坐标（允许部分超出屏幕）
  * 参    数：W,H 字符格子宽高
  * 说    明：OLED_UpdateArea对负X无裁剪能力，此处先把X方向裁到0~127，
  *           避免向驱动传入负列地址；Y方向驱动自身支持越界裁剪。
  */
static void Type_UpdateCell(int16_t X, int16_t Y, uint8_t W, uint8_t H)
{
	int16_t Left, Right;

	Left = X;
	if (Left < 0) {Left = 0;}
	Right = X + W;
	if (Right > 128) {Right = 128;}
	if (Left < Right)
	{
		OLED_UpdateArea(Left, Y, (uint8_t)(Right - Left), H);
	}
}

/*=========================== 单字符凝聚动画 ===========================*/

/**
  * 函    数：在(X,Y)处播放单个字符的像素凝聚动画
  * 参    数：X,Y      字符格子左上角坐标
  * 参    数：Single   单字符字符串
  * 参    数：FontSize 字体大小
  * 参    数：Mode     TYPE_SCAN / TYPE_RANDOM
  * 参    数：SpeedMs  每步间隔(ms)
  * 参    数：W,H      字符格子宽高
  * 说    明：流程：快照背景 -> 渲染单字读回亮像素 -> 还原背景
  *           -> 按W帧逐步点亮（扫描：每帧一列；随机：每帧一批乱序点）
  *           -> 补齐并保持完整字形
  */
static void Type_AssembleOne(int16_t X, int16_t Y, char *Single, uint8_t FontSize,
                             uint8_t Mode, uint16_t SpeedMs, uint8_t W, uint8_t H)
{
	uint8_t  col, row, step;
	uint16_t i, linear, count, perStep, start, end;
	uint16_t tmp;
	uint32_t randj;

	/*清空两张压缩位图*/
	for (i = 0; i < TYPE_MAP_SIZE; i ++)
	{
		type_bg[i] = 0;
		type_glyph[i] = 0;
	}

	/*1. 快照字符格子区域的原始内容*/
	for (row = 0; row < H; row ++)
	{
		for (col = 0; col < W; col ++)
		{
			if (OLED_GetPoint(X + col, Y + row))
			{
				Type_BitSet(type_bg, row * W + col);
			}
		}
	}

	/*2. 把单字渲染进显存（ShowImage会先清格子再写字模），此时不刷新硬件，屏幕不可见*/
	OLED_ShowString(X, Y, Single, FontSize);

	/*3. 逐点读回字模亮像素，生成掩码与线性序号表*/
	count = 0;
	for (row = 0; row < H; row ++)
	{
		for (col = 0; col < W; col ++)
		{
			if (OLED_GetPoint(X + col, Y + row))
			{
				linear = row * W + col;
				Type_BitSet(type_glyph, linear);
				type_order[count] = linear;
				count ++;
			}
		}
	}

	/*4. 还原字符格子：清空渲染结果，按快照重绘背景*/
	OLED_ClearArea(X, Y, W, H);
	for (i = 0; i < W * H; i ++)
	{
		if (Type_BitGet(type_bg, i))
		{
			OLED_DrawPoint(X + i % W, Y + i / W);
		}
	}

	/*空格等无亮像素的字符：不凝聚，只保留一个步长的节拍*/
	if (count == 0)
	{
		Delay_ms(SpeedMs);
		return;
	}

	/*5. 随机凝聚模式：对亮像素序号做Fisher-Yates洗牌，使点亮顺序随机*/
	if (Mode == TYPE_RANDOM)
	{
		for (i = count; i > 1; i --)
		{
			randj = Type_Rand() % i;
			tmp = type_order[i - 1];
			type_order[i - 1] = type_order[randj];
			type_order[randj] = tmp;
		}
	}

	/*6. 共W帧，两种模式每字耗时一致（W×SpeedMs），节奏不受笔画多少影响*/
	perStep = (count + W - 1) / W;     /*随机模式每帧点亮数量（向上取整）*/
	for (step = 0; step < W; step ++)
	{
		if (Mode == TYPE_SCAN)
		{
			/*打印头扫描：本帧点亮第step列的全部字模像素*/
			for (row = 0; row < H; row ++)
			{
				linear = row * W + step;
				if (Type_BitGet(type_glyph, linear))
				{
					OLED_DrawPoint(X + step, Y + row);
				}
			}
		}
		else
		{
			/*像素凝聚：本帧点亮乱序表中的一批像素*/
			start = step * perStep;
			end = start + perStep;
			if (end > count) {end = count;}
			for (i = start; i < end; i ++)
			{
				linear = type_order[i];
				OLED_DrawPoint(X + linear % W, Y + linear / W);
			}
		}
		Type_UpdateCell(X, Y, W, H);   /*局部刷新字符格子*/
		Delay_ms(SpeedMs);
	}

	/*7. 补齐：保证全部字模像素都已点亮，再刷新一次并做字符间隔*/
	for (i = 0; i < count; i ++)
	{
		linear = type_order[i];
		OLED_DrawPoint(X + linear % W, Y + linear / W);
	}
	Type_UpdateCell(X, Y, W, H);
	Delay_ms(TYPE_GAP_MS);
}

/*=========================== 对外接口 ===========================*/

/**
  * 函    数：像素凝聚打字
  */
void Type_Assemble(int16_t X, int16_t Y, char *String, uint8_t FontSize,
                   uint8_t Mode, uint16_t SpeedMs)
{
	uint16_t i = 0;
	uint8_t  CharLength = 0;
	char     SingleChar[5];
	uint8_t  Width, Height;
	int16_t  XOffset = 0;

	if (Mode != TYPE_SCAN)             /*非法Mode按随机凝聚处理*/
	{
		Mode = TYPE_RANDOM;
	}

	while (String[i] != '\0')
	{
		/*提取一个逻辑字符到SingleChar，规则与OLED_ShowString保持一致*/

#ifdef OLED_CHARSET_UTF8
		if ((String[i] & 0x80) == 0x00)
		{
			CharLength = 1;
			SingleChar[0] = String[i ++];
			SingleChar[1] = '\0';
		}
		else if ((String[i] & 0xE0) == 0xC0)
		{
			CharLength = 2;
			SingleChar[0] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[1] = String[i ++];
			SingleChar[2] = '\0';
		}
		else if ((String[i] & 0xF0) == 0xE0)
		{
			CharLength = 3;
			SingleChar[0] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[1] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[2] = String[i ++];
			SingleChar[3] = '\0';
		}
		else if ((String[i] & 0xF8) == 0xF0)
		{
			CharLength = 4;
			SingleChar[0] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[1] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[2] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[3] = String[i ++];
			SingleChar[4] = '\0';
		}
		else
		{
			i ++;
			continue;
		}
#endif

#ifdef OLED_CHARSET_GB2312
		if ((String[i] & 0x80) == 0x00)
		{
			CharLength = 1;                        /*ASCII：1字节*/
			SingleChar[0] = String[i ++];
			SingleChar[1] = '\0';
		}
		else
		{
			CharLength = 2;                        /*中文：2字节*/
			SingleChar[0] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[1] = String[i ++];
			SingleChar[2] = '\0';
		}
#endif

		/*解析字符格子尺寸，字体非法则跳过*/
		if (Type_GlyphSize(SingleChar, CharLength, FontSize, &Width, &Height) == 0)
		{
			continue;
		}

		/*在当前排版位置播放凝聚动画，并推进横坐标*/
		Type_AssembleOne(X + XOffset, Y, SingleChar, FontSize,
		                 Mode, SpeedMs, Width, Height);
		XOffset += Width;
	}
}
