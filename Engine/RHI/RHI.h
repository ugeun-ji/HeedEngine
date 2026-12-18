#pragma once

#include "Core/Handle.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// RHI: 그래픽 API 공통 인터페이스. 모양은 DX12/Vulkan 기준 (커맨드 리스트, PSO, 푸시 상수).
// 리소스는 전부 핸들로 다루고, 삭제는 GPU가 다 쓸 때까지 백엔드가 지연 처리한다.
namespace heed::rhi
{

using HBufferHandle = HHandle<struct BufferTag>;
using HPipelineHandle = HHandle<struct PipelineTag>;

constexpr uint32_t kMaxFramesInFlight = 2;

enum class HBackend : uint8_t
{
    D3D12,
    // Vulkan,
    // OpenGL,
};

enum class HFormat : uint8_t
{
    Unknown,
    R32Float,
    RG32Float,
    RGB32Float,
    RGBA32Float,
    RGBA8Unorm,
};

enum class HBufferUsage : uint8_t
{
    Vertex,
    Index,
};

// 1차 구현: 모든 버퍼는 CPU에서 쓸 수 있는 업로드 메모리, 항상 매핑된 상태.
struct HBufferDesc
{
    uint64_t Size = 0;
    uint32_t Stride = 0; // 정점: 정점 크기, 인덱스: 2 또는 4
    HBufferUsage Usage = HBufferUsage::Vertex;
    const void* InitialData = nullptr;
};

struct HVertexAttribute
{
    const char* Semantic = nullptr;
    uint32_t SemanticIndex = 0;
    HFormat Fmt = HFormat::Unknown;
    uint32_t Slot = 0;
    uint32_t Offset = 0;
    bool bPerInstance = false;
};

// 1차 구현: HLSL 소스를 런타임 컴파일. 이후 DXC 오프라인 컴파일(DXIL/SPIR-V)로 교체 예정.
struct HPipelineDesc
{
    const char* ShaderSource = nullptr;
    size_t ShaderSourceSize = 0;
    const char* ShaderName = "shader";
    const char* VSEntry = "VSMain";
    const char* PSEntry = "PSMain";
    std::vector<HVertexAttribute> Attributes;
    uint32_t PushConstantBytes = 0; // HLSL register(b0)에 매핑
    bool bDepthTest = true;
    bool bCullBackFaces = true;
};

struct HRenderPassDesc
{
    float ClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    float ClearDepth = 1.0f;
};

struct HDeviceDesc
{
    void* NativeWindow = nullptr;
    uint32_t Width = 0;
    uint32_t Height = 0;
    bool bDebug = false;
    bool bVSync = true;

    // GPU에 쌓아 둘 수 있는 Present 수. 1이면 입력 -> 화면 지연이 가장 짧다.
    // BeginFrame이 이 한도까지 기다린다 (스왑체인 waitable 객체).
    uint32_t MaxFrameLatency = 1;
};

class HCommandList
{
public:
    virtual ~HCommandList() = default;

    virtual void BeginRenderPass(const HRenderPassDesc& Desc) = 0;
    virtual void EndRenderPass() = 0;
    virtual void SetPipeline(HPipelineHandle Pipeline) = 0;
    virtual void SetVertexBuffer(uint32_t Slot, HBufferHandle Buffer, uint64_t Offset = 0) = 0;
    virtual void SetIndexBuffer(HBufferHandle Buffer) = 0;
    virtual void PushConstants(const void* Data, uint32_t Bytes) = 0;
    virtual void DrawIndexed(uint32_t IndexCount, uint32_t InstanceCount = 1, uint32_t FirstIndex = 0,
                             int32_t BaseVertex = 0, uint32_t FirstInstance = 0) = 0;
};

class HDevice
{
public:
    virtual ~HDevice() = default;

    virtual HBufferHandle CreateBuffer(const HBufferDesc& Desc) = 0;
    virtual void DestroyBuffer(HBufferHandle Buffer) = 0;
    virtual void* MapBuffer(HBufferHandle Buffer) = 0;

    virtual HPipelineHandle CreatePipeline(const HPipelineDesc& Desc) = 0;
    virtual void DestroyPipeline(HPipelineHandle Pipeline) = 0;

    // 화면이 최소화 등으로 그릴 수 없으면 nullptr.
    virtual HCommandList* BeginFrame() = 0;
    virtual void EndFrame() = 0;
    virtual void Resize(uint32_t Width, uint32_t Height) = 0;
    virtual void WaitIdle() = 0;

    // 현재 프레임 슬롯 (0 ~ kMaxFramesInFlight-1). 프레임별 동적 버퍼 선택에 쓴다.
    virtual uint32_t FrameIndex() const = 0;
    virtual const char* BackendName() const = 0;
    virtual const char* AdapterName() const = 0;
};

std::unique_ptr<HDevice> CreateDevice(HBackend Api, const HDeviceDesc& Desc);

} // namespace heed::rhi
