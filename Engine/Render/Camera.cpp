#include "Render/Camera.h"

#include "App/App.h"
#include "App/AppResources.h"

#include <windows.h>

#include <algorithm>

namespace heed
{

void ApplyLook(HCamera& Cam, float MouseDX, float MouseDY)
{
    Cam.Yaw += MouseDX * Cam.LookSensitivity;
    Cam.Pitch = std::clamp(Cam.Pitch - MouseDY * Cam.LookSensitivity, -1.5f, 1.5f);
}

HMat4 ViewProjection(const HCamera& Cam, float Aspect)
{
    return LookToLH(Cam.Pos, Cam.Forward(), { 0, 1, 0 }) * PerspectiveFovLH(Cam.FovY, Aspect, Cam.Near, Cam.Far);
}

namespace
{
void FlyCameraSystem(HSystemContext& Ctx)
{
    const HInputState& Input = Ctx.W.Resource<HInputState>();
    const HFlyCameraSettings& Settings = Ctx.W.Resource<HFlyCameraSettings>();
    HCamera& Cam = Ctx.W.Resource<HCamera>();

    if (Input.bLookActive)
    {
        ApplyLook(Cam, Input.MouseDX, Input.MouseDY);
    }

    const HVec3 F = Cam.Forward();
    const HVec3 R = Normalize(Cross({ 0, 1, 0 }, F));
    const float Speed = (Input.IsKeyDown(VK_SHIFT) ? Settings.FastSpeed : Settings.Speed) * Ctx.Dt;

    HVec3 Move;
    if (Input.IsKeyDown('W')) Move += F;
    if (Input.IsKeyDown('S')) Move += F * -1.0f;
    if (Input.IsKeyDown('D')) Move += R;
    if (Input.IsKeyDown('A')) Move += R * -1.0f;
    if (Input.IsKeyDown('E')) Move += HVec3{ 0, 1, 0 };
    if (Input.IsKeyDown('Q')) Move += HVec3{ 0, -1, 0 };
    Cam.Pos += Normalize(Move) * Speed;
}
} // namespace

bool FlyCameraModule(HApp& A)
{
    HWorld& W = A.GetWorld();
    W.Resource<HCamera>().bMouseLook = true;
    W.Resource<HFlyCameraSettings>();

    A.Update().AddSystem(stage::Update, "Engine.FlyCamera", FlyCameraSystem);

    return true;
}

} // namespace heed
