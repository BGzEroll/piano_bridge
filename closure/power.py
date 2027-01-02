from pathlib import Path
import subprocess
p=Path("build/closure/old/asio/api.hpp")
s=p.read_text().replace('PianoBridgeLab','PianoBridgePowerLab')
s=s.replace("configured |= active;",'''if(active){
                DWORD actual=0,b=0;
                if(cfg->dev(0,i,&actual,4)||cfg->dev(11,i,&b,4))throw E_FAIL;
                printf("actual_flags=%08lx actual_size=%lu\\n",actual,b);
                if(((actual^flags)&0x80260000u)||b!=32)throw E_FAIL;
            }
            configured |= active;''')
p.write_text(s)
s=subprocess.check_output(['git','show','976057b:finalize/input.cpp'],text=True)
s=s.replace("int block = atoi(argv[1])","int mode=atoi(argv[1]),block=32").replace("rec.open(block);","rec.open(block,mode);").replace("rec.prepare(block, 12500, 16);","rec.prepare(block,12500,16|mode);")
s=s.replace('k < 8','k < 10').replace('notes.log.size() == 8','notes.log.size() == 10').replace('notes.log.size() != 8','notes.log.size() != 10')
s=s.replace("double start = now(), cost = asio::cpu();",'''ULONG64 c0,c1;QueryProcessCycleTime(GetCurrentProcess(),&c0);
        ULARGE_INTEGER idle0{},idle1{},k0{},k1{},u0{},u1{};
        GetSystemTimes((FILETIME*)&idle0,(FILETIME*)&k0,(FILETIME*)&u0);
        double start = now(), cost = asio::cpu();''').replace('        rec.write(','''        QueryProcessCycleTime(GetCurrentProcess(),&c1);
        GetSystemTimes((FILETIME*)&idle1,(FILETIME*)&k1,(FILETIME*)&u1);
        printf("cycles=%llu system_pct=%.3f\\n",c1-c0,100.-100.*(idle1.QuadPart-idle0.QuadPart)/(k1.QuadPart-k0.QuadPart+u1.QuadPart-u0.QuadPart));
        rec.write(''')
Path('build/closure/power.cpp').write_text(s)
