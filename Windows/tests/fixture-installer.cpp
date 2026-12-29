#include <windows.h>

int WINAPI recordInstallOutcome(HWND,LPCWSTR,LPCWSTR,UINT){return IDOK;}
#define MessageBoxW recordInstallOutcome
#include "update_install.cpp"
