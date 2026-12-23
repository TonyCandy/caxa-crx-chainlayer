#include "StdAfx.h"
#include "CxTrace.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>

namespace
{

void GetTracePath(wchar_t* pszBuf, size_t nBuf)
{
    wchar_t szTemp[MAX_PATH] = { 0 };

    const DWORD dwLen = ::GetTempPathW(MAX_PATH, szTemp);
    if (dwLen == 0 || dwLen >= MAX_PATH)
    {
        wcscpy_s(pszBuf, nBuf, L"cxchain_trace.log");
        return;
    }

    swprintf_s(pszBuf, nBuf, L"%scxchain_trace.log", szTemp);
}

} // namespace

void CxTrace(const wchar_t* pszFmt, ...)
{
    if (pszFmt == NULL)
        return;

    wchar_t szPath[MAX_PATH * 2] = { 0 };
    GetTracePath(szPath, _countof(szPath));

    FILE* fp = NULL;
    if (_wfopen_s(&fp, szPath, L"a") != 0 || fp == NULL)
        return;

    SYSTEMTIME st;
    ::GetLocalTime(&st);
    fwprintf(fp, L"[%02u:%02u:%02u.%03u] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    va_list args;
    va_start(args, pszFmt);
    vfwprintf(fp, pszFmt, args);
    va_end(args);

    fwprintf(fp, L"\n");
    fclose(fp);
}
