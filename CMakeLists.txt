cmake_minimum_required(VERSION 3.16)
project(KittyUI VERSION 0.1.1 LANGUAGES CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(DRAW REQUIRED IMPORTED_TARGET pangocairo cairo)

add_library(kittyui_core STATIC
    src/parser/parser.cpp
    src/components/components.cpp
    src/components/calculator.cpp
    src/layout/layout.cpp
    src/graphics/graphics.cpp
    src/components/grid.cpp
    src/backends/kitty.cpp
    src/backends/ansi.cpp
)
target_include_directories(kittyui_core PUBLIC include)
target_compile_features(kittyui_core PUBLIC cxx_std_20)
target_link_libraries(kittyui_core PRIVATE PkgConfig::DRAW)

add_executable(kittyui src/main.cpp src/events/terminal.cpp)
target_link_libraries(kittyui PRIVATE kittyui_core)
target_compile_definitions(kittyui PRIVATE KITTYUI_VERSION="${PROJECT_VERSION}")
foreach(target kittyui_core kittyui)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
endforeach()
include(GNUInstallDirs)
install(TARGETS kittyui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

include(CTest)
if(BUILD_TESTING)
    add_executable(kittyui_tests tests/unit.cpp)
    target_link_libraries(kittyui_tests PRIVATE kittyui_core)
    add_test(NAME unit COMMAND kittyui_tests)
    add_test(NAME hello COMMAND kittyui --validate "${CMAKE_CURRENT_SOURCE_DIR}/examples/hello.oui")
    add_test(NAME dashboard COMMAND kittyui --validate "${CMAKE_CURRENT_SOURCE_DIR}/examples/dashboard.oui")
    find_package(Python3 3.9 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME cli COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.py"
            "$<TARGET_FILE:kittyui>" "${CMAKE_CURRENT_SOURCE_DIR}/examples/dashboard.oui")
        set_tests_properties(cli PROPERTIES TIMEOUT 20)
    endif()
endif()
