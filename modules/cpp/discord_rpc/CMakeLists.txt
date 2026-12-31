cmake_minimum_required(VERSION 3.16)
project(carrot_discord_rpc VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(WIN32)
    file(TO_CMAKE_PATH "$ENV{USERPROFILE}" CARROT_HOME)
else()
    set(CARROT_HOME "$ENV{HOME}")
endif()
set(CMAKE_INSTALL_PREFIX "${CARROT_HOME}/.local")

set(CARROT_IMPORT_LIB "" CACHE FILEPATH "Carrot interpreter import library (Windows only)")

find_package(Threads REQUIRED)

add_library(${PROJECT_NAME} SHARED
    mod.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE
    "."
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    Threads::Threads
)

if(WIN32 AND CARROT_IMPORT_LIB)
    target_link_libraries(${PROJECT_NAME} PRIVATE "${CARROT_IMPORT_LIB}")
endif()

if(APPLE)
    target_link_options(${PROJECT_NAME} PRIVATE
        "-undefined" "dynamic_lookup"
    )
elseif(NOT MSVC)
    target_link_options(${PROJECT_NAME} PRIVATE
        "-static-libgcc"
        "-static-libstdc++"
    )
endif()

install(TARGETS ${PROJECT_NAME}
    LIBRARY DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/carrot/CAPI"
    RUNTIME DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/carrot/CAPI"
    ARCHIVE DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/carrot/CAPI"
)
