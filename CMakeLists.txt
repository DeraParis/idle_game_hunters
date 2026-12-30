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
  src/backend/Census.cpp
  src/backend/Forest.cpp
  src/backend/Territories.cpp
  src/backend/Paths.cpp
  src/backend/Simulation.cpp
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
  src/frontend/Camera.cpp)
target_include_directories(world PUBLIC src)
target_include_directories(world SYSTEM PUBLIC third_party)
target_link_libraries(world PUBLIC Threads::Threads)
target_compile_options(world PRIVATE -Wall -Wextra)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")  # false alarm of GCC inside the JSON library
  set_source_files_properties(src/core/Parameters.cpp PROPERTIES COMPILE_OPTIONS -Wno-array-bounds)
endif()

add_executable(sdl_idle_game
  src/main.cpp
  src/frontend/Bodies.cpp
  src/frontend/Buildings.cpp
  src/frontend/Gl.cpp
  src/frontend/Graph.cpp
  src/frontend/Hud.cpp
  src/frontend/Input.cpp
  src/frontend/Painter.cpp
  src/frontend/Renderer.cpp
  src/frontend/Sculpture.cpp
  src/frontend/Window.cpp)
target_link_libraries(sdl_idle_game PRIVATE world SDL3::SDL3 SDL3_ttf::SDL3_ttf)
target_compile_options(sdl_idle_game PRIVATE -Wall -Wextra)

enable_testing()
foreach(test world_test birds_test goats_test gorillas_test humans_test rabbits_test simulation_test trees_test)
  add_executable(${test} tests/${test}.cpp)
  target_link_libraries(${test} PRIVATE world)
  add_test(NAME ${test} COMMAND ${test} ${CMAKE_SOURCE_DIR}/parameters.json)
endforeach()
