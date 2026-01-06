cmake_minimum_required(VERSION 3.16)
project(MinecraftInjector VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find JNI
find_package(JNI REQUIRED)

# Include directories
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${JNI_INCLUDE_DIRS}
)

# Platform-specific settings
if(WIN32)
    add_definitions(-DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN)
endif()

# Injector executable
add_executable(mc_injector
    src/main.cpp
    src/injector.cpp
)

target_link_libraries(mc_injector PRIVATE
    kernel32
    user32
    advapi32
)

# Mapper DLL
add_library(mapper SHARED
    src/mapper_dll.cpp
)

target_link_libraries(mapper PRIVATE
    ${JNI_LIBRARIES}
)

# Set properties for mapper DLL
set_target_properties(mapper PROPERTIES
    OUTPUT_NAME "mapper"
    PREFIX ""
)

# Set output directories
set_target_properties(mc_injector mapper PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin
)

# Install targets
install(TARGETS mc_injector mapper
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION bin
)
