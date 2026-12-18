#pragma once

#include <cstdint>

namespace heed
{

namespace detail
{
inline uint32_t NextTypeId()
{
    static uint32_t Counter = 0;

    return Counter++;
}
} // namespace detail

// 타입마다 0부터 증가하는 번호. 처음 요청한 순서로 정해진다.
template <typename T>
uint32_t TypeId()
{
    static const uint32_t Id = detail::NextTypeId();

    return Id;
}

} // namespace heed
