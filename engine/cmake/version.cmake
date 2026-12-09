# Version shared by the plugin and the editor: the latest x.y.z git tag.
# Include before project(). Sets STREAMCANVAS_VERSION.
find_package(Git QUIET)
if(GIT_FOUND)
  execute_process(
    COMMAND ${GIT_EXECUTABLE} describe --tags --match "[0-9]*.[0-9]*.[0-9]*" --abbrev=0
    WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
    OUTPUT_VARIABLE STREAMCANVAS_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
  )
  string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" STREAMCANVAS_VERSION "${STREAMCANVAS_VERSION}")
endif()
if(NOT STREAMCANVAS_VERSION)
  set(STREAMCANVAS_VERSION "1.0.0")
endif()
message(STATUS "StreamCanvas version: ${STREAMCANVAS_VERSION}")
