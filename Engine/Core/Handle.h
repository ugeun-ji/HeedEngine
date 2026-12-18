#pragma once

#include <cstdint>

namespace heed
{

// 번호표: 슬롯 번호(Index) + 발급 회차(Gen).
// 슬롯이 재사용되면 Gen이 올라가서 옛 핸들은 자동으로 무효가 된다.
// Tag 타입으로 엔티티/버퍼/파이프라인 핸들을 서로 섞어 쓰지 못하게 막는다.
template <typename Tag>
struct HHandle
{
    static constexpr uint32_t kInvalidIndex = UINT32_MAX;

    uint32_t Index = kInvalidIndex;
    uint32_t Gen = 0;

    bool IsValid() const { return Index != kInvalidIndex; }

    friend bool operator==(const HHandle&, const HHandle&) = default;
};

} // namespace heed
