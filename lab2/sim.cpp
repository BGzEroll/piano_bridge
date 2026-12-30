#define PB_MODEL_COMPARISON
#include "phase.hpp"
#include <random>
#include <cstdio>
#include <vector>
#include <cstdlib>
#include <string>
using namespace std;
int main(int argc,char** argv){
 const int mode=atoi(argv[1]),in=atoi(argv[2]),out=atoi(argv[3]),seconds=atoi(argv[4]);
 const double ppm=atof(argv[5]),jitter=atof(argv[6]),phase=atof(argv[7]);
 int step=atoi(argv[8]); phase_control c(in,out,1);
 c.mode=mode;c.slew=atof(argv[9]);c.amount=atof(argv[10]);
 mt19937 g(5001);
 auto rnd=[&]{return generate_canonical<double,32>(g);};
 double actual=ppm,now=0,at=phase,next=phase,nom=0,remain=0;
 double last=0,earliest=1e9,under_at=-1,highest=-1e6,lowest=1e6,peak=0;
 double sum=0,rms=0,obs=0,diff=0,mean=0,previous=0,p99=0;
 double lp=0,integral=0,correct=0;
 int n=0,under=0;
 bool playing=false;
 const int blocks=seconds*1000/out;
 for(int i=0;i<blocks;i++){
    double ref=double(i)*out;
    if(step==1)actual=ppm+50*sin(ref/42100.);
    if(step==2)actual=i<blocks/4?0:i<blocks/2?ppm:i<blocks*3/4?-ppm:0;
    if(step==3)actual=ppm+40*sin(ref/12000.);
    double wake=ref+(.8*rnd()-.3)*min(.95,.06*out)+jitter*rnd()*(g()%600==0?3:1);
    double predicted=ref+(rnd()-.5)*.035;
    double need=out*(1+correct*1e-6)+1;
    auto drain=[&](double to){
        while(at<=to){
            last=at;
            nom+=in;
            c.arrive(nom,next+.02*(rnd()-.5),at);
            remain+=in;
            next+=in/(1+actual*1e-6);
            at=max(at,next+jitter*rnd()*(g()%700==0?3:1));
        }
    };
    drain(wake);
    c.plan(wake,predicted,ref);
    double target=c.target;
    if(mode<0){target=out+1+(mode==-3?1.5:1.3)-(mode==-3?.55*min(in,out):c.amount*out);c.deadline=ref+out*(mode==-3?.72:.89);}
    auto age=[&]{return c.ref-(mode<0?last:c.input.epoch);};
    double commit=wake;
    while(at<=c.deadline && (playing?remain<need:target+in-age()<need)){
        commit=at;drain(at);
    }
    double cost=.02+.016*rnd()+(g()%1000==0?.09:0);
    c.cost(cost);
    if(!playing){
        double want=max(need,target+in-age());
        if(remain<want)continue;
        remain=want;playing=true;
    }
    if(remain+1e-6<need||commit+cost>=ref+out){
        if(under++==0)under_at=ref*.001;
        playing=false;continue;
    }
    double L=remain-in+age();
    double real=remain-in+ref-next+in/(1+actual*1e-6);
    remain-=out*(1+correct*1e-6);
    if(mode<0){
      lp+=out/(650.+out)*(L-target-lp);
      integral=clamp(integral+lp*out*.055,-3000.,3000.);
      correct=clamp(lp*480+integral+(mode==-2?c.drift:0),-5000.,5000.);
    }else correct=c.correct(L);
    if(ref>1000){
        ++n;
        sum+=real;rms+=pow(correct-actual,2);obs+=pow(c.drift-actual,2);
        diff+=pow(correct-previous,2);mean+=correct;
        peak=max(peak,abs(correct-actual));earliest=min(earliest,ref+out-commit-cost);
        highest=max(highest,real);lowest=min(lowest,real);
    }
    previous=correct;
    if(argc>11&&i%atoi(argv[11])==0)printf("%.2f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%d\n",ref,actual,c.drift,correct,real,remain,c.target,c.reduction,c.danger,c.guard,c.input.residual,c.output.residual,under);
 }
 if(argc==11)printf("%d,%d,%d,%d,%.2f,%.3f,%.3f,%d,%.0f,%.3f,%d,%d,%.3f,%.5f,%.5f,%.5f,%.5f,%.4f,%.4f,%.4f,%.5f,%.3f\n",mode,in,out,seconds,ppm,jitter,phase,step,c.slew,c.amount,n,under,under_at,sum/n,lowest,highest,earliest,mean/n,sqrt(rms/n),sqrt(obs/n),sqrt(diff/n),peak);
}
