/***************************************************************************************
  * 程序名称：0.96寸OLED烟花动画库
  * 说    明：基于江协科技 0.96寸OLED驱动（128x64，软件I2C）编写
  *           提供 6 种不同形态的烟花动画，支持单发播放、随机播放、
  *           以及全类型轮流演示
  * 依赖文件：OLED.c / OLED.h / Delay.c / Delay.h
  ***************************************************************************************
  */

#include "stm32f10x.h"
#include "OLED.h"
#include "Delay.h"
#include "Fireworks.h"
#include <math.h>

/*=========================== 内部参数宏定义 ===========================*/

#define FW_FP             4             /*每像素的子像素数（定点缩放），用于表示小数坐标/速度*/
#define FW_MAX_PARTICLE   256           /*粒子池容量，需容纳多枚烟花同时爆炸的粒子*/
#define FW_MAX_ROCKET     6             /*火箭池容量，即同时升空的最大火箭数量*/
#define FW_PI             3.14159265f   /*圆周率*/

#define FW_ROCKET_G       1             /*火箭重力（子像素/帧^2），使火箭升空后自然减速*/
#define FW_OUT_MARGIN     8             /*粒子飞出屏幕的容差（像素），超出后回收*/

/*粒子表现方式*/
#define FW_KIND_NORMAL    0             /*普通点*/
#define FW_KIND_SPARKLE   1             /*闪烁点：寿命末尾隔帧显示*/
#define FW_KIND_TRAIL     2             /*拖尾点：每帧与上一帧位置连线*/

/*=========================== 内部数据结构 ===========================*/

/*单个粒子*/
typedef struct
{
	int16_t x, y;       /*当前坐标（子像素，除以 FW_FP 得到像素坐标）*/
	int16_t px, py;     /*上一帧坐标（子像素），用于拖尾*/
	int16_t vx, vy;     /*速度（子像素/帧）*/
	uint8_t life;       /*剩余寿命（帧），减到 0 回收*/
	uint8_t kind;       /*粒子表现方式 FW_KIND_xxx*/
	int8_t  g;          /*重力（子像素/帧^2）*/
	uint8_t active;     /*1=使用中，0=空闲*/
} FW_Particle;

/*单个火箭（升空阶段）*/
typedef struct
{
	int16_t x, y;       /*当前位置（子像素）*/
	int16_t vy;         /*垂直速度（子像素/帧），水平方向始终垂直上升*/
	uint8_t type;       /*升到顶点后爆炸成的烟花类型*/
	uint8_t active;     /*1=升空中，0=空闲*/
} FW_Rocket;

/*=========================== 内部变量 ===========================*/

static FW_Particle fw_pool[FW_MAX_PARTICLE];    /*粒子池*/
static uint8_t     fw_alloc = 0;                /*粒子池分配指针（轮询找空位）*/

static FW_Rocket   fw_rockets[FW_MAX_ROCKET];   /*火箭池，支持多枚火箭同时升空*/

static uint32_t fw_seed = 0x12345678u;          /*伪随机数种子*/
static uint32_t fw_frame = 0;                   /*帧计数，用于闪烁效果*/

static void (*fw_overlay)(void) = 0;            /*用户注册的叠加绘制函数，0 表示未注册*/

/*=========================== 内部函数声明 ===========================*/

static uint32_t FW_Rand(void);
static void FW_AddParticle(int16_t x, int16_t y, int16_t vx, int16_t vy,
                           uint8_t life, uint8_t kind, int8_t g);
static void FW_AddRocket(int16_t X, int16_t Y, uint8_t Type);
static void FW_Explode(int16_t cx, int16_t cy, uint8_t type);
static void FW_DrawParticle(FW_Particle *p);

/*=========================== 随机数 ===========================*/

/**
  * 函    数：伪随机数（线性同余法）
  * 参    数：无
  * 返 回 值：0~32767 之间的随机数
  */
static uint32_t FW_Rand(void)
{
	fw_seed = fw_seed * 1103515245u + 12345u;
	return (fw_seed >> 16) & 0x7FFFu;
}

/*=========================== 粒子操作 ===========================*/

/**
  * 函    数：向粒子池中添加一个粒子（自动寻找空闲位置）
  * 参    数：x,y   初始坐标（子像素）
  * 参    数：vx,vy 初始速度（子像素/帧）
  * 参    数：life  寿命（帧）
  * 参    数：kind  表现方式 FW_KIND_xxx
  * 参    数：g     重力（子像素/帧^2）
  * 返 回 值：无
  */
static void FW_AddParticle(int16_t x, int16_t y, int16_t vx, int16_t vy,
                           uint8_t life, uint8_t kind, int8_t g)
{
	uint16_t i;         /*计数器需能覆盖 FW_MAX_PARTICLE，故用 uint16_t*/
	uint8_t  idx;

	/*从分配指针开始轮询，找到第一个空闲槽位*/
	for (i = 0; i < FW_MAX_PARTICLE; i ++)
	{
		idx = fw_alloc;
		fw_alloc = (uint8_t)((fw_alloc + 1) % FW_MAX_PARTICLE);

		if (fw_pool[idx].active == 0)
		{
			fw_pool[idx].x = x;   fw_pool[idx].y = y;
			fw_pool[idx].px = x;  fw_pool[idx].py = y;
			fw_pool[idx].vx = vx; fw_pool[idx].vy = vy;
			fw_pool[idx].life = life;
			fw_pool[idx].kind = kind;
			fw_pool[idx].g = g;
			fw_pool[idx].active = 1;
			return;
		}
	}
	/*粒子池已满，则本次添加失败（直接丢弃）*/
}

/**
  * 函    数：在指定位置产生一次爆炸，按类型生成不同形态的粒子
  * 参    数：cx,cy 爆炸中心坐标（子像素）
  * 参    数：type  烟花类型 FW_TYPE_xxx
  * 返 回 值：无
  */
static void FW_Explode(int16_t cx, int16_t cy, uint8_t type)
{
	uint8_t i, k;
	int16_t n, sp, vx, vy;
	float a, sc;
	uint8_t life, kind;
	int8_t  g;

	switch (type)
	{
		/*---------------- 玫瑰型：均匀散开，速度、寿命带随机，末端闪烁 ----------------*/
		case FW_TYPE_ROSE:
			n = 44; g = 1; kind = FW_KIND_SPARKLE;
			for (i = 0; i < n; i ++)
			{
				a  = 2.0f * FW_PI * i / n;
				sp = (int16_t)(9 + (int16_t)(FW_Rand() % 7) - 3);   /*速度 6~12*/
				vx = (int16_t)(cosf(a) * sp);
				vy = (int16_t)(sinf(a) * sp);
				life = (uint8_t)(26 + FW_Rand() % 13);              /*寿命 26~38*/
				FW_AddParticle(cx, cy, vx, vy, life, kind, g);
			}
			break;

		/*---------------- 圆环型：等角等速，形成规则的扩张圆环 ----------------*/
		case FW_TYPE_RING:
			n = 40; g = 1; kind = FW_KIND_NORMAL;
			for (i = 0; i < n; i ++)
			{
				a  = 2.0f * FW_PI * i / n;
				vx = (int16_t)(cosf(a) * 11.0f);
				vy = (int16_t)(sinf(a) * 11.0f);
				FW_AddParticle(cx, cy, vx, vy, 30, kind, g);
			}
			break;

		/*---------------- 垂柳型：向上方扇形散开，重力大、寿命长，带拖尾 ----------------*/
		case FW_TYPE_WILLOW:
			n = 28; g = 3; kind = FW_KIND_TRAIL;
			for (i = 0; i < n; i ++)
			{
				/*角度 -170°~-10°，即指向屏幕上方（Y轴向下为正）*/
				a  = (-170.0f + 160.0f * i / (n - 1)) * FW_PI / 180.0f;
				sp = (int16_t)(10 + FW_Rand() % 5);                 /*速度 10~14*/
				vx = (int16_t)(cosf(a) * sp);
				vy = (int16_t)(sinf(a) * sp);
				life = (uint8_t)(55 + FW_Rand() % 21);              /*寿命 55~75*/
				FW_AddParticle(cx, cy, vx, vy, life, kind, g);
			}
			break;

		/*---------------- 棕榈型：若干条粗壮的放射线 ----------------*/
		case FW_TYPE_PALM:
			n = 10; g = 2; kind = FW_KIND_TRAIL;
			for (i = 0; i < n; i ++)
			{
				a = 2.0f * FW_PI * i / n;
				for (k = 0; k < 3; k ++)                            /*同一方向3个粒子组成粗线*/
				{
					sp = (int16_t)(10 + k * 2);                     /*速度 10/12/14*/
					vx = (int16_t)(cosf(a) * sp);
					vy = (int16_t)(sinf(a) * sp);
					FW_AddParticle(cx, cy, vx, vy, (uint8_t)(20 + k * 3), kind, g);
				}
			}
			break;

		/*---------------- 双层型：内层小半径短寿命，外层大半径长寿命 ----------------*/
		case FW_TYPE_DOUBLE:
			g = 1;
			n = 24;                                                 /*内层*/
			for (i = 0; i < n; i ++)
			{
				a  = 2.0f * FW_PI * i / n;
				vx = (int16_t)(cosf(a) * 6.0f);
				vy = (int16_t)(sinf(a) * 6.0f);
				FW_AddParticle(cx, cy, vx, vy, 16, FW_KIND_NORMAL, g);
			}
			for (i = 0; i < n; i ++)                                /*外层*/
			{
				a  = 2.0f * FW_PI * i / n;
				vx = (int16_t)(cosf(a) * 13.0f);
				vy = (int16_t)(sinf(a) * 13.0f);
				FW_AddParticle(cx, cy, vx, vy, 34, FW_KIND_SPARKLE, g);
			}
			break;

		/*---------------- 心型：沿心形参数曲线方向散开 ----------------*/
		case FW_TYPE_HEART:
			n = 40; g = 1; kind = FW_KIND_SPARKLE;
			for (i = 0; i < n; i ++)
			{
				/*心形参数方程，hy 取负以适配“Y轴向下为正”的屏幕坐标*/
				float t  = 2.0f * FW_PI * i / n;
				float hx = 16.0f * sinf(t) * sinf(t) * sinf(t);
				float hy = -(13.0f * cosf(t) - 5.0f * cosf(2 * t)
				             - 2.0f * cosf(3 * t) - cosf(4 * t));
				sc = 0.72f + 0.06f * (FW_Rand() % 3);               /*半径轻微抖动*/
				vx = (int16_t)(hx * sc);
				vy = (int16_t)(hy * sc);
				life = (uint8_t)(30 + FW_Rand() % 9);
				FW_AddParticle(cx, cy, vx, vy, life, kind, g);
			}
			break;

		/*---------------- 其他类型按玫瑰型处理 ----------------*/
		default:
			FW_Explode(cx, cy, FW_TYPE_ROSE);
			break;
	}
}

/**
  * 函    数：把一个粒子绘制到 OLED 显存
  * 参    数：p 指向要绘制的粒子
  * 返 回 值：无
  */
static void FW_DrawParticle(FW_Particle *p)
{
	int16_t x0, y0, x1, y1;

	/*闪烁粒子在寿命末尾隔帧显示，产生忽明忽暗的闪烁感*/
	if (p->kind == FW_KIND_SPARKLE && p->life < 6 && (fw_frame & 1))
	{
		return;
	}

	x1 = p->x / FW_FP;
	y1 = p->y / FW_FP;

	if (p->kind == FW_KIND_TRAIL)
	{
		/*拖尾粒子：与上一帧位置连线，形成彗尾效果*/
		x0 = p->px / FW_FP;
		y0 = p->py / FW_FP;
		OLED_DrawLine(x0, y0, x1, y1);
	}

	OLED_DrawPoint(x1, y1);
}

/*=========================== 对外功能函数 ===========================*/

/**
  * 函    数：烟花库初始化
  * 参    数：无
  * 返 回 值：无
  */
void Fireworks_Init(void)
{
	uint16_t i;         /*计数器需能覆盖 FW_MAX_PARTICLE，故用 uint16_t*/

	for (i = 0; i < FW_MAX_PARTICLE; i ++)
	{
		fw_pool[i].active = 0;      /*清空粒子池*/
	}
	for (i = 0; i < FW_MAX_ROCKET; i ++)
	{
		fw_rockets[i].active = 0;   /*清空火箭池*/
	}
	fw_alloc = 0;
	fw_frame = 0;
	fw_seed = 0x12345678u;
}

/**
  * 函    数：设置叠加绘制函数（可选）
  * 参    数：DrawFunc 用户自定义的绘制函数，每帧在烟花绘制完成后被自动调用
  *                   传入 0 可取消叠加
  * 返 回 值：无
  */
void Fireworks_SetOverlay(void (*DrawFunc)(void))
{
	fw_overlay = DrawFunc;
}

/**
  * 函    数：向火箭池中添加一枚火箭（自动寻找空闲位置）
  * 参    数：X,Y  爆炸中心坐标（像素），超范围会被裁剪
  * 参    数：Type 烟花类型 FW_TYPE_xxx，超范围按玫瑰型处理
  * 返 回 值：无
  * 说    明：火箭从屏幕底部的 X 处升空，在 Y 处到达顶点并爆炸；
  *           若火箭池已满，则本次发射被丢弃
  */
static void FW_AddRocket(int16_t X, int16_t Y, uint8_t Type)
{
	uint8_t i;
	float dist;

	/*裁剪坐标，保证爆炸点位于屏幕内合适的位置*/
	if (X < 4)   { X = 4; }
	if (X > 123) { X = 123; }
	if (Y < 4)   { Y = 4; }
	if (Y > 52)  { Y = 52; }
	if (Type >= FW_TYPE_COUNT) { Type = FW_TYPE_ROSE; }

	/*找一个空闲的火箭槽位*/
	for (i = 0; i < FW_MAX_ROCKET; i ++)
	{
		if (fw_rockets[i].active == 0)
		{
			fw_rockets[i].x  = (int16_t)(X * FW_FP);
			fw_rockets[i].y  = (int16_t)(64 * FW_FP);       /*从屏幕下方（y=64）出发*/

			/*根据重力反推初速度，使火箭的顶点正好落在目标高度 Y（v0 = -sqrt(2*g*d)）*/
			dist = (float)(fw_rockets[i].y - Y * FW_FP);
			fw_rockets[i].vy = -(int16_t)sqrtf(2.0f * FW_ROCKET_G * dist);

			fw_rockets[i].type   = Type;
			fw_rockets[i].active = 1;
			return;
		}
	}
	/*火箭池已满，本次发射丢弃*/
}

/**
  * 函    数：发射一发烟花
  * 参    数：X,Y  爆炸中心坐标（像素），超范围会被裁剪
  * 参    数：Type 烟花类型 FW_TYPE_xxx
  * 返 回 值：无
  * 说    明：火箭从屏幕底部的 X 处升空，在 Y 处到达顶点并爆炸；
  *           连续多次调用可让多枚火箭同时升空
  */
void Fireworks_Launch(int16_t X, int16_t Y, uint8_t Type)
{
	FW_AddRocket(X, Y, Type);
}

/**
  * 函    数：一次性齐射多枚烟花（同时升空）
  * 参    数：Count 齐射数量
  * 参    数：Type  烟花类型；若 >= FW_TYPE_COUNT，则每发随机类型
  * 返 回 值：无
  * 说    明：每枚火箭使用随机爆炸位置；超出火箭池容量的部分会被丢弃
  */
void Fireworks_LaunchBurst(uint8_t Count, uint8_t Type)
{
	uint8_t i;

	for (i = 0; i < Count; i ++)
	{
		int16_t x = (int16_t)(16 + FW_Rand() % 96);     /*随机爆炸点：水平 16~111*/
		int16_t y = (int16_t)(8 + FW_Rand() % 26);      /*随机爆炸点：竖直 8~33*/
		uint8_t t = (Type >= FW_TYPE_COUNT) ? (uint8_t)(FW_Rand() % FW_TYPE_COUNT) : Type;
		FW_AddRocket(x, y, t);
	}
}

/**
  * 函    数：处理一帧烟花动画并刷新 OLED
  * 参    数：无
  * 返 回 值：1=动画尚未结束，0=本轮动画已结束
  */
uint8_t Fireworks_Update(void)
{
	uint16_t i;         /*粒子池计数器，需能覆盖 FW_MAX_PARTICLE*/
	uint8_t  r;         /*火箭池计数器*/
	uint8_t  busy = 0;

	fw_frame ++;
	OLED_Clear();               /*先清空显存，再重新绘制本帧*/

	/*-------------------- 所有火箭升空（可多枚并行）--------------------*/
	for (r = 0; r < FW_MAX_ROCKET; r ++)
	{
		FW_Rocket *rk = &fw_rockets[r];
		int16_t rx, ry;

		if (rk->active == 0) { continue; }

		rk->y  += rk->vy;       /*竖直方向：位置积分*/
		rk->vy += FW_ROCKET_G;  /*竖直方向：速度累加重力，自然减速*/

		rx = rk->x / FW_FP;
		ry = rk->y / FW_FP;

		if (ry >= 0 && ry <= 63)    /*火箭进入屏幕范围才绘制*/
		{
			OLED_DrawPoint(rx, ry);
			OLED_DrawLine(rx, ry, rx, ry + 3);      /*火箭尾迹*/
			if (rx > 0)     { OLED_DrawPoint(rx - 1, ry + 2); }
			if (rx < 127)   { OLED_DrawPoint(rx + 1, ry + 2); }
			busy = 1;
		}

		if (rk->vy >= 0)        /*速度由负转正，说明已到达顶点，触发爆炸*/
		{
			FW_Explode(rk->x, rk->y, rk->type);
			rk->active = 0;
		}
	}

	/*-------------------- 粒子更新与绘制 --------------------*/
	for (i = 0; i < FW_MAX_PARTICLE; i ++)
	{
		FW_Particle *p = &fw_pool[i];

		if (p->active == 0) { continue; }

		p->px = p->x;           /*记录上一帧位置*/
		p->py = p->y;
		p->x += p->vx;          /*位置积分*/
		p->y += p->vy;
		p->vy += p->g;          /*速度累加重力*/

		if (p->life > 0) { p->life --; }

		/*寿命耗尽或飞出屏幕则回收该粒子*/
		if (p->life == 0 ||
		    p->x < -(FW_OUT_MARGIN * FW_FP) ||
		    p->x >  (127 + FW_OUT_MARGIN) * FW_FP ||
		    p->y < -(FW_OUT_MARGIN * FW_FP) ||
		    p->y >  (63 + FW_OUT_MARGIN) * FW_FP)
		{
			p->active = 0;
			continue;
		}

		FW_DrawParticle(p);
		busy = 1;
	}

	/*-------------------- 叠加用户绘制内容（如文字）--------------------*/
	if (fw_overlay != 0)
	{
		fw_overlay();           /*在烟花之上叠加绘制，随后统一刷新*/
	}

	OLED_Update();              /*把显存发送到OLED显示*/
	return busy;
}

/**
  * 函    数：播放一发指定类型的烟花（阻塞）
  * 参    数：Type 烟花类型 FW_TYPE_xxx
  * 返 回 值：无
  */
void Fireworks_Play(uint8_t Type)
{
	int16_t x = (int16_t)(16 + FW_Rand() % 96);     /*随机爆炸点：水平 16~111*/
	int16_t y = (int16_t)(10 + FW_Rand() % 24);     /*随机爆炸点：竖直 10~33*/

	Fireworks_Launch(x, y, Type);

	while (Fireworks_Update())      /*持续刷新直到动画结束*/
	{
		Delay_ms(FW_FRAME_MS);
	}
}

/**
  * 函    数：播放一发随机类型的烟花（阻塞）
  * 参    数：无
  * 返 回 值：无
  */
void Fireworks_PlayRandom(void)
{
	Fireworks_Play((uint8_t)(FW_Rand() % FW_TYPE_COUNT));
}

/**
  * 函    数：齐射多枚随机类型烟花（阻塞）
  * 参    数：Count 齐射数量
  * 返 回 值：无
  * 说    明：同时发射 Count 枚随机类型烟花，全部播放完毕后再返回
  */
void Fireworks_PlayBurst(uint8_t Count)
{
	Fireworks_LaunchBurst(Count, FW_TYPE_COUNT);    /*FW_TYPE_COUNT 表示每发随机类型*/

	while (Fireworks_Update())      /*持续刷新直到所有烟花结束*/
	{
		Delay_ms(FW_FRAME_MS);
	}
}

/**
  * 函    数：依次演示全部烟花类型（阻塞）
  * 参    数：无
  * 返 回 值：无
  */
void Fireworks_Demo(void)
{
	uint8_t t;

	for (t = 0; t < FW_TYPE_COUNT; t ++)
	{
		Fireworks_Play(t);
		Delay_ms(400);              /*每发之间留一点间隔*/
	}
}

/**
  * 函    数：无限循环播放随机烟花（不返回）
  * 参    数：无
  * 返 回 值：无
  */
void Fireworks_ShowForever(void)
{
	while (1)
	{
		Fireworks_PlayRandom();
		Delay_ms(300);
	}
}

/*********************烟花动画库结束*/
