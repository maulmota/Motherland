cmake_minimum_required(VERSION 3.24)
project(MotherlandBalance LANGUAGES C CXX)

# Compile the game's own simulation without a client, network service or profile.
set(MOTHERLAND_SERVER_ONLY ON)
set(BUILD_TESTING OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_subdirectory(../.. game EXCLUDE_FROM_ALL)

add_executable(route_study ../route_study.cpp)
add_executable(critical_curve ../critical_curve.cpp)
target_link_libraries(route_study PRIVATE ml_rules)
target_link_libraries(critical_curve PRIVATE ml_rules)
add_custom_target(balance ALL DEPENDS motherland_pressure route_study critical_curve)
