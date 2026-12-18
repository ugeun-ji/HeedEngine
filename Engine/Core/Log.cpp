#include "Core/Log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <string>

namespace heed
{

namespace
{
FILE* GLogFile = nullptr;
}

void LogInit(const char* FileName)
{
    char ExePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, ExePath, MAX_PATH);

    std::string Path = ExePath;
    const size_t Slash = Path.find_last_of("\\/");
    Path = (Slash == std::string::npos ? std::string() : Path.substr(0, Slash + 1)) + FileName;

    fopen_s(&GLogFile, Path.c_str(), "w");
}

void LogShutdown()
{
    if (GLogFile)
    {
        fclose(GLogFile);
        GLogFile = nullptr;
    }
}

void Log(const char* Fmt, ...)
{
    char Buffer[2048];
    va_list Args;
    va_start(Args, Fmt);
    vsnprintf(Buffer, sizeof(Buffer) - 2, Fmt, Args);
    va_end(Args);
    strcat_s(Buffer, "\n");

    OutputDebugStringA(Buffer);
    if (GLogFile)
    {
        fputs(Buffer, GLogFile);
        fflush(GLogFile);
    }
}

} // namespace heed
