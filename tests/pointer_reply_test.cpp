#include <cassert>
#include "pointer_reply.h"
int main(){
 uint8_t start[]={0x71,0x23}; uint8_t stop[]={0x72,0x23,0x01};
 uint8_t observed[]={0x73,0x23}; uint8_t wrong[]={0x71,0x22}; uint8_t reject[]={0x7f,0x31,0x22}; uint8_t pending[]={0x7f,0x31,0x78};
 assert(classifyPointerReply(start,2,0x31,0x71)==PointerReply::Accepted);
 assert(classifyPointerReply(observed,2,0x31,0x71)==PointerReply::Accepted);
 assert(classifyPointerReply(observed,2,0x32,0x72)==PointerReply::Uncertain);
 assert(classifyPointerReply(stop,3,0x32,0x72)==PointerReply::Accepted);
 assert(classifyPointerReply(wrong,2,0x31,0x71)==PointerReply::Uncertain);
 assert(classifyPointerReply(reject,3,0x31,0x71)==PointerReply::Rejected);
 assert(classifyPointerReply(pending,3,0x31,0x71)==PointerReply::Uncertain);
 assert(classifyPointerReply(start,1,0x31,0x71)==PointerReply::Uncertain);
}
