"""Generate an isolated test window. No user configuration, MIDI port or tray icon."""
from pathlib import Path
p=Path("build-lab")
s=Path("src/ui.hpp").read_text().replace('"audio.hpp"','"instrumented.hpp"')
s=s.replace("PianoBridge.Gui","PB.Latency.Study").replace('L"PianoBridge"','L"PB Audio Study"')
s=s.replace("Shell_NotifyIconW(NIM_ADD, &tray);","").replace("config(false);","")
s=s.replace("    HWND win{};",'''    vector<double> stamps;unsigned first=0,last=0;
 int activity=0;std::thread generator;std::atomic<bool> stop{};
 void test(){
  trace.init(65);stamps.reserve(15000);
  auto list=devices();
  auto it=std::find_if(list.begin(),list.end(),[](auto& d){return d.playback&&d.name.find(L"X41Q")!=wstring::npos;});
  if(it==list.end()||it->id==default_out())throw HRESULT(E_FAIL);
  names[0]={it->name};names[1]={L"Simulated MIDI"};
  selected_id[0]=it->id;selected_id[1]=L"simulation";
  audio=std::make_unique<audio_engine>(audio_config{*it,default_out(),false,true,win,&wake});
  midi=std::make_unique<midi_monitor>();midi->wake=&wake;
  generator=std::thread([&]{
   int k=0;
   while(!stop){
    audio->stats.level[0]=.08f+.07f*sin(k*.15);
    audio->stats.level[1]=.15f+.12f*cos(k*.23);
    midi->accept(0x40b0|((k%128)<<16),0);unsigned key=(48+k%33)<<8;
    midi->accept(0x90|key|(((k*13)%125+1)<<16),0);
    Sleep(16);midi->accept(0x80|key,0);++k;
   }
  });
  SetTimer(win,42,10000,nullptr);
 }
 void phase(){
  printf("phase=%d qpc=%.4f visible=%d frames=%zu gpu=%d first=%u last=%u\\\\n",activity,now(),IsWindowVisible(win),stamps.size(),!!swap,first,last);
  if(activity++==0)hide();
  else if(activity==2){ShowWindow(win,SW_SHOWNOACTIVATE);animation();paint_later();}
  else{
   KillTimer(win,42);stop=true;generator.join();
   audio->finish();trace.save();auto f=fopen("report.txt","w");audio->stats.report(f);fclose(f);
   f=fopen("frames.csv","w");fprintf(f,"time\\\\n");for(double t:stamps)fprintf(f,"%.5f\\\\n",t);fclose(f);
   DestroyWindow(win);
  }
 }
 HWND win{};''')
s=s.replace('        end();','''        end();
        stamps.push_back(now());if(swap){DXGI_FRAME_STATISTICS f{};if(swap->GetFrameStatistics(&f)==S_OK){if(!first)first=f.PresentCount;last=f.PresentCount;}}''')
s=s.replace('refresh();\n            return 0;\n        }\n        case WM_SETTINGCHANGE','test();\n            return 0;\n        }\n        case WM_SETTINGCHANGE')
s=s.replace('case WM_TIMER:', 'case WM_TIMER:if(w==42){phase();return 0;}return 0;')
s=s.replace('ShowWindow(win, SW_SHOW);','ShowWindow(win, SW_SHOWNOACTIVATE);')
s=s.replace('int item = hit(', 'return 0;int item = hit(').replace('case WM_KEYDOWN:', 'case WM_KEYDOWN:return 0;')
(p/'studyui.hpp').write_text(s)

