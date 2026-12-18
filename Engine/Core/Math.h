#pragma once

#include <cmath>

namespace heed
{

struct HVec3
{
    float X = 0.0f;
    float Y = 0.0f;
    float Z = 0.0f;
};

inline HVec3 operator+(HVec3 A, HVec3 B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
inline HVec3 operator-(HVec3 A, HVec3 B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
inline HVec3 operator*(HVec3 A, float S) { return { A.X * S, A.Y * S, A.Z * S }; }
inline HVec3& operator+=(HVec3& A, HVec3 B)
{
    A = A + B;

    return A;
}

inline float Dot(HVec3 A, HVec3 B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
inline HVec3 Cross(HVec3 A, HVec3 B)
{
    return { A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X };
}
inline HVec3 Lerp(HVec3 A, HVec3 B, float T) { return A + (B - A) * T; }
inline float LengthSq(HVec3 A) { return Dot(A, A); }
inline float Length(HVec3 A) { return std::sqrt(Dot(A, A)); }
inline HVec3 Normalize(HVec3 A)
{
    const float L = Length(A);

    return L > 0.0f ? A * (1.0f / L) : HVec3{};
}

// 행 벡터 규약 (v * M), 행 우선 저장. HLSL에서는 row_major + mul(v, M).
// 좌표계는 왼손: X 오른쪽, Y 위, Z 앞.
struct HMat4
{
    float M[4][4] = {};

    static HMat4 Identity()
    {
        HMat4 R;
        R.M[0][0] = R.M[1][1] = R.M[2][2] = R.M[3][3] = 1.0f;

        return R;
    }
};

inline HMat4 operator*(const HMat4& A, const HMat4& B)
{
    HMat4 R;
    for (int I = 0; I < 4; ++I)
    {
        for (int J = 0; J < 4; ++J)
        {
            R.M[I][J] = A.M[I][0] * B.M[0][J] + A.M[I][1] * B.M[1][J] + A.M[I][2] * B.M[2][J] + A.M[I][3] * B.M[3][J];
        }
    }

    return R;
}

inline HMat4 LookToLH(HVec3 Eye, HVec3 Forward, HVec3 Up)
{
    const HVec3 Z = Normalize(Forward);
    const HVec3 X = Normalize(Cross(Up, Z));
    const HVec3 Y = Cross(Z, X);

    HMat4 R = HMat4::Identity();
    R.M[0][0] = X.X; R.M[0][1] = Y.X; R.M[0][2] = Z.X;
    R.M[1][0] = X.Y; R.M[1][1] = Y.Y; R.M[1][2] = Z.Y;
    R.M[2][0] = X.Z; R.M[2][1] = Y.Z; R.M[2][2] = Z.Z;
    R.M[3][0] = -Dot(X, Eye);
    R.M[3][1] = -Dot(Y, Eye);
    R.M[3][2] = -Dot(Z, Eye);

    return R;
}

// 깊이 0(near) ~ 1(far)
inline HMat4 PerspectiveFovLH(float FovY, float Aspect, float Near, float Far)
{
    const float YScale = 1.0f / std::tan(FovY * 0.5f);
    const float XScale = YScale / Aspect;

    HMat4 R;
    R.M[0][0] = XScale;
    R.M[1][1] = YScale;
    R.M[2][2] = Far / (Far - Near);
    R.M[2][3] = 1.0f;
    R.M[3][2] = -Near * Far / (Far - Near);

    return R;
}

} // namespace heed
