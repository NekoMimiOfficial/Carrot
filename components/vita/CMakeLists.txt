cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(nekko_vita VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)

option(BUILD_DBGSYM "Enables dbgsym." OFF)
option(BUILD_SHARED "Builds a shared library." OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the build type" FORCE)
endif()

if(BUILD_DBGSYM)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Choose the type of build." FORCE)
endif()

include_directories(../nekko/head)
include_directories("../nekko/src/multiplatform")

include_directories(modules)

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(CURL REQUIRED)

include_directories("../nekko/platform/vita")
file(GLOB_RECURSE PLATFORM_SRC ../nekko/src/vita/*.cpp)
file(GLOB_RECURSE PLATFORM_CORE ../nekko/platform/vita/*.cpp)

file(GLOB_RECURSE NOARCH_SRC ../nekko/src/multiplatform/*.cpp)

file(GLOB_RECURSE VITA_MODS modules/*.cpp)


# Meta section
# ~~~~~~~~~~~~
string(TIMESTAMP CURRENT_DATE "%Y-%m-%d %H:%M:%S")
set(COMPILE_DATE ${CURRENT_DATE})

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(GCC_VERSION ${CMAKE_CXX_COMPILER_VERSION})
else()
    set(GCC_VERSION "N/A (Not GCC)")
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/../../meta.c++"
    "${CMAKE_CURRENT_BINARY_DIR}/meta.cpp"
    @ONLY
)
# ~~~~~~~~~~~~


if (BUILD_SHARED)
  add_library(${PROJECT_NAME} SHARED
    ${VITA_MODS}
    ${NOARCH_SRC}
    ${PLATFORM_SRC}
    ${PLATFORM_CORE}
    ${RUNTIME_SRC}
    "${CMAKE_CURRENT_BINARY_DIR}/meta.cpp"
  )
else()
  add_library(${PROJECT_NAME} STATIC
    ${VITA_MODS}
    ${NOARCH_SRC}
    ${PLATFORM_SRC}
    ${PLATFORM_CORE}
    ${RUNTIME_SRC}
    "${CMAKE_CURRENT_BINARY_DIR}/meta.cpp"
  )
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
  ${CMAKE_CURRENT_BINARY_DIR}
)

set_target_properties(${PROJECT_NAME} PROPERTIES
  VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR}
  PUBLIC_HEADER ../../head/*.h
)

target_link_libraries(${PROJECT_NAME}
  CURL::libcurl
  Threads::Threads
)

target_compile_definitions(${PROJECT_NAME} PUBLIC BUILD_VITA)
