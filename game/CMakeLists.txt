cmake_minimum_required(VERSION 3.21)

project(OpenTE
    VERSION 0.1.0
    DESCRIPTION "An open-source clone of Trade Empires (2001)"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra)
endif()

find_package(SDL2 CONFIG REQUIRED)
find_package(SDL2_image CONFIG REQUIRED)
find_package(SDL2_mixer CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)

# The game itself, without SDL, so that it can be run and tested headless.
add_library(opente_sim STATIC
    src/core/save_store.cpp
    src/data/registry.cpp
    src/sim/abilities.cpp
    src/sim/advances.cpp
    src/sim/combat.cpp
    src/sim/construction.cpp
    src/sim/depot_route.cpp
    src/sim/economy.cpp
    src/sim/encounters.cpp
    src/sim/events.cpp
    src/sim/game_session.cpp
    src/sim/market.cpp
    src/sim/market_names.cpp
    src/sim/merchant.cpp
    src/sim/save_game.cpp
    src/sim/starting_buildings.cpp
    src/sim/trading.cpp
    src/sim/travel.cpp
    src/world/pathway.cpp
    src/world/placement.cpp
    src/world/region.cpp
    src/world/travel.cpp
    src/world/world.cpp
)
target_include_directories(opente_sim PUBLIC src)
target_link_libraries(opente_sim PUBLIC nlohmann_json::nlohmann_json)

add_executable(save_test EXCLUDE_FROM_ALL tests/save_test.cpp)
target_link_libraries(save_test PRIVATE opente_sim)

add_executable(events_test EXCLUDE_FROM_ALL tests/events_test.cpp)
target_link_libraries(events_test PRIVATE opente_sim)

add_executable(combat_test EXCLUDE_FROM_ALL tests/combat_test.cpp)
target_link_libraries(combat_test PRIVATE opente_sim)

add_executable(opente
    src/main.cpp
    src/audio/audio_system.cpp
    src/audio/cues.cpp
    src/core/app.cpp
    src/core/paths.cpp
    src/core/scene_manager.cpp
    src/gameplay/advances_controller.cpp
    src/gameplay/anim_script.cpp
    src/gameplay/building_hint.cpp
    src/gameplay/combat_controller.cpp
    src/gameplay/commodity_hint.cpp
    src/gameplay/construction_controller.cpp
    src/gameplay/construction_mode.cpp
    src/gameplay/demand_window.cpp
    src/gameplay/dev_tools.cpp
    src/gameplay/episode_map_view.cpp
    src/gameplay/event_icons.cpp
    src/gameplay/event_text.cpp
    src/gameplay/gameplay_scene.cpp
    src/gameplay/graduation_controller.cpp
    src/gameplay/map_labels.cpp
    src/gameplay/map_renderer.cpp
    src/gameplay/map_window.cpp
    src/gameplay/map_windows.cpp
    src/gameplay/market_window.cpp
    src/gameplay/merchant_text.cpp
    src/gameplay/merchants_controller.cpp
    src/gameplay/message_stack.cpp
    src/gameplay/production_window.cpp
    src/gameplay/region_map_view.cpp
    src/gameplay/resource_window.cpp
    src/gameplay/routes_controller.cpp
    src/gameplay/signpost_window.cpp
    src/gameplay/terrain_view.cpp
    src/input/key_bindings.cpp
    src/render/anchored_sprite.cpp
    src/render/area_overlay.cpp
    src/render/font.cpp
    src/render/font_cache.cpp
    src/render/sprite_cache.cpp
    src/render/terrain_renderer.cpp
    src/render/terrain_tileset.cpp
    src/render/texture.cpp
    src/ui/advance_dialog.cpp
    src/ui/advances_panel.cpp
    src/ui/build_menu.cpp
    src/ui/combat_dialog.cpp
    src/ui/confirm_dialog.cpp
    src/ui/graduation_dialog.cpp
    src/ui/hud.cpp
    src/ui/main_menu_scene.cpp
    src/ui/manager.cpp
    src/ui/merchant_panel.cpp
    src/ui/new_game_scene.cpp
    src/ui/panel.cpp
    src/ui/route_panel.cpp
    src/ui/save_scene.cpp
    src/ui/scroll_area.cpp
    src/ui/sprite_draw.cpp
    src/ui/text_layout.cpp
)

target_link_libraries(opente PRIVATE
    opente_sim
    $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main>
    $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>
    $<IF:$<TARGET_EXISTS:SDL2_image::SDL2_image>,SDL2_image::SDL2_image,SDL2_image::SDL2_image-static>
    $<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer>,SDL2_mixer::SDL2_mixer,SDL2_mixer::SDL2_mixer-static>
    nlohmann_json::nlohmann_json
    imgui::imgui
)

# Place the executable directly in the build output directory (no per-config
# subfolder) so the `game_data/` directory produced by the extractor can sit
# next to it at a predictable relative path during development.
set_target_properties(opente PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_BINARY_DIR}/bin"
)

# On Windows, vcpkg-built SDL2 libraries are shared DLLs; copy them next to
# the executable so it runs without manually fiddling with PATH.
if(WIN32)
    add_custom_command(TARGET opente POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:opente>
            $<TARGET_FILE_DIR:opente>
        COMMAND_EXPAND_LISTS
    )
endif()

install(TARGETS opente RUNTIME DESTINATION bin)
if(WIN32)
    install(FILES $<TARGET_RUNTIME_DLLS:opente> DESTINATION bin)
endif()
