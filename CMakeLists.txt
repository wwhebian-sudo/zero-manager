cmake_minimum_required(VERSION 3.16)
project(zero-manager VERSION 1.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

option(ZEROMANAGER_BUILD_TESTS "Build Zero Manager core unit tests" ON)

add_library(zero_manager_core STATIC
    src/model/I18n.cpp
    src/model/ErrorTranslator.cpp
    src/model/ShellRunner.cpp
    src/model/DesktopParser.cpp
    src/model/AppManagerModel.cpp
    src/model/SystemInfoModel.cpp
    src/model/HealthCheckModel.cpp
    src/model/NetworkRescueModel.cpp
    src/model/BackupModel.cpp
    src/model/StartupServiceModel.cpp
    src/model/SystemToolsModel.cpp
    src/viewmodel/MainViewModel.cpp
)

target_include_directories(zero_manager_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(zero_manager_core PUBLIC
    Threads::Threads
)

target_compile_options(zero_manager_core PRIVATE
    -Wall -Wextra -Wpedantic
)

if(ZEROMANAGER_BUILD_TESTS)
    enable_testing()
    add_executable(zero_manager_core_tests
        tests/test_core.cpp
    )
    target_link_libraries(zero_manager_core_tests PRIVATE zero_manager_core)
    add_test(NAME zero_manager_core_tests COMMAND zero_manager_core_tests)
endif()
