# field, a tower defense, an application for WeaverOS (README.md says how it is built and put in).
#
#   python weaveros.py make <this folder>      in the folder of WeaverOS: field.zip, for its box
#
# or by hand, native, with its tests:
#
#   cmake -S . -B build -DWEAVEROS_DIR=<the source of WeaverOS>
#   cmake --build build --config Release --parallel
#   ctest --test-dir build -C Release -L field --output-on-failure
cmake_minimum_required(VERSION 3.28...4.2) # what Ubuntu 24.04 has; on Windows WeaverOS wants 4.2, and says so
project(field VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(WEAVEROS_DIR "" CACHE PATH "The source of WeaverOS: this is built for the session of that version")
if(NOT WEAVEROS_DIR)
  set(WEAVEROS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../WeaverOS") # not kept, so that it is looked for again
endif()
if(NOT EXISTS "${WEAVEROS_DIR}/cmake/chain.cmake")
  message(FATAL_ERROR "There is no WeaverOS at ${WEAVEROS_DIR}, or an older one. Put its source there, or say where it is: -DWEAVEROS_DIR=<folder>")
endif()
add_subdirectory("${WEAVEROS_DIR}" weaveros EXCLUDE_FROM_ALL)
weaveros_stands_on() # zengine-parts, as stands-on.json says

# The view as text in a header too, for a field that does not find its assets.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/field.view")
file(READ assets/field.view view)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/made/field_view.hpp" @ONLY
  CONTENT "#pragma once\ninline constexpr const char* field_view = R\"view(@view@)view\";\n")
add_library(field-view INTERFACE)
target_include_directories(field-view INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/made")

living_add_piece(field field.cpp aim.cpp
  PARTS living-waves living-tree living-view field-view
  ABOUT "The Field, a tower defense: recruits that you hire, send and grow hold a keep against waves of foes, on five maps against six kinds of enemy, with research between the runs."
  SOURCE "https://github.com/Krealsion/field")

option(FIELD_TESTS "The field's tests" ${PROJECT_IS_TOP_LEVEL})
if(FIELD_TESTS)
  enable_testing()
  zen_add_test(test-field tests/test_field.cpp aim.cpp)
  target_link_libraries(test-field PRIVATE living-waves living-tree living-view field-view)
  target_compile_definitions(test-field PRIVATE FIELD_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/assets")
  add_executable(test-aim tests/test_aim.cpp aim.cpp)
  target_include_directories(test-aim PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  zen_detail_same_runtime(test-aim)
  add_test(NAME test-aim COMMAND test-aim)
  set_property(TEST test-field test-aim PROPERTY LABELS field)
endif()
