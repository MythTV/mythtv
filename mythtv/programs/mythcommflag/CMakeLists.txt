if(BUILD_TESTING)
  add_subdirectory(test)
endif()

add_executable(
  mythcommflag
  AICommDetector.cpp
  AICommDetector.h
  HwScaledFrameReader.cpp
  HwScaledFrameReader.h
  Stage1Analyzer.cpp
  Stage1Analyzer.h
  Stage2Verifier.cpp
  Stage2Verifier.h
  BlankFrameDetector.cpp
  BlankFrameDetector.h
  BorderDetector.cpp
  BorderDetector.h
  CannyEdgeDetector.cpp
  CannyEdgeDetector.h
  ClassicCommDetector.cpp
  ClassicCommDetector.h
  ClassicLogoDetector.cpp
  ClassicLogoDetector.h
  ClassicSceneChangeDetector.cpp
  ClassicSceneChangeDetector.h
  CommDetector2.cpp
  CommDetector2.h
  CommDetectorBase.cpp
  CommDetectorBase.h
  CommDetectorFactory.cpp
  CommDetectorFactory.h
  CustomEventRelayer.h
  EdgeDetector.cpp
  EdgeDetector.h
  FrameAnalyzer.cpp
  FrameAnalyzer.h
  Histogram.cpp
  Histogram.h
  HistogramAnalyzer.cpp
  HistogramAnalyzer.h
  LogoDetectorBase.h
  mythcommflag.cpp
  mythcommflag_commandlineparser.cpp
  mythcommflag_commandlineparser.h
  pgm.cpp
  pgm.h
  PGMConverter.cpp
  PGMConverter.h
  PrePostRollFlagger.cpp
  PrePostRollFlagger.h
  quickselect.h
  SceneChangeDetector.cpp
  SceneChangeDetector.h
  SceneChangeDetectorBase.h
  SlotRelayer.h
  TemplateFinder.cpp
  TemplateFinder.h
  TemplateMatcher.cpp
  TemplateMatcher.h)

target_include_directories(mythcommflag PRIVATE .)

target_link_libraries(
  mythcommflag
  PUBLIC PkgConfig::LIBAVCODEC
         PkgConfig::LIBAVFORMAT
         PkgConfig::LIBAVFILTER
         PkgConfig::LIBAVUTIL
         PkgConfig::LIBSWSCALE
         Qt${QT_VERSION_MAJOR}::Network
         Qt${QT_VERSION_MAJOR}::Gui
         myth
         mythtv
         mythbase)

if(OPENVINO_LINKS_OK AND TARGET PkgConfig::OPENVINO)
  target_link_libraries(mythcommflag PRIVATE PkgConfig::OPENVINO)
endif()

if(ONNXRUNTIME_LINKS_OK AND TARGET PkgConfig::ONNXRUNTIME)
  target_link_libraries(mythcommflag PRIVATE PkgConfig::ONNXRUNTIME)
elseif(ONNXRUNTIME_INCLUDE_DIR AND ONNXRUNTIME_LIBRARY)
  target_include_directories(mythcommflag PRIVATE ${ONNXRUNTIME_INCLUDE_DIR})
  target_link_libraries(mythcommflag PRIVATE ${ONNXRUNTIME_LIBRARY})
endif()

install(TARGETS mythcommflag RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(AI_COMMFLAG_RUNTIMES)
  install(PROGRAMS scripts/export_transnetv2.py scripts/inspect_aicommflag.py
                   scripts/aicommflag-test.py
          DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES Example/OllamaPrompt.ini Example/OllamaPrompt-YTTV.ini
          DESTINATION ${CMAKE_INSTALL_DATADIR}/mythtv/commflag/example)
  install(PROGRAMS Example/ai-commflag-1.sh Example/ai-commflag-2.sh
          DESTINATION ${CMAKE_INSTALL_DATADIR}/mythtv/commflag/example)
endif()
