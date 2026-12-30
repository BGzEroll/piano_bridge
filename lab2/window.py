from pathlib import Path
src=Path("src/ui.hpp").read_text().replace('#include "audio.hpp"','#include "test_audio.hpp"')
src=src.replace("PianoBridge.Gui","PB.Phase.Trial").replace('L"PianoBridge"','L"PB Phase Lab"')
src=src.replace("init();","init();",1).replace("config(false);","").replace("Shell_NotifyIconW(NIM_ADD, &tray);","")
i=src.index("            monitor = enumerator();")
j=src.index("            return 0;",i)
src=src[:i]+'''            names[0]={L"X41Q"};names[1]={L"模拟输入"};
            selected_id[0]=source.id;selected_id[1]=L"Test";
            audio=std::make_unique<audio_engine>(audio_config{source,destination,false,win,&wake});
            midi=std::make_unique<midi_monitor>();midi->wake=&wake;
            SetTimer(win,44,250,nullptr);
'''+src[j:]
src=src.replace("        end();","        end();rec.ui.push_back({now(),double(rec.stage.load())});")
i=src.index("        case WM_APP + 3:")
j=src.index("        case WM_MOUSEMOVE:",i)
src=src[:i]+'''        case WM_APP + 3:
        case WM_DEVICECHANGE:
        case WM_APP + 2:return 0;
        case WM_TIMER:{
            if(w==45){
                static unsigned key=0;
                if(key)midi->accept(0x80|(key<<8),0);
                unsigned step=unsigned((now()-rec.t0)*.02);
                key=36+step%45;
                audio->stats.level[0]=.42f+.3f*sin(step*.35f);
                audio->stats.level[1]=.54f+.3f*cos(step*.31f);
                midi->accept(0x40b0|((step*5%128)<<16),0);
                midi->accept(0x90|(key<<8)|((35+step*7%90)<<16),0);
                return 0;
            }
            if(!rec.t0&&audio->stats.running)rec.t0=now();
            auto elapsed=(now()-rec.t0)*.001;
            if(audio->stats.error||rec.stop_reason||rec.loss||(rec.t0&&elapsed>=duration)){
                audio->finish();if(audio->stats.error)rec.stop_reason=audio->stats.error.load();
                FILE* f=fopen("report.txt","w");audio->stats.report(f);fclose(f);
                DestroyWindow(win);return 0;
            }
            if(!rec.t0)return 0;
            bool show=duration<120?(elapsed>4&&elapsed<14):
                ((elapsed>=30&&elapsed<60)||(elapsed>=935&&elapsed<975)||
                 (elapsed>=3600&&elapsed<3630)||(elapsed>=11000&&elapsed<11030));
            if(show&&!rec.stage){
                rec.stage=1;ShowWindow(win,SW_SHOWNOACTIVATE);animation();paint_later();SetTimer(win,45,17,nullptr);
            }else if(!show&&rec.stage){
                KillTimer(win,45);hide();rec.stage=0;
            }
            return 0;
        }
        case WM_KEYDOWN:return 0;
        case WM_LBUTTONDOWN:return 0;
''' +src[j:]
src=src.replace("        case WM_MOUSEMOVE:\n        case WM_LBUTTONDOWN: {","        case WM_MOUSEMOVE: {")
i=src.index("        case WM_KEYDOWN:",src.index("        case WM_MOUSELEAVE:"))
j=src.index("        case WM_SYSCOMMAND:",i)
src=src[:i]+src[j:]
src=src.replace("ShowWindow(win, SW_SHOW);","ShowWindow(win,SW_HIDE);")
Path("build-cycle/window.hpp").write_text(src)

