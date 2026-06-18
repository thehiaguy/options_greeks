cmake_minimum_required(VERSION 3.16)
project(option_greeks LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# --- core engine library (everything except the TUI entry point) ---
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(FILTER CORE_SOURCES EXCLUDE REGEX ".*/main\\.cpp$")

add_library(og_core STATIC ${CORE_SOURCES})
target_include_directories(og_core PUBLIC ${CMAKE_SOURCE_DIR}/include)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(og_core PRIVATE -Wall -Wextra)
endif()

# --- real-time TUI executable ---
add_executable(option_greeks ${CMAKE_SOURCE_DIR}/src/main.cpp)
target_link_libraries(option_greeks PRIVATE og_core)

# --- tests ---
enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
add_executable(og_tests ${TEST_SOURCES})
target_include_directories(og_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
target_link_libraries(og_tests PRIVATE og_core)
add_test(NAME unit COMMAND og_tests)
