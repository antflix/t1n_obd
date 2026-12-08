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
static_assert(K_RX[0]==52&&K_RX[1]==30&&K_RX[2]==49&&K_RX[3]==2,"All four RX pins must match the verified install");
static_assert(K_TX[0]==51&&K_TX[1]==28&&K_TX[2]==4&&K_TX[3]==23,"Only fourth ABS TX may move from 7 to 23");
static_assert(TOUCH_INT==23&&TOUCH_SDA==22&&TOUCH_SCL==21&&TOUCH_RESET==20,"Touch remains polled on Wire0 22/21");
static_assert(CodecSda==7&&CodecScl==8&&Dout==9&&Ws==10&&Bclk==12&&Mclk==13&&Pa==53,"Exact codec pin profile required");
static_assert(uniquePins(codecPins)&&uniquePins(K_RX)&&uniquePins(K_TX),"Duplicate audio or K-line pins");
static_assert(avoidsAudio(K_RX)&&avoidsAudio(K_TX)&&avoidsAudio(LCD_DATA)&&avoidsAudio(displayControls)&&avoidsAudio(touchPins)&&avoidsAudio(sdPins),"Codec conflicts with scanner, display, touch or SDMMC");
}
#endif
