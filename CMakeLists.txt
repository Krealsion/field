# field, a tower defense, an application for WeaverOS (README.md says how it is built and put in).
#
#   cmake -S . -B build -DWEAVEROS_DIR=<a clone of WeaverOS> -DPARTS_DIR=<a clone of the shared parts>
#   cmake --build build --config Release --target field --parallel
cmake_minimum_required(VERSION 4.2) # as WeaverOS wants it
project(field VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(WEAVEROS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../WeaverOS" CACHE PATH "A clone of WeaverOS: this is built for the session of that version")
if(NOT EXISTS "${WEAVEROS_DIR}/cmake/LivingPiece.cmake")
  message(FATAL_ERROR "There is no WeaverOS at ${WEAVEROS_DIR}. Clone it there, or say where it is: -DWEAVEROS_DIR=<folder>")
endif()
set(PARTS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../parts" CACHE PATH "A clone of the shared parts, the libraries this stands on")
if(NOT EXISTS "${PARTS_DIR}/view/view.hpp")
  message(FATAL_ERROR "There are no shared parts with a view at ${PARTS_DIR}. Clone them there, or say where they are: -DPARTS_DIR=<folder>")
endif()
add_subdirectory("${WEAVEROS_DIR}" weaveros EXCLUDE_FROM_ALL)
add_subdirectory("${PARTS_DIR}" parts EXCLUDE_FROM_ALL)

# The view as text in a header too, for a field that does not find its assets.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/field.view")
file(READ assets/field.view view)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/made/field_view.hpp" @ONLY
  CONTENT "#pragma once\ninline constexpr const char* field_view = R\"view(@view@)view\";\n")
add_library(field-view INTERFACE)
target_include_directories(field-view INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/made")

living_add_piece_with_parts(field field.cpp
  PARTS living-grid living-waves living-aim living-tree living-view field-view
  ABOUT "Version ${PROJECT_VERSION}. The field, a tower defense: recruits that you hire, send and grow hold a keep against waves of foes, on five maps against six kinds of enemy, with research between the runs."
  SOURCE "the Git repository field, which whoever gave you this .zip has; it has no public address yet.")

# Its tests, the field played without a window: ctest --test-dir build -C Release -L field --output-on-failure
option(FIELD_TESTS "The field's tests" ${PROJECT_IS_TOP_LEVEL})
if(FIELD_TESTS)
  enable_testing()
  zen_add_test(test-field tests/test_field.cpp)
  target_link_libraries(test-field PRIVATE living-grid living-waves living-aim living-tree living-view field-view)
  target_compile_definitions(test-field PRIVATE FIELD_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/assets")
  set_property(TEST test-field PROPERTY LABELS field)
endif()
