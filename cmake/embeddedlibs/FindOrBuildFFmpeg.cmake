#
# Copyright (C) 2022-2023 David Hampton
#
# See the file LICENSE_FSF for licensing information.
#

function(find_or_build_ffmpeg)
  if(LIBS_USE_INSTALLED)
    pkg_check_modules(LIBAVCODEC libmythavcodec-${PROJECT_VERSION_MAJOR} QUIET IMPORTED_TARGET)
    if(TARGET PkgConfig::LIBAVCODEC)
      message(STATUS "Found FFmpeg in ${LIBAVCODEC_LIBDIR}")
      set(ProjectDepends
          ${ProjectDepends} PkgConfig::LIBAVCODEC
          PARENT_SCOPE)
      return()
    endif()
  endif()

  if(ENABLE_STRICT_BUILD_ORDER)
    get_property(
      after_libs
      TARGET embedded_libs
      PROPERTY MANUALLY_ADDED_DEPENDENCIES)
  endif()

  if(MYTH_STAGING_PREFIX)
    set(FFMPEG_INSTALL_PREFIX ${MYTH_STAGING_PREFIX})
  elseif(LIBS_INSTALL_FFMPEG)
    set(FFMPEG_INSTALL_PREFIX ${LIBS_INSTALL_PREFIX})
  else()
    set(FFMPEG_INSTALL_PREFIX ${CMAKE_INSTALL_PREFIX})
  endif()

  #
  # Always build our version of FFmpeg
  #
  list(
    PREPEND
    FF_ARGS
    --prefix=${FFMPEG_INSTALL_PREFIX}
    --libdir=${FFMPEG_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}
    --arch=${CMAKE_SYSTEM_PROCESSOR}
    --cpu=generic
    --disable-demuxer=mpegtsraw
    --disable-doc
    --disable-ffplay
    --disable-htmlpages
    --disable-indev=dshow
    --disable-manpages
    --disable-podpages
    --disable-txtpages
    --enable-gpl
    --enable-pic
    --disable-stripping
    --disable-static
    --enable-shared
    --build-suffix=-${PROJECT_VERSION_MAJOR}
    )

  if(NOT LIBS_INSTALL_PREFIX STREQUAL CMAKE_INSTALL_PREFIX)
    list(APPEND FF_ARGS --extra-cflags=-I${LIBS_INSTALL_PREFIX}/include
         --extra-ldflags=-L${LIBS_INSTALL_PREFIX}/lib
         --extra-ldflags=-L${LIBS_INSTALL_PREFIX}/lib64)
  endif()

  if(ANDROID)
    list(APPEND FF_ARGS --enable-mediacodec --enable-jni)
  endif()
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "ppc|powerpc")
    list(APPEND FF_ARGS $<IF:$<BOOL:${ENABLE_ALTIVEC}>,--enable-altivec,--disable-altivec>)
  endif()

  #
  # Do the lame libraries already exist, or will they exist by the time FFmpeg
  # is compiled?
  #
  if(TARGET Lame::Lame)
    # Already exists.
    list(APPEND FF_ARGS --enable-libmp3lame)
  elseif(TARGET lame)
    # Will be built by the time the FFmpeg project is built.
    list(APPEND FF_ARGS --enable-libmp3lame)
  else()
    list(APPEND FF_ARGS --disable-libmp3lame)
  endif()

  # ALSA only on linux systems
  if(NOT TARGET ALSA::ALSA)
    list(APPEND FF_ARGS --disable-alsa)
  endif()

  # Special handling for Vulkan. On Debian 12 and Ubuntu 24.04 systems
  # the cmake test and the FFmpeg test for whether or not Vulkan is
  # installed give different results.  The problem appears to be a
  # missing stdbit.h file in libc6-dev on those systems causing the
  # FFmpeg test to fail.  (Perhaps this is a change in the FFmpeg test
  # in the latest version?)  If this code tries to force FFmpeg Vulkan
  # support based on the cmake test, the compile will fail.  If this
  # code allows FFmpeg to determine for itself whether Vulkan is
  # present the compile will succeed.  Instead of explicitly forcing
  # Vulkan on/off like before, only force it off when requested.
  # Otherwise allow FFmpeg to do its own thing.
  if(NOT ENABLE_VULKAN OR NOT TARGET:Vulkan::Vulkan)
    list(APPEND FF_ARGS --disable-vulkan)
  endif()

  # cuda_llvm needs a clang built with the NVPTX backend; several of
  # the *BSD systems lack it.
  find_program(CLANG_EXECUTABLE clang)
  set(_clang_targets "")
  if(CLANG_EXECUTABLE)
    execute_process(
      COMMAND "${CLANG_EXECUTABLE}" --print-targets
      OUTPUT_VARIABLE _clang_targets
      ERROR_QUIET)
  endif()
  if(_clang_targets MATCHES "nvptx64")
    list(APPEND FF_ARGS --enable-cuda-llvm "--nvcc=${CLANG_EXECUTABLE}")
  else()
    list(APPEND FF_ARGS --disable-cuda-llvm)
  endif()

  #
  # Handle platform args for a native system.
  #
  if(NOT CMAKE_CROSSCOMPILING)
    string(TOLOWER ${CMAKE_SYSTEM_NAME} CMAKE_SYSTEM_NAME_LC)
    list(
      PREPEND
      FF_PLATFORM_ARGS
      "--sysinclude=/usr/include"
      "--target_os=${CMAKE_SYSTEM_NAME_LC}"
      "--disable-cross-compile"
      "--cc=${CMAKE_C_COMPILER}"
      "--cxx=${CMAKE_CXX_COMPILER}")
  endif()

  #
  # Handle extra arguments passed from the user on the command line. Converting
  # the user's string to a list allows the ExternalProject_Add command below to
  # properly pass multiple arguments to FFmpeg's configure (instead of passing
  # them all as a single argument).
  #
  if(FF_USER_OPTS)
    string(REPLACE " " ";" FF_USER_OPTS ${FF_USER_OPTS})
  endif()

  #
  # Create the project to build FFmpeg
  #
  ExternalProject_Add(
    FFmpeg
    SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/mythtv/external/FFmpeg
    DOWNLOAD_COMMAND
      ${CMAKE_COMMAND} -E echo "Using FFmpeg sources in <SOURCE_DIR>"
    CONFIGURE_COMMAND
      ${CMAKE_COMMAND} -E env ${_PROGS} PKG_CONFIG_PATH=${PKG_CONFIG_PATH_STR}
      ${CMAKE_CURRENT_SOURCE_DIR}/mythtv/external/FFmpeg/configure ${FF_ARGS}
      "${FF_PLATFORM_ARGS}"
      $<IF:$<BOOL:${SYSTEM_LIBBLURAY_FOUND}>,--enable-libbluray,--disable-libbluray>
      $<IF:$<TARGET_EXISTS:Fontconfig::Fontconfig::LIBXVID>,--enable-libfontconfig,--disable-libfontconfig>
      $<IF:$<TARGET_EXISTS:LibX264::LibX264>,--enable-libx264,--disable-libx264>
      $<IF:$<TARGET_EXISTS:LibX265::LibX265>,--enable-libx265,--disable-libx265>
      $<IF:$<TARGET_EXISTS:PkgConfig::LibXml2>,--enable-libxml2,--disable-libxml2>
      $<IF:$<TARGET_EXISTS:LibXvid::LIBVPX>,--enable-libvpx,--disable-libvpx>
      $<IF:$<TARGET_EXISTS:PkgConfig::DRM>,--enable-libdrm,--disable-libdrm>
      $<IF:$<TARGET_EXISTS:PkgConfig::DXVA2>,--enable-dxva2,--disable-dxva2>
      $<IF:$<TARGET_EXISTS:PkgConfig::FT2>,--enable-libfreetype,--disable-libfreetype>
      $<IF:$<TARGET_EXISTS:PkgConfig::GNUTLS>,--enable-gnutls,--disable-gnutls>
      $<IF:$<TARGET_EXISTS:PkgConfig::LIBAOM>,--enable-libaom,--disable-libaom>
      $<IF:$<TARGET_EXISTS:PkgConfig::LIBASS>,--enable-libass,--disable-libass>
      $<IF:$<TARGET_EXISTS:PkgConfig::LIBDAV1D>,--enable-libdav1d,--disable-libdav1d>
      $<IF:$<TARGET_EXISTS:PkgConfig::LIBIEC61883>,--enable-libiec61883,--disable-libiec61883>
      $<IF:$<TARGET_EXISTS:PkgConfig::LIBXVID>,--enable-libxvid,--disable-libxvid>
      $<IF:$<TARGET_EXISTS:PkgConfig::VAAPI>,--enable-vaapi,--disable-vaapi>
      $<IF:$<TARGET_EXISTS:PkgConfig::VDPAU>,--enable-vdpau,--disable-vdpau>
    # $<IF:$<TARGET_EXISTS:PkgConfig::SDL2>,--enable-sdl2,--disable-sdl2>
      ${FF_USER_OPTS}
    BUILD_COMMAND ${MAKE_EXECUTABLE} ${MAKE_JFLAG}
    BUILD_ALWAYS ${LIBS_ALWAYS_REBUILD}
    INSTALL_COMMAND ${MAKE_EXECUTABLE} install
    USES_TERMINAL_CONFIGURE TRUE
    USES_TERMINAL_BUILD TRUE
    DEPENDS lame external_libs ${after_libs})

  add_dependencies(embedded_libs FFmpeg)
  if(LIBS_INSTALL_FFMPEG)
    set_target_properties(embedded_libs PROPERTIES REQUIRES_RW TRUE)
  endif()

  message(STATUS "Will build FFmpeg (embedded) with --build-suffix=-${PROJECT_VERSION_MAJOR}")

  ExternalProject_Add_Step(
    FFmpeg install_pkgconfig_files
    DEPENDEES install
    WORKING_DIRECTORY <BINARY_DIR>
    COMMAND ${MAKE_EXECUTABLE} install-pkgconfig)

endfunction()

find_or_build_ffmpeg()
