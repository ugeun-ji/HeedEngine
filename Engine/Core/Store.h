#pragma once

#include "Core/Entity.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace heed
{

class HStoreBase
{
public:
    virtual ~HStoreBase() = default;
    virtual void Remove(HEntity E) = 0;
    virtual bool Has(HEntity E) const = 0;
    virtual size_t Size() const = 0;
};

// 컴포넌트 하나 = 표의 열 하나. sparse set 구조.
//   Sparse[엔티티 Index] -> Dense 위치
//   Dense/Values        -> 빈틈 없이 연속 배치 (순회가 빠름)
// 삭제는 마지막 원소와 자리를 바꾸고 pop (O(1)). 그래서 순회 중 같은 열의 삭제/추가는 금지.
template <typename T>
class HStore final : public HStoreBase
{
public:
    static constexpr uint32_t kNone = UINT32_MAX;

    T& Add(HEntity E, T Value)
    {
        if (E.Index >= Sparse.size())
        {
            Sparse.resize(E.Index + 1, kNone);
        }

        uint32_t& Pos = Sparse[E.Index];
        if (Pos != kNone)
        {
            Dense[Pos] = E;
            Values[Pos] = std::move(Value);

            return Values[Pos];
        }

        Pos = static_cast<uint32_t>(Dense.size());
        Dense.push_back(E);
        Values.push_back(std::move(Value));

        return Values.back();
    }

    T* Get(HEntity E)
    {
        return Has(E) ? &Values[Sparse[E.Index]] : nullptr;
    }

    const T* Get(HEntity E) const
    {
        return Has(E) ? &Values[Sparse[E.Index]] : nullptr;
    }

    bool Has(HEntity E) const override
    {
        return E.Index < Sparse.size() && Sparse[E.Index] != kNone && Dense[Sparse[E.Index]] == E;
    }

    void Remove(HEntity E) override
    {
        if (!Has(E))
        {
            return;
        }

        const uint32_t Pos = Sparse[E.Index];
        const uint32_t Last = static_cast<uint32_t>(Dense.size() - 1);
        if (Pos != Last)
        {
            Dense[Pos] = Dense[Last];
            Values[Pos] = std::move(Values[Last]);
            Sparse[Dense[Pos].Index] = Pos;
        }

        Dense.pop_back();
        Values.pop_back();
        Sparse[E.Index] = kNone;
    }

    size_t Size() const override { return Dense.size(); }
    HEntity EntityAt(size_t I) const { return Dense[I]; }
    T& ValueAt(size_t I) { return Values[I]; }
    const T& ValueAt(size_t I) const { return Values[I]; }

private:
    std::vector<uint32_t> Sparse;
    std::vector<HEntity> Dense;
    std::vector<T> Values;
};

} // namespace heed
