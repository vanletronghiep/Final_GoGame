cmake_minimum_required(VERSION 3.24)
project(GoGame LANGUAGES CXX)

# Enforce C++20 standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Core game logic library (headless, no GUI dependencies)
add_library(gocore STATIC
    src/Types.cpp
    src/Paths.cpp
    src/Board.cpp
    src/Position.cpp
    src/Settings.cpp
    src/Scoring.cpp
    src/Game.cpp
    src/Evaluator.cpp
    src/SaveManager.cpp
    src/AI.cpp
)

target_include_directories(gocore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

find_package(Threads REQUIRED)
target_link_libraries(gocore PUBLIC Threads::Threads)

enable_testing()
add_executable(game_tests tests/game_tests.cpp)
target_link_libraries(game_tests PRIVATE gocore)
foreach(scenario RANGE 1 30)
    add_test(NAME game_tests.${scenario} COMMAND game_tests ${scenario})
    set_tests_properties(game_tests.${scenario} PROPERTIES TIMEOUT 60)
endforeach()

option(GO_BUILD_GUI "Build SFML presentation targets and their tests" ON)

# ---------------------------------------------------------------
# T01 Area Scoring test harness
# ---------------------------------------------------------------
add_executable(t01_tests
    tests/t01_tests.cpp
)

target_link_libraries(t01_tests PRIVATE
    gocore
)
# ---------------------------------------------------------------
# T02 Area Scoring test harness
# ---------------------------------------------------------------
add_executable(t02_tests
    tests/t02_tests.cpp
)

target_link_libraries(t02_tests PRIVATE
    gocore
)
# ---------------------------------------------------------------
# T03 Area Scoring test harness
# ---------------------------------------------------------------
add_executable(t03_tests
    tests/t03_tests.cpp
)

target_link_libraries(t03_tests PRIVATE
    gocore
)
# ---------------------------------------------------------------
# T04 Area Scoring test harness
# ---------------------------------------------------------------
add_executable(t04_tests
    tests/t04_tests.cpp
)

target_link_libraries(t04_tests PRIVATE
    gocore
)
# ---------------------------------------------------------------
# T06 Area Scoring test harness
# ---------------------------------------------------------------
add_executable(t06_tests
    tests/t06_tests.cpp
)

target_link_libraries(t06_tests PRIVATE
    gocore
)
# ---------------------------------------------------------------
# T08 Area Scoring test harness
# ---------------------------------------------------------------
add_executable(t08_tests
    tests/t08_tests.cpp
)

target_link_libraries(t08_tests PRIVATE
    gocore
)
# ---------------------------------------------------------------
# T09 Area Scoring test harness
# ---------------------------------------------------------------
add_executable(t09_tests
    tests/t09_tests.cpp
)

target_link_libraries(t09_tests PRIVATE
    gocore
)
# ---------------------------------------------------------------
# T10 SaveManager test harness
# ---------------------------------------------------------------
add_executable(t10_tests
    tests/t10_tests.cpp
)

target_link_libraries(t10_tests PRIVATE
    gocore
)
# ---------------------------------------------------------------
# T11 Heuristic Evaluator test harness
# ---------------------------------------------------------------
add_executable(t11_tests
    tests/t11_tests.cpp
)

target_link_libraries(t11_tests PRIVATE
    gocore
)

# ---------------------------------------------------------------
# Presentation binary (SFML 3.0.2 only; gocore stays headless)
# ---------------------------------------------------------------
# The `GoGame` executable accumulates presentation sources as each
# task lands; T15 adds the widget library (src/Gui.cpp). Its entry
# point (src/Main.cpp) is delivered by a later task, so until then the
# target is wired into the build graph but does not yet link.
if(GO_BUILD_GUI)
find_package(SFML 3.0.2 COMPONENTS Graphics Window Audio REQUIRED)

add_library(gopresentation STATIC src/Theme.cpp src/BoardView.cpp)
target_link_libraries(gopresentation PUBLIC gocore SFML::Graphics)

add_executable(GoGame
    src/main.cpp
    src/Gui.cpp
    src/Audio.cpp
    src/Screens.cpp
    src/UI.cpp
)

target_link_libraries(GoGame PRIVATE
    gopresentation
    SFML::Graphics
    SFML::Window
    SFML::Audio
)

# ---------------------------------------------------------------
# T15 widget test harness (independent of GoGame; runs headless).
# Run from the repository root so Paths::getAssetsDir() resolves
# assets/fonts/*.ttf (auto-creation of saves/ happens under the
# executable directory, i.e. build/).
# ---------------------------------------------------------------
add_executable(t15_tests
    tests/t15_tests.cpp
    src/Gui.cpp
    src/Paths.cpp
)

target_include_directories(t15_tests PRIVATE include)

target_link_libraries(t15_tests PRIVATE
    SFML::Graphics
    SFML::Window
)
# ---------------------------------------------------------------
# T16 
# ---------------------------------------------------------------
add_executable(t16_tests
    tests/t16_tests.cpp
)

target_link_libraries(t16_tests PRIVATE
    gopresentation
)

# ---------------------------------------------------------------
# T17 audio test harness (independent of GoGame; runs headless).
# Mirrors t15_tests. Run from the repository root so
# Paths::getAssetsDir() resolves assets/audio/**. Only the Audio
# component is linked (Audio brings System along).
# ---------------------------------------------------------------
add_executable(t17_tests
    tests/t17_tests.cpp
    src/Audio.cpp
    src/Paths.cpp
)

target_include_directories(t17_tests PRIVATE include)

target_link_libraries(t17_tests PRIVATE
    SFML::Audio
)

# ---------------------------------------------------------------
# T18 BoardView
# ---------------------------------------------------------------
add_executable(t18_tests
    tests/t18_tests.cpp
)

target_link_libraries(t18_tests PRIVATE
    gopresentation
)
endif()

# ---------------------------------------------------------------
# T12 AI difficulty tier test harness (independent of GoGame; runs
# headless against gocore). Threads is linked for TC16's
# std::thread cooperative-stop case. Run from the repository root.
# ---------------------------------------------------------------
add_executable(t12_tests
    tests/t12_tests.cpp
)

target_link_libraries(t12_tests PRIVATE
    gocore
    Threads::Threads
)

# ---------------------------------------------------------------
# T13 AIPlayer async wrapper test harness (independent of GoGame;
# runs headless against gocore). Threads::Threads is linked for
# the drive-to-completion polling loops; reuses the
# find_package(Threads REQUIRED) from the T12 block above.
# Run from the repository root.
# ---------------------------------------------------------------
add_executable(t13_tests
    tests/t13_tests.cpp
)

target_link_libraries(t13_tests PRIVATE
    gocore
    Threads::Threads
)


# ---------------------------------------------------------------
# Register every per-task harness with CTest so `ctest` runs the
# whole suite. They are run from the repository root because they
# resolve assets/ and write their sandboxes under build/.
# ---------------------------------------------------------------
foreach(t t01 t02 t03 t04 t06 t08 t09 t10 t11 t12 t13)
    add_test(NAME ${t} COMMAND ${t}_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endforeach()
set_tests_properties(t12 PROPERTIES TIMEOUT 600)

if(GO_BUILD_GUI)
    foreach(t t15 t16 t17 t18)
        add_test(NAME ${t} COMMAND ${t}_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    endforeach()

    # AI-assisted: see AI111
    add_executable(ui_flow_tests tests/ui_flow_tests.cpp src/Gui.cpp src/Screens.cpp)
    target_link_libraries(ui_flow_tests PRIVATE gopresentation)
    add_test(NAME ui_flow COMMAND ui_flow_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

    add_executable(scoring_ui_tests tests/scoring_ui_tests.cpp src/UI.cpp src/Gui.cpp src/Screens.cpp src/Audio.cpp)
    target_link_libraries(scoring_ui_tests PRIVATE gopresentation SFML::Audio)
    target_compile_definitions(scoring_ui_tests PRIVATE GO_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME scoring_ui COMMAND scoring_ui_tests WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
endif()
