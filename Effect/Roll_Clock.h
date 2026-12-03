#ifndef __ROLL_CLOCK_H__
#define __ROLL_CLOCK_H__

#include "stm32f10x.h"

typedef struct {
  
  uint8_t Last;           //上次时间
  uint8_t New;             //当前时间
  
  uint8_t Ge_Last;        //上次时间（个位）
  uint8_t Ge_New;          //当前时间（个位）
  
  uint8_t Shi_Last;       //上次时间（十位）
  uint8_t Shi_New;         //当前时间（十位）
  
  uint8_t Ge_Roll_Flag;   //滚到标志位（个位）
  uint8_t Shi_Roll_Flag;  //滚到标志位（十位）
  
  int8_t Ge_Y;           //纵坐标（个位）
  int8_t Shi_Y;          //纵坐标（十位）
  
}Clock;

void Roll_Clock_Init(void);
void Roll_Clock_Refresh(void);   //重新同步RTC并重画时间（跨年演出结束后恢复时钟用）
void Roll_Clock_Run(void);

#endif
