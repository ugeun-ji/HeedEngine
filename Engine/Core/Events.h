#pragma once

#include <vector>

namespace heed
{

class HEventQueueBase
{
public:
    virtual ~HEventQueueBase() = default;
    virtual void Clear() = 0;
};

// 즉시 호출되는 델리게이트 대신 쌓아 두는 큐.
// 보내는 시스템은 Push만 하고, 받는 시스템이 정해진 단계에서 한꺼번에 처리한 뒤 Clear한다.
template <typename T>
class HEventQueue final : public HEventQueueBase
{
public:
    void Push(const T& Event) { Items.push_back(Event); }
    const std::vector<T>& All() const { return Items; }
    size_t Size() const { return Items.size(); }
    void Clear() override { Items.clear(); }

private:
    std::vector<T> Items;
};

} // namespace heed
