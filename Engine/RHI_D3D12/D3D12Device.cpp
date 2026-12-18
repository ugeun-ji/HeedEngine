#include "Core/HandlePool.h"
#include "Core/Log.h"
#include "RHI/RHI.h"

#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cstring>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace heed::rhi
{

namespace
{
constexpr uint32_t kFrameCount = kMaxFramesInFlight;
constexpr UINT kSwapChainFlags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
constexpr DXGI_FORMAT kBackBufferFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr DXGI_FORMAT kDepthFormat = DXGI_FORMAT_D32_FLOAT;

bool Succeeded(HRESULT Hr, const char* What)
{
    if (SUCCEEDED(Hr))
    {
        return true;
    }

    Log("[D3D12] %s failed (hr=0x%08X)", What, static_cast<unsigned>(Hr));

    return false;
}

DXGI_FORMAT ToDxgiFormat(HFormat Fmt)
{
    switch (Fmt)
    {
    case HFormat::R32Float:    return DXGI_FORMAT_R32_FLOAT;
    case HFormat::RG32Float:   return DXGI_FORMAT_R32G32_FLOAT;
    case HFormat::RGB32Float:  return DXGI_FORMAT_R32G32B32_FLOAT;
    case HFormat::RGBA32Float: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case HFormat::RGBA8Unorm:  return DXGI_FORMAT_R8G8B8A8_UNORM;
    default:                  return DXGI_FORMAT_UNKNOWN;
    }
}

std::string ToUtf8(const wchar_t* Wide)
{
    const int Bytes = WideCharToMultiByte(CP_UTF8, 0, Wide, -1, nullptr, 0, nullptr, nullptr);
    if (Bytes <= 1)
    {
        return {};
    }

    std::string Result(static_cast<size_t>(Bytes - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, Wide, -1, Result.data(), Bytes, nullptr, nullptr);

    return Result;
}

struct HD3D12Buffer
{
    ComPtr<ID3D12Resource> Resource;
    HBufferDesc Desc;
    void* Mapped = nullptr;
};

struct HD3D12Pipeline
{
    ComPtr<ID3D12RootSignature> RootSignature;
    ComPtr<ID3D12PipelineState> State;
};

class HD3D12Device;

class HD3D12CommandList final : public HCommandList
{
public:
    HD3D12Device* Owner = nullptr;

    void BeginRenderPass(const HRenderPassDesc& Desc) override;
    void EndRenderPass() override {}
    void SetPipeline(HPipelineHandle Pipeline) override;
    void SetVertexBuffer(uint32_t Slot, HBufferHandle Buffer, uint64_t Offset) override;
    void SetIndexBuffer(HBufferHandle Buffer) override;
    void PushConstants(const void* Data, uint32_t Bytes) override;
    void DrawIndexed(uint32_t IndexCount, uint32_t InstanceCount, uint32_t FirstIndex, int32_t BaseVertex,
                     uint32_t FirstInstance) override;
};

class HD3D12Device final : public HDevice
{
public:
    ~HD3D12Device() override;

    bool Init(const HDeviceDesc& Desc);

    HBufferHandle CreateBuffer(const HBufferDesc& Desc) override;
    void DestroyBuffer(HBufferHandle Buffer) override;
    void* MapBuffer(HBufferHandle Buffer) override;

    HPipelineHandle CreatePipeline(const HPipelineDesc& Desc) override;
    void DestroyPipeline(HPipelineHandle Pipeline) override;

    HCommandList* BeginFrame() override;
    void EndFrame() override;
    void Resize(uint32_t Width, uint32_t Height) override;
    void WaitIdle() override;

    uint32_t FrameIndex() const override { return Frame; }
    const char* BackendName() const override { return "D3D12"; }
    const char* AdapterName() const override { return Adapter.c_str(); }

private:
    friend class HD3D12CommandList;

    bool CreateSwapChainTargets();
    bool CreateDepthBuffer();
    void Transition(ID3D12Resource* Resource, D3D12_RESOURCE_STATES Before, D3D12_RESOURCE_STATES After);
    void WaitForFence(uint64_t Value);
    void DeferRelease(ComPtr<IUnknown> Object);
    void ReleaseCompleted();
    void DrainDebugMessages();

    ComPtr<IDXGIFactory6> Factory;
    ComPtr<ID3D12Device> Device;
    ComPtr<ID3D12CommandQueue> Queue;
    ComPtr<IDXGISwapChain3> SwapChain;
    ComPtr<ID3D12InfoQueue> InfoQueue;

    ComPtr<ID3D12DescriptorHeap> RtvHeap;
    ComPtr<ID3D12DescriptorHeap> DsvHeap;
    uint32_t RtvStride = 0;
    ComPtr<ID3D12Resource> BackBuffers[kFrameCount];
    ComPtr<ID3D12Resource> DepthBuffer;

    ComPtr<ID3D12CommandAllocator> Allocators[kFrameCount];
    ComPtr<ID3D12GraphicsCommandList> List;

    ComPtr<ID3D12Fence> Fence;
    HANDLE FenceEvent = nullptr;
    HANDLE FrameLatencyWaitable = nullptr;
    uint64_t FenceValue = 0;
    uint64_t FrameFenceValues[kFrameCount] = {};

    uint32_t Frame = 0;
    uint32_t Width = 0;
    uint32_t Height = 0;
    bool bVSync = true;
    bool bDebug = false;
    std::string Adapter;

    HHandlePool<HBufferHandle, HD3D12Buffer> Buffers;
    HHandlePool<HPipelineHandle, HD3D12Pipeline> Pipelines;

    struct HPendingRelease
    {
        ComPtr<IUnknown> Object;
        uint64_t FenceValue = 0;
    };
    std::vector<HPendingRelease> PendingReleases;

    HD3D12CommandList Commands;
};

// ---------------------------------------------------------------------------------------------------------------------
// Device

HD3D12Device::~HD3D12Device()
{
    if (Queue && Fence)
    {
        WaitIdle();
    }

    PendingReleases.clear();
    DrainDebugMessages();

    if (FenceEvent)
    {
        CloseHandle(FenceEvent);
    }

    if (FrameLatencyWaitable)
    {
        CloseHandle(FrameLatencyWaitable);
    }
}

bool HD3D12Device::Init(const HDeviceDesc& Desc)
{
    bVSync = Desc.bVSync;
    bDebug = Desc.bDebug;
    Width = Desc.Width;
    Height = Desc.Height;

    UINT FactoryFlags = 0;
    if (bDebug)
    {
        ComPtr<ID3D12Debug> Debug;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&Debug))))
        {
            Debug->EnableDebugLayer();
            FactoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
            Log("[D3D12] debug layer enabled");
        }
        else
        {
            Log("[D3D12] debug layer unavailable (Graphics Tools not installed?)");
        }
    }

    if (!Succeeded(CreateDXGIFactory2(FactoryFlags, IID_PPV_ARGS(&Factory)), "CreateDXGIFactory2"))
    {
        return false;
    }

    ComPtr<IDXGIAdapter1> Candidate;
    for (UINT I = 0;
         Factory->EnumAdapterByGpuPreference(I, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&Candidate)) !=
         DXGI_ERROR_NOT_FOUND;
         ++I)
    {
        DXGI_ADAPTER_DESC1 AdapterDesc = {};
        Candidate->GetDesc1(&AdapterDesc);
        if (AdapterDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
        {
            continue;
        }

        if (SUCCEEDED(D3D12CreateDevice(Candidate.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&Device))))
        {
            Adapter = ToUtf8(AdapterDesc.Description);
            break;
        }
    }

    if (!Device)
    {
        Log("[D3D12] no hardware adapter supports D3D12");
        return false;
    }

    Log("[D3D12] adapter: %s", Adapter.c_str());

    if (bDebug)
    {
        Device.As(&InfoQueue);
    }

    D3D12_COMMAND_QUEUE_DESC QueueDesc = {};
    QueueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (!Succeeded(Device->CreateCommandQueue(&QueueDesc, IID_PPV_ARGS(&Queue)), "CreateCommandQueue"))
    {
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 SwapDesc = {};
    SwapDesc.Width = Width;
    SwapDesc.Height = Height;
    SwapDesc.Format = kBackBufferFormat;
    SwapDesc.SampleDesc.Count = 1;
    SwapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    SwapDesc.BufferCount = kFrameCount;
    SwapDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    SwapDesc.Flags = kSwapChainFlags;

    const HWND Hwnd = static_cast<HWND>(Desc.NativeWindow);
    ComPtr<IDXGISwapChain1> SwapChain1;
    if (!Succeeded(Factory->CreateSwapChainForHwnd(Queue.Get(), Hwnd, &SwapDesc, nullptr, nullptr, &SwapChain1),
                   "CreateSwapChainForHwnd"))
    {
        return false;
    }

    SwapChain1.As(&SwapChain);
    SwapChain->SetMaximumFrameLatency(std::max(Desc.MaxFrameLatency, 1u));
    FrameLatencyWaitable = SwapChain->GetFrameLatencyWaitableObject();
    Factory->MakeWindowAssociation(Hwnd, DXGI_MWA_NO_ALT_ENTER);

    D3D12_DESCRIPTOR_HEAP_DESC RtvHeapDesc = {};
    RtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    RtvHeapDesc.NumDescriptors = kFrameCount;
    D3D12_DESCRIPTOR_HEAP_DESC DsvHeapDesc = {};
    DsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    DsvHeapDesc.NumDescriptors = 1;
    if (!Succeeded(Device->CreateDescriptorHeap(&RtvHeapDesc, IID_PPV_ARGS(&RtvHeap)), "CreateDescriptorHeap(RTV)") ||
        !Succeeded(Device->CreateDescriptorHeap(&DsvHeapDesc, IID_PPV_ARGS(&DsvHeap)), "CreateDescriptorHeap(DSV)"))
    {
        return false;
    }

    RtvStride = Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    if (!CreateSwapChainTargets() || !CreateDepthBuffer())
    {
        return false;
    }

    for (uint32_t I = 0; I < kFrameCount; ++I)
    {
        if (!Succeeded(Device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&Allocators[I])),
                       "CreateCommandAllocator"))
        {
            return false;
        }
    }

    if (!Succeeded(Device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, Allocators[0].Get(), nullptr,
                                             IID_PPV_ARGS(&List)),
                   "CreateCommandList"))
    {
        return false;
    }

    List->Close();

    if (!Succeeded(Device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&Fence)), "CreateFence"))
    {
        return false;
    }

    FenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    Commands.Owner = this;

    return true;
}

bool HD3D12Device::CreateSwapChainTargets()
{
    D3D12_CPU_DESCRIPTOR_HANDLE Rtv = RtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (uint32_t I = 0; I < kFrameCount; ++I)
    {
        if (!Succeeded(SwapChain->GetBuffer(I, IID_PPV_ARGS(&BackBuffers[I])), "SwapChain::GetBuffer"))
        {
            return false;
        }

        Device->CreateRenderTargetView(BackBuffers[I].Get(), nullptr, Rtv);
        Rtv.ptr += RtvStride;
    }

    return true;
}

bool HD3D12Device::CreateDepthBuffer()
{
    D3D12_HEAP_PROPERTIES Heap = {};
    Heap.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC Desc = {};
    Desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    Desc.Width = Width;
    Desc.Height = Height;
    Desc.DepthOrArraySize = 1;
    Desc.MipLevels = 1;
    Desc.Format = kDepthFormat;
    Desc.SampleDesc.Count = 1;
    Desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE Clear = {};
    Clear.Format = kDepthFormat;
    Clear.DepthStencil.Depth = 1.0f;

    if (!Succeeded(Device->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &Desc, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                                                   &Clear, IID_PPV_ARGS(&DepthBuffer)),
                   "CreateCommittedResource(Depth)"))
    {
        return false;
    }

    Device->CreateDepthStencilView(DepthBuffer.Get(), nullptr, DsvHeap->GetCPUDescriptorHandleForHeapStart());

    return true;
}

HBufferHandle HD3D12Device::CreateBuffer(const HBufferDesc& Desc)
{
    D3D12_HEAP_PROPERTIES Heap = {};
    Heap.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC ResDesc = {};
    ResDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    ResDesc.Width = Desc.Size;
    ResDesc.Height = 1;
    ResDesc.DepthOrArraySize = 1;
    ResDesc.MipLevels = 1;
    ResDesc.Format = DXGI_FORMAT_UNKNOWN;
    ResDesc.SampleDesc.Count = 1;
    ResDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    HD3D12Buffer Buffer;
    Buffer.Desc = Desc;
    Buffer.Desc.InitialData = nullptr;
    if (!Succeeded(Device->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &ResDesc,
                                                   D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                   IID_PPV_ARGS(&Buffer.Resource)),
                   "CreateCommittedResource(Buffer)"))
    {
        return {};
    }

    const D3D12_RANGE NoRead = { 0, 0 };
    Buffer.Resource->Map(0, &NoRead, &Buffer.Mapped);
    if (Desc.InitialData)
    {
        memcpy(Buffer.Mapped, Desc.InitialData, Desc.Size);
    }

    return Buffers.Add(std::move(Buffer));
}

void HD3D12Device::DestroyBuffer(HBufferHandle Hnd)
{
    HD3D12Buffer Removed;
    if (Buffers.Remove(Hnd, Removed))
    {
        DeferRelease(Removed.Resource);
    }
}

void* HD3D12Device::MapBuffer(HBufferHandle Hnd)
{
    HD3D12Buffer* Buffer = Buffers.Get(Hnd);

    return Buffer ? Buffer->Mapped : nullptr;
}

HPipelineHandle HD3D12Device::CreatePipeline(const HPipelineDesc& Desc)
{
    const UINT CompileFlags = D3DCOMPILE_ENABLE_STRICTNESS |
                              (bDebug ? (D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION) : D3DCOMPILE_OPTIMIZATION_LEVEL3);

    ComPtr<ID3DBlob> VS;
    ComPtr<ID3DBlob> PS;
    ComPtr<ID3DBlob> Errors;
    if (FAILED(D3DCompile(Desc.ShaderSource, Desc.ShaderSourceSize, Desc.ShaderName, nullptr, nullptr, Desc.VSEntry,
                          "vs_5_1", CompileFlags, 0, &VS, &Errors)))
    {
        Log("[D3D12] VS compile failed (%s):\n%s", Desc.ShaderName,
            Errors ? static_cast<const char*>(Errors->GetBufferPointer()) : "");
        return {};
    }

    if (FAILED(D3DCompile(Desc.ShaderSource, Desc.ShaderSourceSize, Desc.ShaderName, nullptr, nullptr, Desc.PSEntry,
                          "ps_5_1", CompileFlags, 0, &PS, &Errors)))
    {
        Log("[D3D12] PS compile failed (%s):\n%s", Desc.ShaderName,
            Errors ? static_cast<const char*>(Errors->GetBufferPointer()) : "");
        return {};
    }

    // 루트 시그니처: 푸시 상수(root constants) 하나만. 디스크립터 테이블은 텍스처 단계에서 추가.
    D3D12_ROOT_PARAMETER Param = {};
    Param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    Param.Constants.ShaderRegister = 0;
    Param.Constants.Num32BitValues = Desc.PushConstantBytes / 4;
    Param.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC RootDesc = {};
    RootDesc.NumParameters = Desc.PushConstantBytes > 0 ? 1 : 0;
    RootDesc.pParameters = &Param;
    RootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ComPtr<ID3DBlob> RootBlob;
    if (FAILED(D3D12SerializeRootSignature(&RootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &RootBlob, &Errors)))
    {
        Log("[D3D12] root signature serialize failed:\n%s",
            Errors ? static_cast<const char*>(Errors->GetBufferPointer()) : "");
        return {};
    }

    HD3D12Pipeline Pipeline;
    if (!Succeeded(Device->CreateRootSignature(0, RootBlob->GetBufferPointer(), RootBlob->GetBufferSize(),
                                               IID_PPV_ARGS(&Pipeline.RootSignature)),
                   "CreateRootSignature"))
    {
        return {};
    }

    std::vector<D3D12_INPUT_ELEMENT_DESC> Elements;
    Elements.reserve(Desc.Attributes.size());
    for (const HVertexAttribute& A : Desc.Attributes)
    {
        D3D12_INPUT_ELEMENT_DESC E = {};
        E.SemanticName = A.Semantic;
        E.SemanticIndex = A.SemanticIndex;
        E.Format = ToDxgiFormat(A.Fmt);
        E.InputSlot = A.Slot;
        E.AlignedByteOffset = A.Offset;
        E.InputSlotClass = A.bPerInstance ? D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA
                                          : D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
        E.InstanceDataStepRate = A.bPerInstance ? 1 : 0;
        Elements.push_back(E);
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC Pso = {};
    Pso.pRootSignature = Pipeline.RootSignature.Get();
    Pso.VS = { VS->GetBufferPointer(), VS->GetBufferSize() };
    Pso.PS = { PS->GetBufferPointer(), PS->GetBufferSize() };

    D3D12_RENDER_TARGET_BLEND_DESC& Blend = Pso.BlendState.RenderTarget[0];
    Blend.SrcBlend = D3D12_BLEND_ONE;
    Blend.DestBlend = D3D12_BLEND_ZERO;
    Blend.BlendOp = D3D12_BLEND_OP_ADD;
    Blend.SrcBlendAlpha = D3D12_BLEND_ONE;
    Blend.DestBlendAlpha = D3D12_BLEND_ZERO;
    Blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    Blend.LogicOp = D3D12_LOGIC_OP_NOOP;
    Blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    Pso.SampleMask = UINT_MAX;

    Pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    Pso.RasterizerState.CullMode = Desc.bCullBackFaces ? D3D12_CULL_MODE_BACK : D3D12_CULL_MODE_NONE;
    Pso.RasterizerState.FrontCounterClockwise = FALSE; // 화면에서 시계 방향 = 앞면
    Pso.RasterizerState.DepthClipEnable = TRUE;

    Pso.DepthStencilState.DepthEnable = Desc.bDepthTest ? TRUE : FALSE;
    Pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    Pso.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;

    Pso.InputLayout = { Elements.data(), static_cast<UINT>(Elements.size()) };
    Pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    Pso.NumRenderTargets = 1;
    Pso.RTVFormats[0] = kBackBufferFormat;
    Pso.DSVFormat = kDepthFormat;
    Pso.SampleDesc.Count = 1;

    if (!Succeeded(Device->CreateGraphicsPipelineState(&Pso, IID_PPV_ARGS(&Pipeline.State)),
                   "CreateGraphicsPipelineState"))
    {
        return {};
    }

    return Pipelines.Add(std::move(Pipeline));
}

void HD3D12Device::DestroyPipeline(HPipelineHandle Hnd)
{
    HD3D12Pipeline Removed;
    if (Pipelines.Remove(Hnd, Removed))
    {
        DeferRelease(Removed.State);
        DeferRelease(Removed.RootSignature);
    }
}

HCommandList* HD3D12Device::BeginFrame()
{
    if (Width == 0 || Height == 0)
    {
        return nullptr;
    }

    // 큐에 쌓인 Present가 한도 아래로 내려갈 때까지 (입력 지연을 GPU 큐에서 늘리지 않게)
    WaitForSingleObjectEx(FrameLatencyWaitable, 1000, TRUE);

    Frame = SwapChain->GetCurrentBackBufferIndex();
    WaitForFence(FrameFenceValues[Frame]);
    ReleaseCompleted();

    Allocators[Frame]->Reset();
    List->Reset(Allocators[Frame].Get(), nullptr);

    // 1차 구현의 상태 추적: 백버퍼 PRESENT<->RENDER_TARGET만 존재. 나머지 리소스는 상태가 고정.
    Transition(BackBuffers[Frame].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);

    return &Commands;
}

void HD3D12Device::EndFrame()
{
    Transition(BackBuffers[Frame].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    List->Close();

    ID3D12CommandList* Lists[] = { List.Get() };
    Queue->ExecuteCommandLists(1, Lists);

    const HRESULT Hr = SwapChain->Present(bVSync ? 1 : 0, 0);
    if (FAILED(Hr))
    {
        Log("[D3D12] Present failed (hr=0x%08X, removed reason=0x%08X)", static_cast<unsigned>(Hr),
            static_cast<unsigned>(Device->GetDeviceRemovedReason()));
    }

    FrameFenceValues[Frame] = ++FenceValue;
    Queue->Signal(Fence.Get(), FenceValue);

    DrainDebugMessages();
}

void HD3D12Device::Resize(uint32_t NewWidth, uint32_t NewHeight)
{
    if (NewWidth == 0 || NewHeight == 0)
    {
        Width = 0;
        Height = 0;
        return;
    }

    WaitIdle();

    for (ComPtr<ID3D12Resource>& Buffer : BackBuffers)
    {
        Buffer.Reset();
    }

    DepthBuffer.Reset();

    if (!Succeeded(SwapChain->ResizeBuffers(kFrameCount, NewWidth, NewHeight, DXGI_FORMAT_UNKNOWN, kSwapChainFlags),
                   "ResizeBuffers"))
    {
        return;
    }

    Width = NewWidth;
    Height = NewHeight;
    CreateSwapChainTargets();
    CreateDepthBuffer();
}

void HD3D12Device::WaitIdle()
{
    Queue->Signal(Fence.Get(), ++FenceValue);
    WaitForFence(FenceValue);
    ReleaseCompleted();
}

void HD3D12Device::Transition(ID3D12Resource* Resource, D3D12_RESOURCE_STATES Before, D3D12_RESOURCE_STATES After)
{
    D3D12_RESOURCE_BARRIER Barrier = {};
    Barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    Barrier.Transition.pResource = Resource;
    Barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    Barrier.Transition.StateBefore = Before;
    Barrier.Transition.StateAfter = After;
    List->ResourceBarrier(1, &Barrier);
}

void HD3D12Device::WaitForFence(uint64_t Value)
{
    if (Fence->GetCompletedValue() >= Value)
    {
        return;
    }

    Fence->SetEventOnCompletion(Value, FenceEvent);
    WaitForSingleObject(FenceEvent, INFINITE);
}

// 지금까지 기록된 GPU 작업이 끝난 뒤(다음 Signal 값)에 해제한다.
void HD3D12Device::DeferRelease(ComPtr<IUnknown> Object)
{
    if (Object)
    {
        PendingReleases.push_back({ std::move(Object), FenceValue + 1 });
    }
}

void HD3D12Device::ReleaseCompleted()
{
    const uint64_t Completed = Fence->GetCompletedValue();
    std::erase_if(PendingReleases, [Completed](const HPendingRelease& P) { return P.FenceValue <= Completed; });
}

void HD3D12Device::DrainDebugMessages()
{
    if (!InfoQueue)
    {
        return;
    }

    const UINT64 Count = InfoQueue->GetNumStoredMessages();
    for (UINT64 I = 0; I < Count; ++I)
    {
        SIZE_T Length = 0;
        InfoQueue->GetMessage(I, nullptr, &Length);

        std::vector<char> Storage(Length);
        D3D12_MESSAGE* Message = reinterpret_cast<D3D12_MESSAGE*>(Storage.data());
        if (SUCCEEDED(InfoQueue->GetMessage(I, Message, &Length)) &&
            Message->Severity <= D3D12_MESSAGE_SEVERITY_WARNING)
        {
            Log("[D3D12 debug] %s", Message->pDescription);
        }
    }

    InfoQueue->ClearStoredMessages();
}

// ---------------------------------------------------------------------------------------------------------------------
// Command list

void HD3D12CommandList::BeginRenderPass(const HRenderPassDesc& Desc)
{
    ID3D12GraphicsCommandList* L = Owner->List.Get();

    D3D12_CPU_DESCRIPTOR_HANDLE Rtv = Owner->RtvHeap->GetCPUDescriptorHandleForHeapStart();
    Rtv.ptr += static_cast<SIZE_T>(Owner->Frame) * Owner->RtvStride;
    const D3D12_CPU_DESCRIPTOR_HANDLE Dsv = Owner->DsvHeap->GetCPUDescriptorHandleForHeapStart();

    L->OMSetRenderTargets(1, &Rtv, FALSE, &Dsv);
    L->ClearRenderTargetView(Rtv, Desc.ClearColor, 0, nullptr);
    L->ClearDepthStencilView(Dsv, D3D12_CLEAR_FLAG_DEPTH, Desc.ClearDepth, 0, 0, nullptr);

    const D3D12_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Owner->Width),
                                      static_cast<float>(Owner->Height), 0.0f, 1.0f };
    const D3D12_RECT Scissor = { 0, 0, static_cast<LONG>(Owner->Width), static_cast<LONG>(Owner->Height) };
    L->RSSetViewports(1, &Viewport);
    L->RSSetScissorRects(1, &Scissor);
}

void HD3D12CommandList::SetPipeline(HPipelineHandle Hnd)
{
    const HD3D12Pipeline* Pipeline = Owner->Pipelines.Get(Hnd);
    if (!Pipeline)
    {
        return;
    }

    ID3D12GraphicsCommandList* L = Owner->List.Get();
    L->SetGraphicsRootSignature(Pipeline->RootSignature.Get());
    L->SetPipelineState(Pipeline->State.Get());
    L->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void HD3D12CommandList::SetVertexBuffer(uint32_t Slot, HBufferHandle Hnd, uint64_t Offset)
{
    const HD3D12Buffer* Buffer = Owner->Buffers.Get(Hnd);
    if (!Buffer)
    {
        return;
    }

    D3D12_VERTEX_BUFFER_VIEW View = {};
    View.BufferLocation = Buffer->Resource->GetGPUVirtualAddress() + Offset;
    View.SizeInBytes = static_cast<UINT>(Buffer->Desc.Size - Offset);
    View.StrideInBytes = Buffer->Desc.Stride;
    Owner->List->IASetVertexBuffers(Slot, 1, &View);
}

void HD3D12CommandList::SetIndexBuffer(HBufferHandle Hnd)
{
    const HD3D12Buffer* Buffer = Owner->Buffers.Get(Hnd);
    if (!Buffer)
    {
        return;
    }

    D3D12_INDEX_BUFFER_VIEW View = {};
    View.BufferLocation = Buffer->Resource->GetGPUVirtualAddress();
    View.SizeInBytes = static_cast<UINT>(Buffer->Desc.Size);
    View.Format = Buffer->Desc.Stride == 2 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT;
    Owner->List->IASetIndexBuffer(&View);
}

void HD3D12CommandList::PushConstants(const void* Data, uint32_t Bytes)
{
    Owner->List->SetGraphicsRoot32BitConstants(0, Bytes / 4, Data, 0);
}

void HD3D12CommandList::DrawIndexed(uint32_t IndexCount, uint32_t InstanceCount, uint32_t FirstIndex,
                                   int32_t BaseVertex, uint32_t FirstInstance)
{
    Owner->List->DrawIndexedInstanced(IndexCount, InstanceCount, FirstIndex, BaseVertex, FirstInstance);
}

} // namespace

std::unique_ptr<HDevice> CreateD3D12Device(const HDeviceDesc& Desc)
{
    auto Device = std::make_unique<HD3D12Device>();
    if (!Device->Init(Desc))
    {
        return nullptr;
    }

    return Device;
}

} // namespace heed::rhi
