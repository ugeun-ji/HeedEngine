set(HEED_SANDBOX_SOURCES
    Main.cpp
    BattleGame.h
    BattleGame.cpp
    BattleRender.h
    BattleRender.cpp
)

add_executable(Sandbox WIN32 ${HEED_SANDBOX_SOURCES})
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${HEED_SANDBOX_SOURCES})

target_link_libraries(Sandbox PRIVATE HeedGameplay)
