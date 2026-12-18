#pragma once

#include "Core/Handle.h"

#include <vector>

namespace heed
{

using HEntity = HHandle<struct EntityTag>;

// 엔티티는 데이터가 없다. 번호표 발급과 회수만 한다.
class HEntityPool
{
public:
    HEntity Create()
    {
        uint32_t Index;
        if (!FreeList.empty())
        {
            Index = FreeList.back();
            FreeList.pop_back();
        }
        else
        {
            Index = static_cast<uint32_t>(Gens.size());
            Gens.push_back(0);
        }

        ++AliveNum;

        return HEntity{ Index, Gens[Index] };
    }

    void Destroy(HEntity E)
    {
        if (!IsAlive(E))
        {
            return;
        }

        ++Gens[E.Index];
        FreeList.push_back(E.Index);
        --AliveNum;
    }

    bool IsAlive(HEntity E) const { return E.Index < Gens.size() && Gens[E.Index] == E.Gen; }
    uint32_t AliveCount() const { return AliveNum; }

private:
    std::vector<uint32_t> Gens;
    std::vector<uint32_t> FreeList;
    uint32_t AliveNum = 0;
};

} // namespace heed
