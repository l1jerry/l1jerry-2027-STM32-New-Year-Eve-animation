#ifndef __MYRTC_H__
#define __MYRTC_H__

void MyRTC_Init(void);
void MyRTC_SetTime(void);
void MyRTC_ReadTime(void);
extern uint16_t MyRTC_Time[];

#endif
