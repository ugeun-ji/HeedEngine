#include "Core/Schedule.h"

#include "Core/Log.h"
#include "Core/World.h"

#include <chrono>
#include <cstdlib>

namespace heed
{

namespace
{
double NowMs()
{
    using namespace std::chrono;

    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

[[noreturn]] void Fatal(const char* Message, const std::string& Detail)
{
    Log("[Schedule] FATAL: %s '%s'", Message, Detail.c_str());
    std::abort();
}
} // namespace

HSchedule::HStage* HSchedule::FindStage(const std::string& StageName)
{
    for (HStage& S : StageList)
    {
        if (S.Name == StageName)
        {
            return &S;
        }
    }

    return nullptr;
}

HSchedule& HSchedule::AddStage(std::string StageName, const std::string& After)
{
    if (FindStage(StageName))
    {
        Fatal("duplicate stage", StageName);
    }

    HStage NewStage;
    NewStage.Name = std::move(StageName);
    if (After.empty())
    {
        StageList.push_back(std::move(NewStage));
        return *this;
    }

    for (size_t I = 0; I < StageList.size(); ++I)
    {
        if (StageList[I].Name == After)
        {
            StageList.insert(StageList.begin() + static_cast<std::ptrdiff_t>(I + 1), std::move(NewStage));
            return *this;
        }
    }

    Fatal("unknown stage to insert after", After);
}

HSchedule& HSchedule::AddSystem(const std::string& StageName, std::string SystemName, HSystemFn Fn)
{
    HStage* S = FindStage(StageName);
    if (!S)
    {
        Fatal("unknown stage", StageName);
    }

    HEntry E;
    E.Name = std::move(SystemName);
    E.Fn = std::move(Fn);
    S->Systems.push_back(std::move(E));

    return *this;
}

HSchedule& HSchedule::SetStageHooks(const std::string& StageName, HHook OnEnter, HHook OnExit)
{
    HStage* S = FindStage(StageName);
    if (!S)
    {
        Fatal("unknown stage", StageName);
    }

    S->OnEnter = std::move(OnEnter);
    S->OnExit = std::move(OnExit);

    return *this;
}

void HSchedule::SetEnabled(const std::string& SystemName, bool bEnabled)
{
    for (HStage& S : StageList)
    {
        for (HEntry& E : S.Systems)
        {
            if (E.Name == SystemName)
            {
                E.bEnabled = bEnabled;
            }
        }
    }
}

void HSchedule::Run(HWorld& W, float Dt, const HWorld* MainWorld)
{
    const double Start = NowMs();
    HSystemContext Ctx{ W, Dt, TickCount, MainWorld };

    for (HStage& S : StageList)
    {
        if (S.OnEnter.Fn)
        {
            S.OnEnter.Fn(W);
        }

        for (HEntry& E : S.Systems)
        {
            if (!E.bEnabled)
            {
                E.LastMs = 0.0;
                continue;
            }

            const double SystemStart = NowMs();
            E.Fn(Ctx);
            E.LastMs = NowMs() - SystemStart;
            E.TotalMs += E.LastMs;
            ++E.RunCount;
        }

        if (S.OnExit.Fn)
        {
            S.OnExit.Fn(W);
        }
    }

    W.ClearEvents();

    ++TickCount;
    LastTotalMs = NowMs() - Start;
}

void HSchedule::LogStats() const
{
    Log("schedule '%s': %llu ticks", Name.c_str(), static_cast<unsigned long long>(TickCount));
    int Order = 0;
    for (const HStage& S : StageList)
    {
        Log("  [%s]", S.Name.c_str());
        if (S.OnEnter.Fn)
        {
            Log("        (enter) %s", S.OnEnter.Name.c_str());
        }

        for (const HEntry& E : S.Systems)
        {
            Log("    %2d. %-26s %8.4f ms avg%s", ++Order, E.Name.c_str(),
                E.RunCount ? E.TotalMs / E.RunCount : 0.0, E.bEnabled ? "" : " (disabled)");
        }

        if (S.OnExit.Fn)
        {
            Log("        (exit)  %s", S.OnExit.Name.c_str());
        }
    }
}

} // namespace heed
