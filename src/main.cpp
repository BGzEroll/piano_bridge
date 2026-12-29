#include "windows.hpp"
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
 int n;auto args=CommandLineToArgvW(GetCommandLineW(),&n);
 if(n!=3)return 1;
 apartment com;auto log=_wfopen(args[2],L"wb");if(!log)return 2;probe(log);fclose(log);LocalFree(args);
 return 0;
}
