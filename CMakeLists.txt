cmake_minimum_required(VERSION 4.1)

set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d") # wtf
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_COMPILER "/opt/gcc-16.2/bin/g++")

set(CMAKE_CXX_FLAGS -fdiagnostics-color=always)

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_MODULE_STD ON)
#set(CMAKE_CXX_EXTENSIONS ON)

project(swhip LANGUAGES C CXX)

message(STATUS "CXX compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "CXX compiler version: ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "import std standards: ${CMAKE_CXX_COMPILER_IMPORT_STD}")
message(STATUS "CXX standard: ${CMAKE_CXX_STANDARD}")

# collect all sources
file(GLOB_RECURSE MODULE_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/*.ixx")
file(GLOB_RECURSE CPP_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/*.cpp")

add_executable(vulkan_test)

target_sources(vulkan_test
  PRIVATE ${CPP_SOURCES} ${IMGUI_SOURCES}
  PRIVATE FILE_SET cxx_modules TYPE CXX_MODULES FILES ${MODULE_SOURCES}
)

target_compile_options(vulkan_test PRIVATE -freflection)

target_include_directories(vulkan_test PRIVATE
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
#    "${HAMDBG_DIR}/include" # for stb_image ....
)

# SDL3 installed on the system.
find_package(SDL3 REQUIRED CONFIG)

# Vulkan
find_package(Vulkan REQUIRED)

# OpenGL
#find_package(OpenGL REQUIRED)

# IMGUI
set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/deps/imgui")
file(GLOB IMGUI_SOURCES CONFIGURE_DEPENDS "${IMGUI_DIR}/*.cpp")


# Glaze (JSON parser)
# include(FetchContent)
# FetchContent_Declare(
#   glaze
#   GIT_REPOSITORY https://github.com/stephenberry/glaze.git
#   GIT_TAG v7.8.2
#   GIT_SHALLOW TRUE
# )
# FetchContent_MakeAvailable(glaze)
# target_link_libraries(swhip_console_test PRIVATE glaze::glaze)

# FMT

include(FetchContent)
FetchContent_Declare(fmt GIT_REPOSITORY https://github.com/fmtlib/fmt.git GIT_TAG 12.2.1)
FetchContent_MakeAvailable(fmt)

# VkBootstrap
FetchContent_Declare(fetch_vk_bootstrap GIT_REPOSITORY https://github.com/charles-lunarg/vk-bootstrap GIT_TAG v1.4.372)
FetchContent_MakeAvailable(fetch_vk_bootstrap)

target_link_libraries(vulkan_test PRIVATE SDL3::SDL3 Vulkan::Vulkan fmt::fmt-module vk-bootstrap::vk-bootstrap) # OpenGL::GL glaze::glaze)

# Compiler options : for C++, CMake will add -g/-O*/-DNDEBUG etc based on CMAKE_BUILD_TYPE.
set_property(SOURCE ${CPP_SOURCES} ${MODULE_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra -Wunreachable-code
  -Wpedantic -Wconversion -Wshadow -Werror=return-type)

# The C code is always optimized, asserts disabled
#set_property(SOURCE ${C_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -Wall -O3 -DNDEBUG)

#### DOCS ####

option(BUILD_DOCS "Build API documentation" OFF)

if(BUILD_DOCS)
  find_package(Doxygen REQUIRED dot)
  
  set(DOXYGEN_PROJECT_NAME "vulkan_test")
  set(DOXYGEN_PROJECT_BRIEF "my vulkan test")
  set(DOXYGEN_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/docs")

  set(DOXYGEN_GENERATE_HTML YES)
  set(DOXYGEN_GENERATE_XML NO)
  set(DOXYGEN_GENERATE_LATEX NO)

  set(DOXYGEN_RECURSIVE YES)
  set(DOXYGEN_EXTRACT_ALL NO)
  set(DOXYGEN_EXTRACT_PRIVATE NO)
  set(DOXYGEN_EXTRACT_STATIC YES)

  set(DOXYGEN_USE_MDFILE_AS_MAINPAGE
    "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
  )

  set(DOXYGEN_HAVE_DOT YES)
  set(DOXYGEN_CLASS_DIAGRAMS YES)
  set(DOXYGEN_CALL_GRAPH YES)
  set(DOXYGEN_CALLER_GRAPH YES)

  set(DOXYGEN_EXTENSION_MAPPING "ixx=C++")
  
  doxygen_add_docs(
    docs
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
    COMMENT "Generate HTML API documentation"
  )
endif()




# target_sources(hamdbg
#     # SWHIP sources
#     PRIVATE ${CPP_SOURCES} ${IMGUI_SOURCES} ${IMGUI_DIR}/imgui_demo.cpp ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp ${HAMDBG_DIR}/src/main.cpp
#     PRIVATE FILE_SET cxx_modules TYPE CXX_MODULES FILES ${MODULE_SOURCES} ${HAMDBG_MODULES}
#   )

# target_compile_options(hamdbg PRIVATE -freflection) #
 
