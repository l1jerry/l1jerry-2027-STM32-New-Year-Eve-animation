#ifndef __OLED_DATA_H
#define __OLED_DATA_H

#include <stdint.h>

/*字符集定义*/
/*以下两个宏定义只可解除其中一个的注释*/
//#define OLED_CHARSET_UTF8			//定义字符集为UTF8
#define OLED_CHARSET_GB2312		//定义字符集为GB2312

/*字模基本单元*/
/*16x16中文字模单元*/
typedef struct 
{
	
#ifdef OLED_CHARSET_UTF8			//定义字符集为UTF8
	char Index[5];					//汉字索引，空间为5字节
#endif
	
#ifdef OLED_CHARSET_GB2312			//定义字符集为GB2312
	char Index[3];					//汉字索引，空间为3字节
#endif
	
	uint8_t Data[32];				//字模数据（16*16/8=32字节）
} ChineseCell16_t;

/*24x24中文字模单元*/
typedef struct 
{
	
#ifdef OLED_CHARSET_UTF8			//定义字符集为UTF8
	char Index[5];					//汉字索引，空间为5字节
#endif
	
#ifdef OLED_CHARSET_GB2312			//定义字符集为GB2312
	char Index[3];					//汉字索引，空间为3字节
#endif
	
	uint8_t Data[72];				//字模数据（24*24/8=72字节）
} ChineseCell24_t;

/*12x12中文字模单元*/
typedef struct 
{
	
#ifdef OLED_CHARSET_UTF8			//定义字符集为UTF8
	char Index[5];					//汉字索引，空间为5字节
#endif
	
#ifdef OLED_CHARSET_GB2312			//定义字符集为GB2312
	char Index[3];					//汉字索引，空间为3字节
#endif
	
	uint8_t Data[24];				//字模数据（每列2字节，共12列，共24字节）
} ChineseCell12_t;

/*32x32中文字模单元*/
typedef struct 
{
	
#ifdef OLED_CHARSET_UTF8			//定义字符集为UTF8
	char Index[5];					//汉字索引，空间为5字节
#endif
	
#ifdef OLED_CHARSET_GB2312			//定义字符集为GB2312
	char Index[3];					//汉字索引，空间为3字节
#endif
	
	uint8_t Data[128];				//字模数据（32*32/8=128字节）
} ChineseCell32_t;

/*ASCII字模数据声明*/
extern const uint8_t OLED_F8x16[][16];
extern const uint8_t OLED_F6x8[][6];
extern const uint8_t OLED_F12x24[][36];		//12*24/8=36字节
extern const uint8_t OLED_F16x32[][64];		//16*32/8=64字节

/*汉字字模数据声明*/
extern const ChineseCell16_t OLED_CF16x16[];
extern const ChineseCell24_t OLED_CF24x24[];
extern const ChineseCell12_t OLED_CF12x12[];
extern const ChineseCell32_t OLED_CF32x32[];

/*图像数据声明*/
extern const uint8_t Diode[];

/*注：大数字 5/4/3/2/1 直接复用 OLED_F16x32 中的数字字模，不再单独声明。*/

#endif


/*****************江协科技|版权所有****************/
/*****************jiangxiekeji.com*****************/
