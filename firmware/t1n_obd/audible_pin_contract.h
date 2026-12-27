#pragma once
#include "audible_board.h"
// Included after the actual router and display constants, not duplicated maps.
#if T1N_REWIRED_AUDIO
namespace audible {
template<class T,size_t N> constexpr bool avoidsAudio(const T (&pins)[N]){
 for(auto pin:pins)for(int audio:{CodecSda,CodecScl,Mclk,Bclk,Ws,Dout,Pa})if(pin==audio)return false;
 return true;
}
template<class T,size_t N> constexpr bool uniquePins(const T (&pins)[N]){
 for(size_t i=0;i<N;i++)for(size_t j=i+1;j<N;j++)if(pins[i]==pins[j])return false;
 return true;
}
constexpr int codecPins[]={CodecSda,CodecScl,Mclk,Bclk,Ws,Dout,Pa};
constexpr int displayControls[]={LCD_RD,LCD_WR,LCD_CS,LCD_RS,LCD_RESET};
constexpr int touchPins[]={TOUCH_SDA,TOUCH_SCL,TOUCH_RESET};
constexpr int sdPins[]={43,44,39,40,41,42,45};
#if T1N_BOARD_R12
// R12 PCB: engine 51/52, transmission 4/49, ABS 23/2 (TX/RX); chip 2 not fitted.
static_assert(K_TX[0]==51&&K_RX[0]==52&&K_TX[2]==4&&K_RX[2]==49&&K_TX[3]==23&&K_RX[3]==2,"R12 K-line pins");
static_assert(K_TX[1]==255&&K_RX[1]==255&&K_OBD[1]==255,"R12 has no HVAC/cluster K-line channel");
static_assert(T1N_CAN_TX_PIN==28&&T1N_CAN_RX_PIN==30&&T1N_IGNITION_SENSE_PIN==3&&LCD_RESET==25,"R12 CAN, ignition sense and LCD reset pins");
constexpr int r12Pins[]={K_TX[0],K_RX[0],K_TX[2],K_RX[2],K_TX[3],K_RX[3],T1N_CAN_TX_PIN,T1N_CAN_RX_PIN,T1N_IGNITION_SENSE_PIN,
 LCD_DATA[0],LCD_DATA[1],LCD_DATA[2],LCD_DATA[3],LCD_DATA[4],LCD_DATA[5],LCD_DATA[6],LCD_DATA[7],
 LCD_RD,LCD_WR,LCD_CS,LCD_RS,LCD_RESET,TOUCH_SDA,TOUCH_SCL,TOUCH_RESET,43,44,39,40,41,42,45,
 CodecSda,CodecScl,Mclk,Bclk,Ws,Dout,Pa};
static_assert(uniquePins(r12Pins),"R12 pin used twice");
constexpr int r12Signals[]={T1N_CAN_TX_PIN,T1N_CAN_RX_PIN,T1N_IGNITION_SENSE_PIN};
static_assert(avoidsAudio(r12Signals),"CAN or ignition sense conflicts with the codec");
#else
static_assert(K_RX[0]==52&&K_RX[1]==30&&K_RX[2]==49&&K_RX[3]==2,"All four RX pins must match the verified install");
static_assert(K_TX[0]==51&&K_TX[1]==28&&K_TX[2]==4&&K_TX[3]==23,"Only fourth ABS TX may move from 7 to 23");
#endif
static_assert(TOUCH_INT==23&&TOUCH_SDA==22&&TOUCH_SCL==21&&TOUCH_RESET==20,"Touch remains polled on Wire0 22/21");
static_assert(CodecSda==7&&CodecScl==8&&Dout==9&&Ws==10&&Bclk==12&&Mclk==13&&Pa==53,"Exact codec pin profile required");
static_assert(uniquePins(codecPins)&&uniquePins(K_RX)&&uniquePins(K_TX),"Duplicate audio or K-line pins");
static_assert(avoidsAudio(K_RX)&&avoidsAudio(K_TX)&&avoidsAudio(LCD_DATA)&&avoidsAudio(displayControls)&&avoidsAudio(touchPins)&&avoidsAudio(sdPins),"Codec conflicts with scanner, display, touch or SDMMC");
}
#endif
