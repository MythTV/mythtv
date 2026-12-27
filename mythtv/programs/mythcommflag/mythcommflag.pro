include (../../settings.pro)
include (../../version.pro)
include ( ../programs-libs.pro )

QT += widgets

TEMPLATE = app
CONFIG += thread
target.path = $${PREFIX}/bin
INSTALLS = target

QMAKE_CLEAN += $(TARGET)

# Input
HEADERS += CommDetectorFactory.h CommDetectorBase.h
HEADERS += ClassicLogoDetector.h
HEADERS += ClassicSceneChangeDetector.h
HEADERS += ClassicCommDetector.h
HEADERS += Histogram.h
HEADERS += quickselect.h
HEADERS += CommDetector2.h
HEADERS += pgm.h
HEADERS += EdgeDetector.h CannyEdgeDetector.h
HEADERS += PGMConverter.h BorderDetector.h
HEADERS += FrameAnalyzer.h
HEADERS += TemplateFinder.h TemplateMatcher.h
HEADERS += HistogramAnalyzer.h
HEADERS += BlankFrameDetector.h
HEADERS += SceneChangeDetector.h
HEADERS += PrePostRollFlagger.h

HEADERS += LogoDetectorBase.h SceneChangeDetectorBase.h
HEADERS += SlotRelayer.h CustomEventRelayer.h
HEADERS += mythcommflag_commandlineparser.h

SOURCES += CommDetectorFactory.cpp CommDetectorBase.cpp
SOURCES += ClassicLogoDetector.cpp
SOURCES += ClassicSceneChangeDetector.cpp
SOURCES += ClassicCommDetector.cpp
SOURCES += Histogram.cpp
SOURCES += CommDetector2.cpp
SOURCES += pgm.cpp
SOURCES += EdgeDetector.cpp CannyEdgeDetector.cpp
SOURCES += PGMConverter.cpp BorderDetector.cpp
SOURCES += FrameAnalyzer.cpp
SOURCES += TemplateFinder.cpp TemplateMatcher.cpp
SOURCES += HistogramAnalyzer.cpp
SOURCES += BlankFrameDetector.cpp
SOURCES += SceneChangeDetector.cpp
SOURCES += PrePostRollFlagger.cpp

SOURCES += mythcommflag.cpp mythcommflag_commandlineparser.cpp

QT += xml sql network gui

HEADERS += AICommDetector.h HwScaledFrameReader.h
HEADERS += Stage1Analyzer.h Stage2Verifier.h
SOURCES += AICommDetector.cpp HwScaledFrameReader.cpp
SOURCES += Stage1Analyzer.cpp Stage2Verifier.cpp

CONFIG += link_pkgconfig
aiscripts.path = $${PREFIX}/bin
aiscripts.files = scripts/export_transnetv2.py
aiscripts.files += scripts/inspect_aicommflag.py
aiscripts.files += scripts/aicommflag-test.py
aiscripts.CONFIG += executable no_strip
aiexamples.path = $${PREFIX}/share/mythtv/commflag/example
aiexamples.files = Example/OllamaPrompt.ini Example/OllamaPrompt-YTTV.ini
aiexamples_exec.path = $${PREFIX}/share/mythtv/commflag/example
aiexamples_exec.files = Example/ai-commflag-1.sh Example/ai-commflag-2.sh
aiexamples_exec.CONFIG += executable no_strip
using_openvino {
    DEFINES += USING_OPENVINO
    PKGCONFIG += openvino
    INSTALLS *= aiscripts aiexamples aiexamples_exec
}
using_libonnxruntime {
    DEFINES += USING_ONNXRUNTIME
    PKGCONFIG += libonnxruntime
    INSTALLS *= aiscripts aiexamples aiexamples_exec
}
