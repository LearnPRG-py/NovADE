cmake_minimum_required(VERSION 3.20)
project(RocketPP CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Emit the binary as Rocket++/test so the Tauri backend (run with cwd = Rocket++)
# and the transpiler's relative ../novade-frontend/public/out.js path keep working.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test
  Parser/core_parser.cpp
  Parser/main.cpp
  Parser/Utils.cpp
  Physics/flight_analysis.cpp
  Physics/simulation.cpp
)
