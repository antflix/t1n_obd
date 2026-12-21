#pragma once
// Saved Wi-Fi networks, joined from the touchscreen or the web app. No network
// or password is built into the firmware. Pure logic so it is tested on a PC;
// 91_wifi_networks.ino stores the list in Preferences and drives the radio.
#include <stdint.h>
#include <string.h>
namespace wifinet {
constexpr int Max=8;
struct Saved { char ssid[33]; char pass[64]; };
struct List { uint8_t count; Saved item[Max]; };
inline void wipe(volatile char *p,size_t n) { while(n--)*p++=0; }
inline int find(const List &l,const char *ssid) {
  if(!ssid)return -1;
  for(int i=0;i<l.count;i++)if(!strcmp(l.item[i].ssid,ssid))return i;
  return -1;
}
// Same limits as the forms: a name of 1-32 characters; WPA needs 8-63, open none.
inline bool valid(const char *ssid,const char *pass) {
  if(!ssid||!pass)return false;
  const size_t s=strlen(ssid),p=strlen(pass);
  return s>0&&s<=32&&(p==0||(p>=8&&p<=63));
}
// The newest choice goes first. A full list drops its oldest entry.
inline bool remember(List &l,const char *ssid,const char *pass) {
  if(!valid(ssid,pass))return false;
  const int at=find(l,ssid);
  const int last=at>=0?at:(l.count<Max?l.count:Max-1);
  for(int i=last;i>0;i--)l.item[i]=l.item[i-1];
  memset(&l.item[0],0,sizeof(Saved));
  strncpy(l.item[0].ssid,ssid,32); strncpy(l.item[0].pass,pass,63);
  if(at<0&&l.count<Max)l.count++;
  return true;
}
inline bool forget(List &l,const char *ssid) {
  const int at=find(l,ssid);
  if(at<0)return false;
  for(int i=at;i+1<l.count;i++)l.item[i]=l.item[i+1];
  l.count--;
  wipe(l.item[l.count].pass,sizeof(l.item[l.count].pass));
  memset(&l.item[l.count],0,sizeof(Saved));
  return true;
}
// From a scan, the saved network with the strongest signal; a tie goes to the
// one chosen most recently. -1 when none of them is in range.
inline int best(const List &l,const char *const *ssids,const int *rssi,int n) {
  int pick=-1,strongest=-1000;
  for(int i=0;i<n;i++){
    const int at=find(l,ssids[i]);
    if(at<0)continue;
    if(rssi[i]>strongest||(rssi[i]==strongest&&at<pick)){pick=at;strongest=rssi[i];}
  }
  return pick;
}
}  // namespace wifinet
