#pragma once

namespace heed
{

// 실행 파일 옆에 FileName으로 로그 파일을 연다. OutputDebugString에도 같이 찍는다.
void LogInit(const char* FileName);
void LogShutdown();
void Log(const char* Fmt, ...);

} // namespace heed
