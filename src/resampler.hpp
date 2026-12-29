#pragma once
#include <vector>
#include <cmath>
#include <algorithm>
#include <numbers>
#include <cstdint>

struct frame{float l,r;};

// Both ring cursors belong to the same event thread. Hold the FIR history
// behind the read cursor, and reserve half a kernel of future samples.
class resampler{
 static constexpr int half=32, taps=2*half, phases=1024;
 std::vector<float> table;
 std::vector<frame> ring;
 int mask;
 double input, output, target, nominal;
 int64_t write=0, read=0;
 double fraction=0, filtered=0, integral=0;
 bool playing=false;
 public:
 int under=0,over=0;
 double ppm=0;
 resampler(double in,double out,double reserve_ms):table(taps*(phases+1)),input(in),output(out),target(reserve_ms*.001*in+half),nominal(in/out){
 int size=1;while(size<in*.25+target+taps)size*=2;
 mask=size-1;ring.resize(size);
 // Blackman-windowed fractional delay filters, normalized for unity DC.
 double cutoff=.94*std::min(1.,out/in);
 for(int p=0;p<=phases;p++){
 auto h=table.data()+p*taps;
 double sum=0;
 for(int k=0;k<taps;k++){
 double x=k-half+1-double(p)/phases,t=std::numbers::pi*x;
 h[k]=(x==0?cutoff:sin(t*cutoff)/t)*(.42+.5*cos(t/half)+.08*cos(2*t/half));
 sum+=h[k];
 }
 for(int k=0;k<taps;k++)h[k]/=sum;
 }
 }
 double frames()const{return write-read-fraction;}
 double queued_ms()const{return frames()*1000/input;}
 double ratio()const{return nominal*(1+ppm*1e-6);}
 template<class Source>void push(int n,Source get){
 if(write-read+n+half>int64_t(ring.size())){
 ++over;read=write;fraction=0;playing=false;
 }
 for(int i=0;i<n;i++)ring[write++&mask]=get(i);
 }
 template<class Sink>bool pull(int n,double age_ms,double packet_ms,Sink put){
 double needed=n*ratio();
 // Compensate the sawtooth in occupancy caused by discrete packet arrivals.
 double goal=target+std::max(-target+half,(packet_ms-age_ms)*input*.001);
 if(!playing){
 if(frames()<ceil(needed+goal))return false;
 read=write-int64_t(ceil(needed+goal));fraction=0;playing=true;filtered=0;
 }
 if(frames()<needed+half-1){
 playing=false;++under;return false;
 }
 // Time-based gains: low-pass packet jitter before integrating clock error.
 double dt=n/output;
 double err=(frames()-needed-goal)/input;
 filtered+=dt/(.65+dt)*(err-filtered);
 integral=std::clamp(integral+filtered*dt*.055,-.003,.003);
 double next=std::clamp(integral+filtered*.48,-.005,.005)*1e6;
 double step=ratio();
 for(int i=0;i<n;i++){
 auto h=table.data()+int(fraction*phases+.5)*taps;
 int start=int((read-half+1)&mask);
 frame y{};
 for(int k=0;k<taps;k++){
 auto x=ring[(start+k)&mask];
 y.l+=x.l*h[k];y.r+=x.r*h[k];
 }
 put(i,y);fraction+=step;int advance=int(fraction);read+=advance;fraction-=advance;
 }
 ppm=next;return true;
 }
};
