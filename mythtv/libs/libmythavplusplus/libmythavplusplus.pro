# SPDX-License-Identifier: Unlicense
# Created by Scott Theisen, 2026
include(../../settings.pro)

TEMPLATE = lib
CONFIG += thread dll
#QT +=

TARGET = mythavplusplus-$$LIBVERSION
target.path = $${LIBDIR}
include(../libs-targetfix.pro)
INSTALLS = target
DEFINES += AVPP_API

INCLUDEPATH += .. ../../external/FFmpeg

LIBS += -L../libmythbase -lmythbase-$${LIBVERSION}
LIBS += -L../../external/FFmpeg/libswresample -lmythswresample-$${LIBVERSION}
LIBS += -L../../external/FFmpeg/libavutil -lmythavutil-$${LIBVERSION}
LIBS += -L../../external/FFmpeg/libavcodec -lmythavcodec-$${LIBVERSION}
LIBS += -L../../external/FFmpeg/libavformat -lmythavformat-$${LIBVERSION}
LIBS += -L../../external/FFmpeg/libswscale -lmythswscale-$${LIBVERSION}
LIBS += -L../../external/FFmpeg/libavfilter -lmythavfilter-$${LIBVERSION}

#LIBS += $$EXTRA_LIBS $$LATE_LIBS

test_clean.commands = -cd test/ && $(MAKE) -f Makefile clean
clean.depends = test_clean
QMAKE_EXTRA_TARGETS += test_clean clean
test_distclean.commands = -cd test/ && $(MAKE) -f Makefile distclean
distclean.depends = test_distclean
QMAKE_EXTRA_TARGETS += test_distclean distclean

HEADERS_TO_INSTALL = libavplusplusexport.h
HEADERS_TO_INSTALL += bitreader.h
HEADERS_TO_INSTALL += bufferref.h
HEADERS_TO_INSTALL += bytereader.h
HEADERS_TO_INSTALL += demuxer.h
HEADERS_TO_INSTALL += error.h
HEADERS_TO_INSTALL += input.h
HEADERS_TO_INSTALL += packet.h
HEADERS_TO_INSTALL += rational.h

HEADERS += HEADERS_TO_INSTALL

SOURCES += bufferref.cpp
SOURCES += bytereader.cpp
SOURCES += demuxer.cpp
SOURCES += input.cpp
SOURCES += packet.cpp

inc.path = $${PREFIX}/include/mythtv/libmythavplusplus/
inc.files = HEADERS_TO_INSTALL
INSTALLS += inc
