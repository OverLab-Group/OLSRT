# ==============================================================================
# OLSRT - CMake Build Configuration
# ==============================================================================
# This is the CMake build system configuration for OLSRT, providing IDE-friendly
# cross-platform compilation with support for multiple generators.
# ==============================================================================

cmake_minimum_required(VERSION 3.12)
project(OLSRT 
    VERSION 1.3.5
    DESCRIPTION "OverLab Streams Runtime — concurrency and stream runtime infrastructure"
    LANGUAGES C
    HOMEPAGE_URL "https://github.com/OverLab-Group/OLSRT"
)

# ------------------------------------------------------------------------------
# PROJECT METADATA AND CONFIGURATION
# ------------------------------------------------------------------------------
#
# The codebase uses POSIX symbols (nanosleep, sem_timedwait,
# clock_gettime, pthread_rwlock_t, ...) and the `asm` keyword
# in its POSIX backend. These require GNU extensions, which the
# Makefile enables with -std=gnu11. Setting CMAKE_C_EXTENSIONS
# ON tells CMake to use -std=gnu11 instead of -std=c11.
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# Position-independent code is set on the OLSRT targets below.

# Build type configuration
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

# ------------------------------------------------------------------------------
# PLATFORM DETECTION AND CONFIGURATION
# ------------------------------------------------------------------------------
message(STATUS "🔍 Detecting platform...")
message(STATUS "  System: ${CMAKE_SYSTEM_NAME}")
message(STATUS "  Processor: ${CMAKE_SYSTEM_PROCESSOR}")

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(PLATFORM "linux")
    set(PLATFORM_DEFINITIONS _LINUX __linux__)
    message(STATUS "  Platform: Linux")
    
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(PLATFORM "windows")
    set(PLATFORM_DEFINITIONS _WINDOWS _WIN32 WIN32_LEAN_AND_MEAN)
    message(STATUS "  Platform: Windows")
    
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(PLATFORM "darwin")
    set(PLATFORM_DEFINITIONS _APPLE __APPLE__ __MACH__)
    set(CMAKE_MACOSX_RPATH ON)
    message(STATUS "  Platform: macOS")
    
elseif(CMAKE_SYSTEM_NAME MATCHES "BSD")
    set(PLATFORM "bsd")
    set(PLATFORM_DEFINITIONS _BSD __BSD__)
    message(STATUS "  Platform: BSD")
    
else()
    message(WARNING "⚠️  Unknown platform: ${CMAKE_SYSTEM_NAME}")
    set(PLATFORM "unknown")
endif()

# ------------------------------------------------------------------------------
# ARCHITECTURE DETECTION
# ------------------------------------------------------------------------------
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
        set(ARCH "aarch64")
    else()
        set(ARCH "x86_64")
    endif()
else()
    set(ARCH "i686")
endif()
message(STATUS "  Architecture: ${ARCH}")

# ------------------------------------------------------------------------------
# COMPILER FLAGS CONFIGURATION
# ------------------------------------------------------------------------------
# Common compiler options are applied to OLSRT targets below, not globally.

# Platform-specific flags
if(PLATFORM STREQUAL "linux")
    set(PLATFORM_FLAGS "-fPIC")
    set(PLATFORM_LIBS pthread rt dl)
    
elseif(PLATFORM STREQUAL "windows")
    set(PLATFORM_FLAGS "")
    set(PLATFORM_LIBS ws2_32)
    
elseif(PLATFORM STREQUAL "darwin")
    set(PLATFORM_FLAGS "-fPIC")
    set(PLATFORM_LIBS "")
    
elseif(PLATFORM STREQUAL "bsd")
    set(PLATFORM_FLAGS "-fPIC")
    set(PLATFORM_LIBS pthread)
endif()

# Compiler options are target-scoped below; leave parent-project flags untouched.

# ------------------------------------------------------------------------------
# SOURCE FILES CONFIGURATION
# ------------------------------------------------------------------------------
# Find all C source files
file(GLOB_RECURSE SRC_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/code/streams/*.c"
)

if(NOT SRC_FILES)
    message(FATAL_ERROR "❌ No source files found in src/code/streams/")
endif()

message(STATUS "📁 Found ${SRC_FILES} source files")

# ------------------------------------------------------------------------------
# INCLUDE DIRECTORIES
# ------------------------------------------------------------------------------
message(STATUS "Include directories will be attached to the OLSRT targets")

# ------------------------------------------------------------------------------
# TARGET DEFINITION - SHARED LIBRARY
# ------------------------------------------------------------------------------
# Create shared library
add_library(olsrt SHARED ${SRC_FILES})

target_include_directories(olsrt
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/includes>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/includes/code>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/includes/code/streams>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/includes/runtime>
        $<INSTALL_INTERFACE:include/olsrt>
)

if(PLATFORM_DEFINITIONS)
    target_compile_definitions(olsrt PRIVATE ${PLATFORM_DEFINITIONS})
endif()

if(MSVC)
    target_compile_options(olsrt PRIVATE /W4)
else()
    target_compile_options(olsrt PRIVATE -Wall -Wextra)
    if(PLATFORM_FLAGS)
        target_compile_options(olsrt PRIVATE ${PLATFORM_FLAGS})
    endif()
endif()

# Set target properties
set_target_properties(olsrt PROPERTIES
    OUTPUT_NAME "olsrt"
    POSITION_INDEPENDENT_CODE ON
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
    DEBUG_POSTFIX "_d"
)

# Link platform libraries
target_link_libraries(olsrt PRIVATE ${PLATFORM_LIBS})

# Set output directory
set_target_properties(olsrt PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/${PLATFORM}/${ARCH}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/${PLATFORM}/${ARCH}"
)

message(STATUS "📦 Library target 'olsrt' created")

# ------------------------------------------------------------------------------
# OPTIONAL: STATIC LIBRARY TARGET
# ------------------------------------------------------------------------------
option(BUILD_STATIC "Build static library" OFF)
if(BUILD_STATIC)
    add_library(olsrt_static STATIC ${SRC_FILES})
    target_include_directories(olsrt_static
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/includes>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/includes/code>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/includes/code/streams>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/includes/runtime>
            $<INSTALL_INTERFACE:include/olsrt>
    )
    if(PLATFORM_DEFINITIONS)
        target_compile_definitions(olsrt_static PRIVATE ${PLATFORM_DEFINITIONS})
    endif()
    if(MSVC)
        target_compile_options(olsrt_static PRIVATE /W4)
    else()
        target_compile_options(olsrt_static PRIVATE -Wall -Wextra)
        if(PLATFORM_FLAGS)
            target_compile_options(olsrt_static PRIVATE ${PLATFORM_FLAGS})
        endif()
    endif()
    set_target_properties(olsrt_static PROPERTIES
        OUTPUT_NAME "olsrt"
        POSITION_INDEPENDENT_CODE ON
    )
    target_link_libraries(olsrt_static PRIVATE ${PLATFORM_LIBS})
    message(STATUS "📦 Static library target created")
endif()

# ------------------------------------------------------------------------------
# CROSS-COMPILATION SUPPORT
# ------------------------------------------------------------------------------
option(ENABLE_CROSS_COMPILE "Enable cross-compilation" OFF)
if(ENABLE_CROSS_COMPILE)
    message(STATUS "🌍 Cross-compilation enabled")
    # Note: Toolchain files should be provided for cross-compilation
endif()

# ------------------------------------------------------------------------------
# TESTING SUPPORT
# ------------------------------------------------------------------------------
option(BUILD_TESTS "Build test executables" OFF)
if(BUILD_TESTS)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
        enable_testing()
        add_subdirectory(tests)
        message(STATUS "🧪 Test configuration enabled")
    else()
        message(WARNING "BUILD_TESTS=ON, but tests/CMakeLists.txt is absent; CMake will not configure the test sources.")
    endif()
endif()

# ------------------------------------------------------------------------------
# INSTALLATION CONFIGURATION
# ------------------------------------------------------------------------------
# Install library
install(TARGETS olsrt
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
    RUNTIME DESTINATION bin
)
if(BUILD_STATIC)
    install(TARGETS olsrt_static
        ARCHIVE DESTINATION lib
    )
endif()

# Install headers
install(DIRECTORY includes/
    DESTINATION include/olsrt
    FILES_MATCHING PATTERN "*.h"
)

# Generate pkg-config file
#
# Disabled by default in v1.3.2. The .in file is a stub and the
# accompanying install(EXPORT) rule is not yet in the tree, so
# enabling the option would fail at configure time. The EXISTS
# guard means the block runs only when a real configuration file
# is present.
option(GENERATE_PKGCONFIG "Generate the guarded CMake package config (legacy option name)" OFF)
if(GENERATE_PKGCONFIG AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/olsrt-config.cmake.in")
    include(CMakePackageConfigHelpers)
    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/olsrt-config.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/olsrt-config.cmake"
        INSTALL_DESTINATION lib/cmake/olsrt
    )
    message(STATUS "CMake package config generation enabled (this does not generate a .pc file)")
endif()

# ------------------------------------------------------------------------------
# CUSTOM TARGETS
# ------------------------------------------------------------------------------
# Compatibility target: this build tree is configured for one platform/toolchain.
# A real platform matrix requires separate build directories and toolchain files.
add_custom_target(all-platforms
    COMMENT "Building OLSRT for the currently configured platform..."
    DEPENDS olsrt
)

# Display build information
add_custom_target(build-info
    COMMAND ${CMAKE_COMMAND} -E echo "OLSRT Build Information:"
    COMMAND ${CMAKE_COMMAND} -E echo "  Platform: ${PLATFORM}"
    COMMAND ${CMAKE_COMMAND} -E echo "  Architecture: ${ARCH}"
    COMMAND ${CMAKE_COMMAND} -E echo "  Build Type: ${CMAKE_BUILD_TYPE}"
    COMMAND ${CMAKE_COMMAND} -E echo "  Source Files: ${SRC_FILES}"
    VERBATIM
)

# ------------------------------------------------------------------------------
# GENERATOR-SPECIFIC CONFIGURATION
# ------------------------------------------------------------------------------
# Multi-configuration generators (Visual Studio, Xcode)
if(CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_CONFIGURATION_TYPES "Debug;Release;MinSizeRel;RelWithDebInfo")
    set(CMAKE_CONFIGURATION_TYPES "${CMAKE_CONFIGURATION_TYPES}" CACHE STRING
        "Reset the configurations to what we need" FORCE)
endif()

# ------------------------------------------------------------------------------
# POST-BUILD MESSAGES
# ------------------------------------------------------------------------------
message(STATUS "")
message(STATUS "✅ OLSRT CMake configuration complete!")
message(STATUS "========================================")
message(STATUS "To build:")
message(STATUS "  cmake -S . -B build")
message(STATUS "  cmake --build build")
message(STATUS "  make")
message(STATUS "")
message(STATUS "Build options:")
message(STATUS "  -DCMAKE_BUILD_TYPE=Debug|Release|RelWithDebInfo|MinSizeRel")
message(STATUS "  -DBUILD_STATIC=ON|OFF")
message(STATUS "  -DBUILD_TESTS=ON|OFF")
message(STATUS "  -DGENERATE_PKGCONFIG=ON|OFF")
message(STATUS "========================================")

# ==============================================================================
# END OF CMAKE CONFIGURATION
# ==============================================================================
