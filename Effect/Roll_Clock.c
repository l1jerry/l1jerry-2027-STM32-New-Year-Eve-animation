#include "Roll_Clock.h"
#include "Delay.h"
#include "OLED.h"
#include "MyRTC.h"

Clock Sec;
Clock Min;
Clock Hour;

/*重新读取RTC、把上次时间同步成当前时间，并重画一遍时间*/
/*用于初始化，以及跨年演出结束后恢复时钟（演出期间跨过零点，内部时间还是旧的）*/
void Roll_Clock_Refresh(void)
{
  //读取一次时间，为上次时间赋初值
  MyRTC_ReadTime();
  Sec.Last=Sec.New=MyRTC_Time[5];
  Min.Last=Min.New=MyRTC_Time[4];
  Hour.Last=Hour.New=MyRTC_Time[3];

  OLED_Printf(0,16,OLED_16X32,"%02d %02d %02d",MyRTC_Time[3],MyRTC_Time[4],MyRTC_Time[5]);
  OLED_ShowChar(32,12,':',OLED_16X32);
  OLED_ShowChar(80,12,':',OLED_16X32);
  OLED_Update();
}

void Roll_Clock_Init()
{
  OLED_Init();
  MyRTC_Init();
  Roll_Clock_Refresh();
}

void OLED_Roll()
{
  //纵坐标赋初值
  Sec.Ge_Y=16;
  Sec.Shi_Y=16;
  
  Min.Ge_Y=16;
  Min.Shi_Y=16;
  
  Hour.Ge_Y=16;
  Hour.Shi_Y=16;
  
  for (uint8_t i=0;i<=32;i++)
  {
    
    OLED_ShowNum(112,Sec.Ge_Y,Sec.Ge_Last,1,OLED_16X32);//在显示位置显示上次时间
    OLED_ShowNum(112,Sec.Ge_Y+32,Sec.Ge_New,1,OLED_16X32);//在显示位置的下方显示最新时间(Y:32+16->16)
    
    OLED_ShowNum(96,Sec.Shi_Y,Sec.Shi_Last,1,OLED_16X32);//在显示位置显示上次时间
    OLED_ShowNum(96,Sec.Shi_Y+32,Sec.Shi_New,1,OLED_16X32);//在显示位置的下方显示最新时间(Y:32+16->16)
    
    OLED_ShowNum(64,Min.Ge_Y,Min.Ge_Last,1,OLED_16X32);//在显示位置显示上次时间
    OLED_ShowNum(64,Min.Ge_Y+32,Min.Ge_New,1,OLED_16X32);//在显示位置的下方显示最新时间(Y:32+16->16)
    
    OLED_ShowNum(48,Min.Shi_Y,Min.Shi_Last,1,OLED_16X32);//在显示位置显示上次时间
    OLED_ShowNum(48,Min.Shi_Y+32,Min.Shi_New,1,OLED_16X32);//在显示位置的下方显示最新时间(Y:32+16->16)
    
    OLED_ShowNum(16,Hour.Ge_Y,Hour.Ge_Last,1,OLED_16X32);//在显示位置显示上次时间
    OLED_ShowNum(16,Hour.Ge_Y+32,Hour.Ge_New,1,OLED_16X32);//在显示位置的下方显示最新时间(Y:32+16->16)
    
    OLED_ShowNum(0,Hour.Shi_Y,Hour.Shi_Last,1,OLED_16X32);//在显示位置显示上次时间
    OLED_ShowNum(0,Hour.Shi_Y+32,Hour.Shi_New,1,OLED_16X32);//在显示位置的下方显示最新时间(Y:32+16->16)
    
    OLED_UpdateArea(0,16,128,32);//局部刷新
    OLED_ClearArea(0,0,128,16);
    OLED_ClearArea(0,48,128,16);
    
    if (Sec.Ge_Roll_Flag)
    {
      Sec.Ge_Y--;
    }
    if (Sec.Shi_Roll_Flag)
    {
      Sec.Shi_Y--;
    }
    if (Min.Ge_Roll_Flag)
    {
      Min.Ge_Y--;
    }
    if (Min.Shi_Roll_Flag)
    {
      Min.Shi_Y--;
    }
    if (Hour.Ge_Roll_Flag)
    {
      Hour.Ge_Y--;
    }
    if (Hour.Shi_Roll_Flag)
    {
      Hour.Shi_Y--;
    }
  }
 
  Sec.Ge_Roll_Flag=0;
  Sec.Shi_Roll_Flag=0;
  Min.Ge_Roll_Flag=0;
  Min.Shi_Roll_Flag=0;
  Hour.Ge_Roll_Flag=0;
  Hour.Shi_Roll_Flag=0;
}



void Roll_Clock_Run()
{
  //循环读取时间,为最新时间赋值
  MyRTC_ReadTime();
  Sec.New=MyRTC_Time[5];
  Min.New=MyRTC_Time[4];
  Hour.New=MyRTC_Time[3];
  
  //对上次时间和最新时间进行比较
  if (Sec.Last!=Sec.New)//秒数不同，开始滚动
  {
    //对所有时间进行拆分
    Sec.Ge_Last=Sec.Last%10;
    Sec.Shi_Last=Sec.Last/10;
    Sec.Ge_New=Sec.New%10;
    Sec.Shi_New=Sec.New/10;
    
    Min.Ge_Last=Min.Last%10;
    Min.Shi_Last=Min.Last/10;
    Min.Ge_New=Min.New%10;
    Min.Shi_New=Min.New/10;
    
    Hour.Ge_Last=Hour.Last%10;
    Hour.Shi_Last=Hour.Last/10;
    Hour.Ge_New=Hour.New%10;
    Hour.Shi_New=Hour.New/10;
    
    //对滚动标志位进行赋值
    Sec.Ge_Roll_Flag=1;
    if (Sec.Ge_Last==9 && Sec.Ge_New==0) Sec.Shi_Roll_Flag=1;
    
    if (Sec.Shi_Last==5 && Sec.Shi_New==0) Min.Ge_Roll_Flag=1;
    
    if (Min.Ge_Last==9 && Min.Ge_New==0) Min.Shi_Roll_Flag=1;
    
    if (Min.Shi_Last==5 && Min.Shi_New==0) Hour.Ge_Roll_Flag=1;
    
    if ((Hour.Ge_Last==9 && Hour.Ge_New==0) || (Hour.Ge_Last==3 && Hour.Ge_New==0)) Hour.Shi_Roll_Flag=1;
    
    //进行滚动
    OLED_Roll();
  }
  
  //循环更新上次时间
  Sec.Last=Sec.New;
  Min.Last=Min.New;
  Hour.Last=Hour.New;
}
