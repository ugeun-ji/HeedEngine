#pragma once

#include <cstdint>

namespace heed
{

// 결정적 난수 (xorshift32). 같은 시드 + 같은 호출 순서 = 같은 결과.
// HApp이 HWorld 리소스로 하나 등록한다. 시뮬레이션 시스템은 이것만 쓴다.
struct HRandom
{
    uint32_t State = 0x9E3779B9u;

    uint32_t Next()
    {
        uint32_t X = State;
        X ^= X << 13;
        X ^= X >> 17;
        X ^= X << 5;
        State = X;

        return X;
    }

    // [0, 1)
    float Next01() { return static_cast<float>(Next() >> 8) * (1.0f / 16777216.0f); }

    float Range(float Lo, float Hi) { return Lo + (Hi - Lo) * Next01(); }
};

} // namespace heed
