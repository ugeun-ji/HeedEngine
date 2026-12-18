# 범용 게임플레이 모듈. 엔진 코어(Engine)와 분리: 엔진은 게임 개념을 모르고, 게임은 필요한 모듈만 고른다.
set(HEED_GAMEPLAY_SOURCES
    Gameplay/GameplayStages.h
    Gameplay/GameplayStages.cpp
    Gameplay/Movement.h
    Gameplay/Movement.cpp
    Gameplay/Health.h
    Gameplay/Health.cpp
    Gameplay/Combat.h
    Gameplay/Combat.cpp
)

add_library(HeedGameplay STATIC ${HEED_GAMEPLAY_SOURCES})
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${HEED_GAMEPLAY_SOURCES})

target_include_directories(HeedGameplay PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(HeedGameplay PUBLIC HeedEngine)
