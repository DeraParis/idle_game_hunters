cmake_minimum_required(VERSION 3.20)
project(sdl_idle_game LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(SDL3 REQUIRED CONFIG)
find_package(SDL3_ttf REQUIRED CONFIG)
find_package(Threads REQUIRED)

# Simulation code: no SDL or OpenGL, so it can be tested without a window.
add_library(world STATIC
  src/core/Parameters.cpp
  src/assistant/Chat.cpp
  src/assistant/GameLog.cpp
  src/assistant/LiveParameters.cpp
  src/backend/Census.cpp
  src/companion/Changes.cpp
  src/companion/Story.cpp src/companion/Words.cpp
  src/companion/Words.cpp
  src/backend/Forest.cpp
  src/backend/Territories.cpp
  src/backend/Paths.cpp
  src/backend/Simulation.cpp
  src/backend/Hydraulics.cpp
  src/backend/IslandPlan.cpp
  src/backend/Terrain.cpp
  src/backend/ViewField.cpp
  src/backend/World.cpp
  src/creatures/Birds.cpp
  src/creatures/Creatures.cpp
  src/creatures/Fights.cpp
  src/creatures/Goats.cpp
  src/creatures/Herds.cpp
  src/creatures/Rabbits.cpp
  src/creatures/Gorillas.cpp
  src/creatures/GroundMemory.cpp
  src/creatures/Humans.cpp
  src/creatures/Names.cpp
  src/creatures/Walkers.cpp
  src/frontend/Camera.cpp
  src/frontend/GraphicsCard.cpp)
target_include_directories(world PUBLIC src)
target_include_directories(world SYSTEM PUBLIC third_party)
target_link_libraries(world PUBLIC Threads::Threads)
target_compile_options(world PRIVATE -Wall -Wextra)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")  # false alarm of GCC inside the JSON library
  set_source_files_properties(src/core/Parameters.cpp src/assistant/Chat.cpp src/assistant/GameLog.cpp src/assistant/LiveParameters.cpp src/companion/Changes.cpp src/companion/Story.cpp src/companion/Words.cpp
    PROPERTIES COMPILE_OPTIONS -Wno-array-bounds)
endif()

add_executable(sdl_idle_game
  src/main.cpp
  src/frontend/AiProcess.cpp
  src/frontend/Bodies.cpp
  src/frontend/Buildings.cpp
  src/frontend/ChatPanel.cpp
  src/frontend/Gl.cpp
  src/frontend/Graph.cpp
  src/frontend/Hud.cpp
  src/frontend/Input.cpp
  src/frontend/Painter.cpp
  src/frontend/Plants.cpp
  src/frontend/PostProcess.cpp
  src/frontend/Renderer.cpp
  src/frontend/Scenery.cpp
  src/frontend/Sculpture.cpp
  src/frontend/Textures.cpp
  src/frontend/Window.cpp)
target_link_libraries(sdl_idle_game PRIVATE world SDL3::SDL3 SDL3_ttf::SDL3_ttf)
target_compile_options(sdl_idle_game PRIVATE -Wall -Wextra)

# The AI, only if tools/install_ai.sh has installed its engine.
set(ENGINE ${CMAKE_SOURCE_DIR}/IA/engine)
if(EXISTS ${ENGINE}/lib/libllama.a)
  add_executable(companion src/companion/main.cpp src/companion/Brain.cpp)
  target_include_directories(companion SYSTEM PRIVATE ${ENGINE}/include)
  target_link_libraries(companion PRIVATE world ${ENGINE}/lib/libllama.a ${ENGINE}/lib/libggml.a ${ENGINE}/lib/libggml-cpu.a ${ENGINE}/lib/libggml-base.a ${CMAKE_DL_LIBS})
  target_compile_options(companion PRIVATE -Wall -Wextra)
  set_target_properties(companion PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${ENGINE})
endif()

enable_testing()
foreach(test assistant_test world_test birds_test goats_test gorillas_test graphics_test humans_test island_test rabbits_test rivers_test simulation_test trees_test)
  add_executable(${test} tests/${test}.cpp)
  target_link_libraries(${test} PRIVATE world)
  add_test(NAME ${test} COMMAND ${test} ${CMAKE_SOURCE_DIR}/IA/parameters.json)
endforeach()
# By default, it only runs with the hunt of the gorillas.
foreach(hunted all none)
  add_test(NAME humans_test_${hunted} COMMAND humans_test ${CMAKE_SOURCE_DIR}/IA/parameters.json 4 15 ${hunted})
endforeach()
