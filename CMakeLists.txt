cmake_minimum_required(VERSION 3.16)
project(project_bundler VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Single self-contained executable: link the C/C++ runtime statically so the exe runs on machines
# without Visual Studio or the VC++ Redistributable (no VCRUNTIME140*.dll, MSVCP140*.dll, ucrtbase*.dll).
option(PROJECT_BUNDLER_STATIC_RUNTIME "Link the C/C++ runtime statically" ON)
if(PROJECT_BUNDLER_STATIC_RUNTIME AND MSVC)
    # /MT in Release, /MTd in Debug (must be set before the target is created)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_executable(project_bundler
    src/main.cpp
    src/bundler.cpp
    src/config.cpp
)
target_include_directories(project_bundler PRIVATE src)
target_compile_definitions(project_bundler PRIVATE PROJECT_BUNDLER_VERSION="${PROJECT_VERSION}")

if(PROJECT_BUNDLER_STATIC_RUNTIME AND MINGW)
    target_link_options(project_bundler PRIVATE -static)   # no libstdc++-6.dll / libgcc_s_seh-1.dll / libwinpthread-1.dll
endif()

if(MSVC)
    target_compile_options(project_bundler PRIVATE /W4 /utf-8)
else()
    target_compile_options(project_bundler PRIVATE -Wall -Wextra -Wpedantic)
endif()

# --- install: executable + example config ---
include(GNUInstallDirs)
install(TARGETS project_bundler RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES bundler.json DESTINATION ${CMAKE_INSTALL_DATADIR}/project_bundler)

# --- tests (dry run against a tiny sample project, nothing is written) ---
include(CTest)
if(BUILD_TESTING)
    add_test(NAME dry_run_sample
        COMMAND project_bundler bundler.json
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/sample)
    # project_dir points elsewhere than the working directory
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/project_dir_test.json
         "{ \"project_dir\": \"${CMAKE_CURRENT_SOURCE_DIR}/tests/sample\", \"dry_run\": true }")
    add_test(NAME project_dir_option
        COMMAND project_bundler ${CMAKE_CURRENT_BINARY_DIR}/project_dir_test.json)
    set_tests_properties(project_dir_option PROPERTIES PASS_REGULAR_EXPRESSION "include +src/main.cpp")
    # a folder with CMakeCache.txt must be skipped, normal sources included
    set_tests_properties(dry_run_sample PROPERTIES
        PASS_REGULAR_EXPRESSION "skip dir +mybuild/ +\\(CMake build tree\\)"
        FAIL_REGULAR_EXPRESSION "include +mybuild")
    add_test(NAME missing_config_fails
        COMMAND project_bundler ${CMAKE_CURRENT_SOURCE_DIR}/tests/does_not_exist.json)
    set_tests_properties(missing_config_fails PROPERTIES WILL_FAIL TRUE)
endif()
