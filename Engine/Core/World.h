#pragma once

#include "Core/Entity.h"
#include "Core/Events.h"
#include "Core/Store.h"
#include "Core/TypeId.h"

#include <cstdlib>
#include <memory>
#include <tuple>
#include <vector>

namespace heed
{

class HWorld
{
public:
    // ---------------------------------------------------------------------------------------------------------------
    // 수명주기 (언리얼 액터의 BeginPlay / Destroy / EndPlay에 해당)
    //
    //   Create()   : 즉시 생성. 다음 BeginPlay 스테이지에서 Spawned()에 나온다.
    //   Destroy()  : 예약만. 다음 EndPlay 스테이지에서 Despawning()에 나오고(컴포넌트는 아직 읽을 수 있음),
    //                EndPlay가 끝나면 실제로 삭제된다.
    // 엔진(HApp)이 FixedUpdate의 BeginPlay/EndPlay 스테이지 진입·종료 시 아래 Begin/End 함수를 부른다.

    HEntity Create()
    {
        const HEntity E = Pool.Create();
        NewlySpawned.push_back(E);

        return E;
    }

    // 같은 엔티티를 여러 번 Destroy해도 한 번만 처리된다.
    void Destroy(HEntity E)
    {
        if (!Pool.IsAlive(E))
        {
            return;
        }

        if (E.Index >= DestroyMarks.size())
        {
            DestroyMarks.resize(E.Index + 1, 0);
        }

        if (DestroyMarks[E.Index])
        {
            return;
        }

        DestroyMarks[E.Index] = 1;
        PendingDestroy.push_back(E);
    }

    bool IsDestroyPending(HEntity E) const
    {
        return Pool.IsAlive(E) && E.Index < DestroyMarks.size() && DestroyMarks[E.Index];
    }

    // BeginPlay 스테이지 동안: 지난 BeginPlay 이후 생성되어 아직 살아 있는 엔티티
    const std::vector<HEntity>& Spawned() const { return SpawnedList; }

    // EndPlay 스테이지 동안: 이번에 삭제될 엔티티 (컴포넌트 접근 가능)
    const std::vector<HEntity>& Despawning() const { return DespawningList; }

    // 엔진 전용: BeginPlay 진입 시
    void BeginSpawnedPhase()
    {
        SpawnedList.clear();
        for (const HEntity E : NewlySpawned)
        {
            if (Pool.IsAlive(E))
            {
                SpawnedList.push_back(E);
            }
        }

        NewlySpawned.clear();
    }

    // 엔진 전용: EndPlay 진입 시. 이 시점까지 예약된 것만 이번에 처리한다.
    // EndPlay 도중 새로 Destroy된 엔티티는 다음 스텝의 EndPlay로 넘어간다.
    void BeginDespawnPhase()
    {
        DespawningList.swap(PendingDestroy);
        PendingDestroy.clear();
    }

    // 엔진 전용: EndPlay 종료 시. 모든 컴포넌트 표에서 지우고 번호표 회차를 올린다.
    void EndDespawnPhase()
    {
        for (const HEntity E : DespawningList)
        {
            if (!Pool.IsAlive(E))
            {
                continue;
            }

            for (const std::unique_ptr<HStoreBase>& S : Stores)
            {
                if (S)
                {
                    S->Remove(E);
                }
            }

            DestroyMarks[E.Index] = 0;
            Pool.Destroy(E);
        }

        DespawningList.clear();
    }

    // 목록(Spawned/Despawning 등) 중 Ts...를 모두 가진 엔티티에만 Fn(E, Ts&...)
    template <typename... Ts, typename Func>
    void EachIn(const std::vector<HEntity>& List, Func&& Fn)
    {
        for (size_t I = 0; I < List.size(); ++I)
        {
            const HEntity E = List[I];
            if constexpr (sizeof...(Ts) == 0)
            {
                Fn(E);
            }
            else
            {
                std::tuple<Ts*...> Ptrs(GetStore<Ts>().Get(E)...);
                if ((... && (std::get<Ts*>(Ptrs) != nullptr)))
                {
                    Fn(E, *std::get<Ts*>(Ptrs)...);
                }
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------------

    bool IsAlive(HEntity E) const { return Pool.IsAlive(E); }
    uint32_t AliveCount() const { return Pool.AliveCount(); }

    template <typename T>
    T& Add(HEntity E, T Value = {})
    {
        return GetStore<T>().Add(E, std::move(Value));
    }

    template <typename T>
    T* Get(HEntity E)
    {
        return GetStore<T>().Get(E);
    }

    template <typename T>
    bool Has(HEntity E)
    {
        return GetStore<T>().Has(E);
    }

    template <typename T>
    void Remove(HEntity E)
    {
        GetStore<T>().Remove(E);
    }

    template <typename T>
    HStore<T>& GetStore()
    {
        const uint32_t Id = TypeId<T>();
        if (Id >= Stores.size())
        {
            Stores.resize(Id + 1);
        }

        if (!Stores[Id])
        {
            Stores[Id] = std::make_unique<HStore<T>>();
        }

        return static_cast<HStore<T>&>(*Stores[Id]);
    }

    template <typename T>
    HEventQueue<T>& Events()
    {
        const uint32_t Id = TypeId<T>();
        if (Id >= EventQueues.size())
        {
            EventQueues.resize(Id + 1);
        }

        if (!EventQueues[Id])
        {
            EventQueues[Id] = std::make_unique<HEventQueue<T>>();
        }

        return static_cast<HEventQueue<T>&>(*EventQueues[Id]);
    }

    // 이벤트 수명은 한 스텝. HSchedule::Run 끝에서 전부 비운다.
    void ClearEvents()
    {
        for (const std::unique_ptr<HEventQueueBase>& Queue : EventQueues)
        {
            if (Queue)
            {
                Queue->Clear();
            }
        }
    }

    // 리소스: 엔티티에 속하지 않는 타입별 싱글턴 (난수 상태, 설정, 통계 등).
    template <typename T>
    T& SetResource(T Value = {})
    {
        const uint32_t Id = TypeId<T>();
        if (Id >= Resources.size())
        {
            Resources.resize(Id + 1);
        }

        Resources[Id] = std::make_unique<HResourceHolder<T>>(std::move(Value));

        return static_cast<HResourceHolder<T>&>(*Resources[Id]).Value;
    }

    template <typename T>
    T* TryResource()
    {
        const uint32_t Id = TypeId<T>();
        if (Id >= Resources.size() || !Resources[Id])
        {
            return nullptr;
        }

        return &static_cast<HResourceHolder<T>&>(*Resources[Id]).Value;
    }

    // 없으면 기본값으로 만든다.
    template <typename T>
    T& Resource()
    {
        T* Existing = TryResource<T>();

        return Existing ? *Existing : SetResource<T>();
    }

    // First 열을 순회하면서 Rest 열을 모두 가진 엔티티에만 Fn(E, First&, Rest&...)를 호출한다.
    // 가장 개수가 적은 컴포넌트를 First에 두면 빠르다.
    // 규칙: 순회 중에는 First 열에 추가/삭제하지 않는다 (삭제는 Destroy 예약으로).
    // 삭제 예약된(EndPlay 전) 엔티티도 순회에 나온다. 필요하면 IsDestroyPending으로 거른다.
    template <typename First, typename... Rest, typename Func>
    void Each(Func&& Fn)
    {
        HStore<First>& Primary = GetStore<First>();
        for (size_t I = 0; I < Primary.Size(); ++I)
        {
            const HEntity E = Primary.EntityAt(I);
            if constexpr (sizeof...(Rest) == 0)
            {
                Fn(E, Primary.ValueAt(I));
            }
            else
            {
                std::tuple<Rest*...> Others(GetStore<Rest>().Get(E)...);
                if ((... && (std::get<Rest*>(Others) != nullptr)))
                {
                    Fn(E, Primary.ValueAt(I), *std::get<Rest*>(Others)...);
                }
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------------
    // 읽기 전용 접근 (const HWorld&). Extract가 메인 월드를 이걸로만 본다.
    // 없는 컴포넌트 열을 새로 만들지 않는다.

    template <typename T>
    const HStore<T>* FindStore() const
    {
        const uint32_t Id = TypeId<T>();
        if (Id >= Stores.size() || !Stores[Id])
        {
            return nullptr;
        }

        return static_cast<const HStore<T>*>(Stores[Id].get());
    }

    template <typename T>
    const T* Get(HEntity E) const
    {
        const HStore<T>* S = FindStore<T>();

        return S ? S->Get(E) : nullptr;
    }

    template <typename T>
    const T* TryResource() const
    {
        const uint32_t Id = TypeId<T>();
        if (Id >= Resources.size() || !Resources[Id])
        {
            return nullptr;
        }

        return &static_cast<const HResourceHolder<T>&>(*Resources[Id]).Value;
    }

    // 없으면 치명적 오류 (const라 만들 수 없다).
    template <typename T>
    const T& Resource() const
    {
        const T* Existing = TryResource<T>();
        if (!Existing)
        {
            std::abort();
        }

        return *Existing;
    }

    // Each의 읽기 전용판: Fn(E, const First&, const Rest&...)
    template <typename First, typename... Rest, typename Func>
    void Each(Func&& Fn) const
    {
        const HStore<First>* Primary = FindStore<First>();
        if (!Primary)
        {
            return;
        }

        const std::tuple<const HStore<Rest>*...> OtherStores(FindStore<Rest>()...);
        if constexpr (sizeof...(Rest) > 0)
        {
            if (!(... && (std::get<const HStore<Rest>*>(OtherStores) != nullptr)))
            {
                return;
            }
        }

        for (size_t I = 0; I < Primary->Size(); ++I)
        {
            const HEntity E = Primary->EntityAt(I);
            if constexpr (sizeof...(Rest) == 0)
            {
                Fn(E, Primary->ValueAt(I));
            }
            else
            {
                std::tuple<const Rest*...> Others(std::get<const HStore<Rest>*>(OtherStores)->Get(E)...);
                if ((... && (std::get<const Rest*>(Others) != nullptr)))
                {
                    Fn(E, Primary->ValueAt(I), *std::get<const Rest*>(Others)...);
                }
            }
        }
    }

private:
    struct HResourceHolderBase
    {
        virtual ~HResourceHolderBase() = default;
    };

    template <typename T>
    struct HResourceHolder final : HResourceHolderBase
    {
        explicit HResourceHolder(T InValue) : Value(std::move(InValue)) {}

        T Value;
    };

    HEntityPool Pool;
    std::vector<HEntity> NewlySpawned;
    std::vector<HEntity> SpawnedList;
    std::vector<HEntity> PendingDestroy;
    std::vector<HEntity> DespawningList;
    std::vector<uint8_t> DestroyMarks;
    std::vector<std::unique_ptr<HStoreBase>> Stores;
    std::vector<std::unique_ptr<HEventQueueBase>> EventQueues;
    std::vector<std::unique_ptr<HResourceHolderBase>> Resources;
};

} // namespace heed
