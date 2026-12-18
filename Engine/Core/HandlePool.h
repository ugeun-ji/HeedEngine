#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace heed
{

// 핸들로 값을 보관하는 풀. RHI 리소스(버퍼, 파이프라인 등)에 쓴다.
template <typename HandleT, typename T>
class HHandlePool
{
public:
    HandleT Add(T Value)
    {
        uint32_t Index;
        if (!FreeList.empty())
        {
            Index = FreeList.back();
            FreeList.pop_back();
        }
        else
        {
            Index = static_cast<uint32_t>(Slots.size());
            Slots.emplace_back();
        }

        HSlot& S = Slots[Index];
        S.Value = std::move(Value);
        S.bUsed = true;

        return HandleT{ Index, S.Gen };
    }

    bool IsAlive(HandleT Hnd) const
    {
        return Hnd.Index < Slots.size() && Slots[Hnd.Index].bUsed && Slots[Hnd.Index].Gen == Hnd.Gen;
    }

    T* Get(HandleT Hnd)
    {
        return IsAlive(Hnd) ? &Slots[Hnd.Index].Value : nullptr;
    }

    // 꺼낸 값은 Out으로 넘긴다. 호출 측이 지연 해제 등에 쓸 수 있게.
    bool Remove(HandleT Hnd, T& Out)
    {
        if (!IsAlive(Hnd))
        {
            return false;
        }

        HSlot& S = Slots[Hnd.Index];
        Out = std::move(S.Value);
        S.Value = T{};
        S.bUsed = false;
        ++S.Gen;
        FreeList.push_back(Hnd.Index);

        return true;
    }

    template <typename Func>
    void ForEach(Func&& Fn)
    {
        for (HSlot& S : Slots)
        {
            if (S.bUsed)
            {
                Fn(S.Value);
            }
        }
    }

private:
    struct HSlot
    {
        T Value{};
        uint32_t Gen = 0;
        bool bUsed = false;
    };

    std::vector<HSlot> Slots;
    std::vector<uint32_t> FreeList;
};

} // namespace heed
