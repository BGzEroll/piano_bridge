#define PB_MODEL_COMPARISON
#include "phase.hpp"
#include "clock_fit.hpp"
#include <cstdio>
#include <vector>
#include <array>
#include <string>
#include <fstream>
#include <cmath>
using namespace std;
template<size_t N> using row=array<double,N>;
template<size_t N> vector<row<N>> records(string path){
    ifstream file(path,ios::binary|ios::ate);
    if(!file)exit(2);
    auto length=file.tellg();
    vector<row<N>> v(length/sizeof(row<N>));
    file.seekg(0);file.read((char*)v.data(),v.size()*sizeof(row<N>));
    return v;
}
void replay(const vector<row<37>>& r,const vector<row<7>>& c,int mode,double a,double slew){
    double ir=r[0][33],rate=r[0][34],packet=r[0][35],period=r[0][36];
    double fir=ceil(24*max(1.,ir/rate))*2000/ir;
    phase_control ctrl(packet,period,fir);
    ctrl.mode=mode;ctrl.slew=slew;ctrl.amount=a;
    double prev=0,lp=0,integral=0,correction=0,last=0,fill=0,pred=0,energy=0,step=0;
    double sum=0,lower=0,lo=1e6,hi=-1e6,worst=1e6,peak=0,accum=0;
    double worstDeviation=0,meanCorr=0,firstLoss=-1;
    size_t idx=0,admissible=0,position=0;
    int valid=0,lost=0,miss=0;bool started=false;
    clock_fit in_fit,out_fit;
    for(auto& block:r){
        double wake=block[0],frames=block[10],need=frames*1000/rate;
        double physical=block[4],pos=(block[8]+frames)*1000/rate;
        double dt=block[31];
        auto drain=[&](double to){
            while(idx<c.size()&&c[idx][0]<=to){
                auto& in=c[idx++];
                last=in[0];fill+=in[4]*1000/ir;
                ctrl.arrive(in[2]*1000/ir,in[1],last);
                in_fit.add(in[1],in[2]*1000/ir);
            }
        };
        drain(wake);
        ctrl.plan(wake,pred,pos);
        double ref=ctrl.ref,deadline=ctrl.deadline,L=ctrl.target;
        if(mode<0){
            ref=pred&&abs(pred-wake)<.45*period?pred:wake;
            deadline=ref+period*(mode==-3?.72:.89);
            if(mode==-3)ref=wake;
            L=period+fir+(mode==-3?1.5:1.3)-(mode==-3?.55*min(packet,period):a*period);
        }
        pred=physical>0?physical+need-2*period:0;
        if(pred)out_fit.add(pred,pos);
        double req=need*(1+correction*1e-6);
        auto target=[&]{return L+packet+(mode<0?last:ctrl.input.epoch)-ref+need-period;};
        double submit=wake;
        while(idx<c.size()&&c[idx][0]<=deadline&&(started?fill<req+fir:target()<req+fir)){
            submit=c[idx][0];drain(submit);
        }
        ctrl.cost(dt);
        double latest=physical>0?physical-period:wake+period;
        while(admissible<c.size()&&c[admissible][0]<=latest-dt)++admissible;
        if(!started){
            double want=std::max(target(),req+fir);
            if(fill<want)continue;
            fill=ceil(want*.001*ir)*1000/ir;started=true;lp=0;
        }
        if(fill+1000/ir<req+fir||submit+dt>=latest){
            if(firstLoss<0)firstLoss=(wake-r[0][0])*.001;
            if(submit+dt>=latest)++miss;else ++lost;
            started=false;continue;
        }
        double error=fill-target();
        double next;
        if(mode<0){
            lp+=period/(650+period)*(error-lp);
            integral=clamp(integral+lp*period*.055,-3000.,3000.);
            next=clamp(480*lp+integral+(mode==-2?in_fit.ppm-out_fit.ppm:0.),-5000.,5000.);
        }else next=ctrl.correct(error+L);
        double first=c[idx-1][3]+c[idx-1][4]-fill*.001*ir;
        while(position+1<idx&&c[position+1][3]<=first+1e-4)++position;
        double captured=c[position][1]+(first-c[position][3])*1000/ir;
        if(physical>0&&admissible&&wake-r[0][0]>1000){
            auto& final=c[admissible-1];
            double bound=physical-final[1]-final[4]*1000/ir+req+fir;
            double latency=physical-captured;
            ++valid;sum+=latency;lower+=bound;
            lo=min(lo,latency);hi=max(hi,latency);worst=min(worst,latest-submit-dt);
            peak=max(peak,abs(correction));energy+=correction*correction;step+=pow(next-correction,2);meanCorr+=correction;
            accum+=correction*need*.000001;
            worstDeviation=max(worstDeviation,abs(latency-block[27]));
        }
        fill-=req;prev=next;correction=next;
    }
    printf("%d,%.4f,%.0f,%d,%d,%d,%.3f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
        mode,a,slew,valid,lost,miss,firstLoss,sum/valid,lo,hi,lower/valid,worst,meanCorr/valid,sqrt(energy/valid),sqrt(step/valid),peak,accum);
}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    auto r=records<37>(string(argv[1])+"/blocks.bin");
    auto c=records<7>(string(argv[1])+"/packets.bin");
    puts("mode,advance,slew,n,under,miss,first_loss,mean,min,max,causal,min_margin,mean_corr,rms,step,peak,integral_ms");
    for(int mode:{-3,-1,-2,0,1,2,3}){
        replay(r,c,mode,.85,125);
        if(mode==0||mode==-1)for(double a:{.875,.90,.925,.95})replay(r,c,mode,a,125);
        if(mode==2)for(double slew:{75.,100.,160.,200.})replay(r,c,mode,.85,slew);
    }
}
