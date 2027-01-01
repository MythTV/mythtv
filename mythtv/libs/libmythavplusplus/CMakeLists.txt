# SPDX-License-Identifier: Unlicense
# Created by Scott Theisen, 2026

if(BUILD_TESTING)
  add_subdirectory(test)
endif()

set(HEADERS_TO_INSTALL
  libavplusplusexport.h
  bitreader.h
  bufferref.h
  bytereader.h
  demuxer.h
  error.h
  input.h
  packet.h
  rational.h
  )

add_library(
  mythavplusplus
  ${HEADERS_TO_INSTALL}
  bufferref.cpp
  bytereader.cpp
  demuxer.cpp
  input.cpp
  packet.cpp
  )

target_compile_definitions(mythavplusplus PRIVATE AVPP_API)

target_include_directories(
  mythavplusplus
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/libs>
  INTERFACE $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/mythtv>)

target_link_libraries(
  mythavplusplus
  PUBLIC
  Qt${QT_VERSION_MAJOR}::Core
  PkgConfig::LIBAVCODEC
  PkgConfig::LIBAVFILTER
  PkgConfig::LIBAVFORMAT
  PkgConfig::LIBAVUTIL
  PkgConfig::LIBSWRESAMPLE
  PkgConfig::LIBSWSCALE
  mythbase
  )

install(TARGETS mythavplusplus LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})

install(FILES ${HEADERS_TO_INSTALL}
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mythtv/libmythavplusplus)
