#include <windows.h>
#include <cstdio>
#include <cwchar>
int wmain(int n,wchar_t**args){
 if(n!=3)return 2;
 DWORD id=wcstoul(args[1],nullptr,10);
 HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,id);
 wchar_t path[1024]{};DWORD len=1024;
 if(!p||!QueryFullProcessImageNameW(p,0,path,&len)||_wcsicmp(path,args[2]))return 3;
 HWND h=FindWindowW(L"PB.Phase.Trial",L"PB Phase Lab");DWORD own=0;
 auto tid=GetWindowThreadProcessId(h,&own);
 if(!tid||own!=id)return 4;
 LARGE_INTEGER q{},f{};QueryPerformanceCounter(&q);QueryPerformanceFrequency(&f);
 printf("shortened_end_qpc=%.5f\n",1000.*q.QuadPart/f.QuadPart);
 if(!PostThreadMessageW(tid,WM_QUIT,0,0))return 5;
 auto status=WaitForSingleObject(p,8000);CloseHandle(p);
 return status!=WAIT_OBJECT_0;
}
