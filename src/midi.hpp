#pragma once
#include "windows.hpp"
#include "stats.hpp"

struct midi_router{
 struct message{DWORD data,stamp;double time;MIDIHDR* sysex;};
 static constexpr unsigned capacity=8192;
 std::array<message,capacity> queue{};
 std::atomic<unsigned> head{},tail{},lost{},errors{},count{};
 std::atomic<DWORD> last{},timestamp{},note{};
 std::atomic<int> sustain{},keys{};
 std::atomic<double> elapsed{};
 distribution timing;
 event wake;
 std::atomic<bool> stopping{};
 std::thread worker;
 HMIDIIN input{};
 vector<HMIDIOUT> outputs;
 struct buffer{MIDIHDR hdr{};char data[16384];};
 buffer buffers[4];
 bool held[16][128]{};
 DWORD previous{};
 unsigned backwards{};

 static void CALLBACK receive(HMIDIIN,UINT type,DWORD_PTR instance,DWORD_PTR a,DWORD_PTR b){
 auto& self=*reinterpret_cast<midi_router*>(instance);
 if(type==MIM_ERROR||type==MIM_LONGERROR)++self.errors;
 bool long_msg=type==MIM_LONGDATA||type==MIM_LONGERROR;
 if(self.stopping||(!long_msg&&type!=MIM_DATA&&type!=MIM_MOREDATA))return;
 auto pos=self.head.load(std::memory_order_relaxed);
 if(pos-self.tail.load(std::memory_order_acquire)==capacity){++self.lost;return;}
 self.queue[pos%capacity]={long_msg?0:DWORD(a),DWORD(b),now(),long_msg?reinterpret_cast<MIDIHDR*>(a):nullptr};
 self.head.store(pos+1,std::memory_order_release);self.wake.signal();
 }
 void monitor(DWORD data){
 DWORD op=data&0xf0,k=(data>>8)&127,v=(data>>16)&127;
 if(op==0x90||op==0x80){
 bool on=op==0x90&&v;
 auto& key=held[data&15][k];keys+=int(on)-int(key);key=on;
 note=data;
 }
 if(op==0xb0&&k==64)sustain=v;
 last=data;
 }
 void dispatch(message m){
 if(m.sysex){
 auto h=m.sysex;
 if(h->dwBytesRecorded){
 for(auto out:outputs){
 MIDIHDR tx{};tx.lpData=h->lpData;tx.dwBufferLength=h->dwBytesRecorded;
 if(midiOutPrepareHeader(out,&tx,sizeof tx)){++errors;continue;}
 if(midiOutLongMsg(out,&tx,sizeof tx))++errors;
 while(midiOutUnprepareHeader(out,&tx,sizeof tx)==MIDIERR_STILLPLAYING)Sleep(1);
 }
 }
 if(!stopping&&midiInAddBuffer(input,h,sizeof *h))++errors;
 }else{
 for(auto out:outputs)if(midiOutShortMsg(out,m.data))++errors;
 monitor(m.data);
 }
 double delay=now()-m.time;elapsed=delay;timing.add(delay);
 if(int32_t(m.stamp-previous)<0)++backwards;
 timestamp=previous=m.stamp;++count;
 }
 void consume(){
 priority pr;
 for(;;){
 WaitForSingleObject(wake.h,INFINITE);
 unsigned pos=tail.load();
 while(pos!=head.load(std::memory_order_acquire)){
 auto m=queue[pos%capacity];tail.store(++pos,std::memory_order_release);
 dispatch(m);
 }
 if(stopping)break;
 }
 }
 void start(UINT id,const vector<UINT>& dest){
 auto verify=[](MMRESULT r){if(r)throw r;};
 for(auto i:dest){HMIDIOUT out;verify(midiOutOpen(&out,i,0,0,0));outputs.push_back(out);}
 verify(midiInOpen(&input,id,DWORD_PTR(receive),DWORD_PTR(this),CALLBACK_FUNCTION|MIDI_IO_STATUS));
 for(auto& b:buffers){
 b.hdr.lpData=b.data;b.hdr.dwBufferLength=sizeof b.data;
 verify(midiInPrepareHeader(input,&b.hdr,sizeof b.hdr));verify(midiInAddBuffer(input,&b.hdr,sizeof b.hdr));
 }
 now();worker=std::thread([this]{consume();});verify(midiInStart(input));
 }
 void finish(){
 if(input)midiInStop(input);
 stopping=true;wake.signal();if(worker.joinable())worker.join();
 if(input){
 midiInReset(input);
 for(auto& b:buffers)midiInUnprepareHeader(input,&b.hdr,sizeof b.hdr);
 midiInClose(input);input=nullptr;
 }
 for(auto out:outputs){
 for(int ch=0;ch<16;ch++)for(int k=0;k<128;k++)if(held[ch][k])midiOutShortMsg(out,(k<<8)|0x80|ch);
 midiOutClose(out);
 }
 outputs.clear();
 }
 ~midi_router(){finish();}
 void report(FILE* log){
 fprintf(log,"MIDI n=%u lost=%u errors=%u backwards=%u held=%d cc64=%d\n",count.load(),lost.load(),errors.load(),backwards,keys.load(),sustain.load());
 timing.print(log,"dispatch");
 }
};
