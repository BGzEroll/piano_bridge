from pathlib import Path
src=Path('src/main.cpp').read_text()
i=src.index('            return asio::helper')
j=src.index(';',i)+1
src=src[:i]+'''            if(n==2)return 0;
            auto handle=[&](int i){return (HANDLE)wcstoull(args[i],nullptr,10);};
            asio::mapping shared(handle(2));
            int32_t buf[32]{};
            uint64_t pos=0;
            shared.data->publish(buf,buf,0,now());
            SetEvent(handle(4));
            while(WaitForSingleObject(handle(3),3)==WAIT_TIMEOUT){
                for(int i=0;i<4;i++)shared.data->publish(buf,buf,pos+=32,now());
                if(shared.data->armed.exchange(false))SetEvent(handle(4));
            }
            Sleep(INFINITE);
            return 0;''' +src[j:]
Path('build/closure/hung.cpp').write_text(src)
s=Path('finalize/gui.cpp').read_text()
s=s.replace('    confirm_sound();','    if(!GetEnvironmentVariableW(L"PB_TEST_FAKE",nullptr,0))confirm_sound();')
s=s.replace('    key(VK_UP);','''    key(VK_UP);
    auto begin=now();''')
s=s.replace('    Sleep(400);','''    printf("select_off_ms=%.3f\\n",now()-begin);
    Sleep(100);
    DWORD_PTR result=0;
    printf("ui_responsive=%d\\n",!!SendMessageTimeoutW(h,WM_NULL,0,0,SMTO_ABORTIFHUNG,200,&result));''')
s=s.replace('    Sleep(1500);\n    printf("input_restored','    Sleep(1900);\n    printf("input_restored')
s=s.replace('    printf("input_restored=%d\\n", child(pid) && host != child(pid));','''    printf("input_restored=%d\\n", child(pid) && host != child(pid));
    NOTIFYICONIDENTIFIER icon{};
    icon.cbSize=sizeof icon;icon.hWnd=h;icon.uID=1;RECT r{};
    printf("piano_icon=%08lx\\n",Shell_NotifyIconGetRect(&icon,&r));
    auto name=L"PianoBridge.ASIO."+std::to_wstring(pid);
    HDESK private_desk=OpenDesktopW(name.c_str(),0,FALSE,DESKTOP_ENUMERATE|DESKTOP_READOBJECTS);
    struct info{DWORD id;int count;int visible;} state{child(pid),0,0};
    auto count=[](HWND w,LPARAM ptr)->BOOL{
         auto &s=*(info*)ptr;
         DWORD id;GetWindowThreadProcessId(w,&id);
         if(id==s.id){s.count++;s.visible+=!!IsWindowVisible(w);}
         return TRUE;
    };
    EnumWindows(count,(LPARAM)&state);
    printf("public_host_windows=%d\\n",state.count);
    state.count=state.visible=0;
    if(private_desk){EnumDesktopWindows(private_desk,count,(LPARAM)&state);CloseDesktop(private_desk);}
    printf("private_host_windows=%d visible=%d\\n",state.count,state.visible);''')
Path("build/closure/gui.cpp").write_text('#include "windows.hpp"\n#include <shellapi.h>\n'+s)
