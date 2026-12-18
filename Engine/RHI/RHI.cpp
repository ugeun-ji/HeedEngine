#include "RHI/RHI.h"

namespace heed::rhi
{

std::unique_ptr<HDevice> CreateD3D12Device(const HDeviceDesc& Desc);

std::unique_ptr<HDevice> CreateDevice(HBackend Api, const HDeviceDesc& Desc)
{
    switch (Api)
    {
    case HBackend::D3D12:
        return CreateD3D12Device(Desc);
    }

    return nullptr;
}

} // namespace heed::rhi
