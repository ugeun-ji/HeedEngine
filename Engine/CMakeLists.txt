set(HEED_ENGINE_SOURCES
    Core/Handle.h
    Core/HandlePool.h
    Core/Entity.h
    Core/TypeId.h
    Core/Store.h
    Core/Events.h
    Core/World.h
    Core/Schedule.h
    Core/Schedule.cpp
    Core/Math.h
    Core/Random.h
    Core/Log.h
    Core/Log.cpp
    Platform/Window.h
    Platform/Window.cpp
    Platform/Time.h
    Platform/File.h
    Platform/File.cpp
    App/App.h
    App/App.cpp
    App/AppResources.h
    Scene/Transform.h
    Render/Camera.h
    Render/Camera.cpp
    Render/Renderer.h
    Render/Renderer.cpp
    Render/Mesh.h
    Render/Mesh.cpp
    Render/MeshRender.h
    Render/MeshRender.cpp
    RHI/RHI.h
    RHI/RHI.cpp
    RHI_D3D12/D3D12Device.cpp
)

add_library(HeedEngine STATIC ${HEED_ENGINE_SOURCES})
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${HEED_ENGINE_SOURCES})

target_include_directories(HeedEngine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(HeedEngine PUBLIC d3d12 dxgi d3dcompiler dxguid)
target_compile_definitions(HeedEngine PRIVATE HEED_SHADER_DIR="${PROJECT_SOURCE_DIR}/Shaders/")
