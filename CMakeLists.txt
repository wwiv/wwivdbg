cmake_minimum_required(VERSION 3.15)

# Dependencies come from vcpkg (see vcpkg.json). This defaults to the vcpkg
# submodule, but you can pass -DCMAKE_TOOLCHAIN_FILE=... to use a different
# vcpkg install. The first configure builds all of the dependencies, so expect
# it to take a while.
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  # Fail early with a useful message instead of a confusing error later on.
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vcpkg/scripts/buildsystems/vcpkg.cmake")
    message(FATAL_ERROR
      "The vcpkg git submodule has not been checked out.\n"
      "Run this from the top of the source tree and then configure again:\n"
      "    git submodule update --init")
  endif()
  set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/vcpkg/scripts/buildsystems/vcpkg.cmake"
    CACHE FILEPATH "Vcpkg toolchain file")
endif()

project(wwivdbg CXX)

find_package(fmt CONFIG REQUIRED)
find_package(tvision CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(httplib CONFIG REQUIRED)

# Warnings used for all of our own targets.
add_library(wwivdbg_warnings INTERFACE)
if(MSVC)
  target_compile_options(wwivdbg_warnings INTERFACE /W4)
else()
  target_compile_options(wwivdbg_warnings INTERFACE -Wall -Wextra)
endif()

add_library(tvcommon
  "src/tvcommon/srcview.cpp"
  "src/tvcommon/form.cpp"
  "src/tvcommon/inputline.cpp"
  "src/tvcommon/listwindow.cpp"
)
target_compile_features(tvcommon PUBLIC cxx_std_20)
set_target_properties(tvcommon PROPERTIES CXX_EXTENSIONS OFF)
# Note: don't add src/ as an include directory. src/strings.h would then
# shadow the system <strings.h>. Sources in src/ include "tvcommon/foo.h"
# relative to themselves.
# The tvcommon headers include tvision and fmt, so they are PUBLIC.
target_link_libraries(tvcommon
  PUBLIC fmt::fmt tvision::tvision
  PRIVATE wwivdbg_warnings
)

add_executable(wwivdbg
  "src/breakpoints.cpp"
  "src/editor.cpp"
  "src/menu.cpp"
  "src/poller.cpp"
  "src/protocol.cpp"
  "src/source.cpp"
  "src/stack.cpp"
  "src/strings.cpp"
  "src/utils.cpp"
  "src/vars.cpp"
  "src/wwivdbg.cpp")
target_compile_features(wwivdbg PRIVATE cxx_std_20)
set_target_properties(wwivdbg PROPERTIES CXX_EXTENSIONS OFF)

target_link_libraries(wwivdbg PRIVATE
  fmt::fmt
  httplib::httplib
  nlohmann_json::nlohmann_json
  tvision::tvision
  tvcommon
  wwivdbg_warnings
)

option(WWIVDBG_INSTALL "Create install packages for both zip files and binaries." ON)

############################################################################### 
#
# Build variables to come from Jenkins, environment, etc.

set(WWIVDBG_RELEASE "1.0.0" CACHE STRING "WWIVdbg Release Major Version to 3 digits")
set(WWIVDBG_BUILD_NUMBER "development" CACHE STRING "WWIVdbg Build Number")
set(WWIVDBG_FULL_RELEASE "${WWIVDBG_RELEASE}.${WWIVDBG_BUILD_NUMBER}" CACHE INTERNAL "WWIVdbg Release Version, 4 digits with build number as 4th")
set(WWIVDBG_ARCH "${CMAKE_SYSTEM_PROCESSOR}" CACHE STRING "Target architecture, e.g. x86, arm64, x86_64")
set(WWIVDBG_DISTRO "unknown" CACHE STRING "WWIVdbg OS Distribution e.g. (win-x86 | linux-debian10) ")
set(CPACK_PACKAGE_FILE_NAME "wwivdbg-${WWIVDBG_DISTRO}-${WWIVDBG_FULL_RELEASE}")

set(WWIVDBG_INSTALL_SRC "${CMAKE_SOURCE_DIR}/install" CACHE STRING "By default this is: ${CMAKE_SOURCE_DIR}/install")

# Packaging support
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
set(CPACK_PACKAGE_NAME "WWIVdbg")
set(CPACK_PACKAGE_VENDOR "WWIV Software Services")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "WWIVbasic Debugger, for use with WWIV Bulletin Board System v5.9 or later.")

string(REPLACE "." ";" VERSION_LIST ${WWIVDBG_RELEASE})
list(GET VERSION_LIST 0 CPACK_PACKAGE_VERSION_MAJOR)
list(GET VERSION_LIST 1 CPACK_PACKAGE_VERSION_MINOR)
list(GET VERSION_LIST 2 CPACK_PACKAGE_VERSION_PATCH)

message(STATUS "Set CPACK_PACKAGE_FILE_NAME: ${CPACK_PACKAGE_FILE_NAME}")
message(STATUS "Set CPACK_PACKAGE_VERSION: ${CPACK_PACKAGE_VERSION_MAJOR}.${CPACK_PACKAGE_VERSION_MINOR}.${CPACK_PACKAGE_VERSION_PATCH}")

set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_RESOURCE_FILE_README "${CMAKE_SOURCE_DIR}/README.md")
set(CPACK_SOURCE_GENERATOR "TGZ;ZIP")

file(TO_NATIVE_PATH "C:/wwiv" C_WWIVDBG_PATH)
set(CPACK_NSIS_INSTALL_ROOT "${C_WWIVDBG_PATH}")

set(CPACK_NSIS_PACKAGE_NAME "WWIVdbg Debugger")
set(CPACK_NSIS_URL_INFO_ABOUT "http://www.wwivbbs.org")
set(CPACK_NSIS_CONTACT "http://docs.wwivbbs.org")

set(CPACK_PACKAGE_INSTALL_DIRECTORY "")
include(CPack)


message(STATUS "WWIVdbg Build Number: ${WWIVDBG_FULL_RELEASE}")

if (WWIVDBG_INSTALL)
  # Create build.nfo
  message(STATUS "Writing ${CMAKE_BINARY_DIR}/BUILD.NFO")
  file(
    WRITE "${CMAKE_BINARY_DIR}/build.nfo"
    "Build URL $ENV{BUILD_URL}\n"
    "Build Version: $ENV{BUILD_NUMBER}\n\n"
  )

  install(TARGETS wwivdbg DESTINATION .)

  file(GLOB DOCS_FILES "${WWIVDBG_INSTALL_SRC}/docs/*")
  foreach(file ${DOCS_FILES})
    INSTALL(FILES "${file}" DESTINATION .)
  endforeach()
endif (WWIVDBG_INSTALL)
