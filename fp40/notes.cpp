#include "windows.hpp"
#include <cstdio>
struct note {
 HMIDIOUT port=nullptr;
 bool send(int op,int key,int value){return !midiOutShortMsg(port,op|(key<<8)|(value<<16));}
 ~note(){if(port){send(0x80,60,0);send(0xb0,64,0);midiOutClose(port);}}
};
int main(int argc,char**argv){
 note n;
 for(UINT i=0;i<midiOutGetNumDevs();++i){
 MIDIOUTCAPSW c{};midiOutGetDevCapsW(i,&c,sizeof c);
 printf("%u %s\n",i,utf8(c.szPname).c_str());
 if(wstring(c.szPname)==L"Roland Digital Piano" && argc==2){
 if(midiOutOpen(&n.port,i,0,0,CALLBACK_NULL))return 2;
 break;
 }}
 if(!n.port)return 1;
 int count=std::clamp(atoi(argv[1]),1,6);
 for(int k=0;k<count;k++){
 int velocity=k%2?29:19;
 bool pedal=(k==5);
 if(pedal)n.send(0xb0,64,80);
 double t=now();
 if(!n.send(0x90,60,velocity))return 3;
 double sent=now();Sleep(135);
 n.send(0x80,60,0);double off=now();
 if(pedal){Sleep(280);n.send(0xb0,64,0);}
 printf("note %.5f %.5f %.5f %d %d\n",t,sent,off,velocity,pedal);
 Sleep(622+k*17);
 }
}
