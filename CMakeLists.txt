# game's tower defense. From the repository's root it is a piece for the living session, `field`;
# on its own (cmake -S pieces/game -B <tree>) it is a zengine game in a player of its own.

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  cmake_minimum_required(VERSION 3.25)
  project(td LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 23)
  set(ZENGINE "${CMAKE_CURRENT_SOURCE_DIR}/../../engine" CACHE PATH "Where Zengine is")
  enable_testing()
  add_subdirectory("${ZENGINE}" zengine)
  zen_add_game(field field.cpp)
  set(field_library field-code)
else()
  living_add_piece(field field.cpp)
  set(field_library field)
endif()

# The core the field stands on, each with its own cases (ctest -C Release -R living-).
foreach(part grid waves aim tree view home)
  if(NOT TARGET living-${part})
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../core/${part}" core-${part})
  endif()
endforeach()
target_link_libraries(${field_library} PRIVATE living-grid living-waves living-aim living-tree living-view living-home)
# The field's view (views/field.view): what each session's own copy starts as.
target_compile_definitions(${field_library} PRIVATE LIVING_FIELD_VIEWS="${CMAKE_CURRENT_SOURCE_DIR}/views")
