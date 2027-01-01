include ( ../../../../settings.pro )
include ( ../../../../test.pro )

QT += xml sql network testlib widgets
using_opengl: QT += opengl

TEMPLATE = app
TARGET = test_frequencies
INCLUDEPATH += ../../..

# Directly add objects w/non-exported functions
LIBS += ../../$(OBJECTS_DIR)dsmccbiop.o
LIBS += ../../$(OBJECTS_DIR)dsmcccache.o
LIBS += ../../$(OBJECTS_DIR)dsmcc.o
LIBS += ../../$(OBJECTS_DIR)dsmccobjcarousel.o

# Add all the necessary libraries
LIBS += -L../../../libmythbase -lmythbase-$$LIBVERSION
LIBS += -L../../../libmythui -lmythui-$$LIBVERSION
LIBS += -L../../../libmythupnp -lmythupnp-$$LIBVERSION
LIBS += -L../../../../external/FFmpeg/libavcodec -lmythavcodec-$$LIBVERSION
LIBS += -L../../../../external/FFmpeg/libswscale -lmythswscale-$$LIBVERSION
LIBS += -L../../../../external/FFmpeg/libavformat -lmythavformat-$$LIBVERSION
LIBS += -L../../../../external/FFmpeg/libavutil -lmythavutil-$$LIBVERSION
LIBS += -L../../../../external/FFmpeg/libswresample -lmythswresample-$$LIBVERSION
LIBS += -L../../../../external/FFmpeg/libavfilter -lmythavfilter-$$LIBVERSION
LIBS += -L../../../libmythavplusplus -lmythavplusplus-$$LIBVERSION
using_mheg:LIBS += -L../../../libmythfreemheg -lmythfreemheg-$$LIBVERSION
LIBS += -L../.. -lmythtv-$$LIBVERSION
LIBS += -L../../../../external/libmythdvdnav
LIBS += -lmythdvdnav-$$LIBVERSION
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../../external/libmythdvdnav

QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../../external/FFmpeg/libavutil
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../../external/FFmpeg/libswscale
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../../external/FFmpeg/libavformat
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../../external/FFmpeg/libavcodec
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../../external/FFmpeg/libavfilter
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../../external/FFmpeg/libswresample
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../libmythavplusplus
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../libmythbase
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../libmythui
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../libmythupnp
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../libmythavplusplus
QMAKE_LFLAGS += -Wl,$$_RPATH_$(PWD)/../../../libmythfreemheg

# Input
HEADERS += test_frequencies.h
SOURCES += test_frequencies.cpp

QMAKE_CLEAN += $(TARGET)
QMAKE_CLEAN += ; ( cd $(OBJECTS_DIR) && rm -f *.gcov *.gcda *.gcno )

LIBS += $$EXTRA_LIBS $$LATE_LIBS

# Fix runtime linking
linux:QMAKE_LFLAGS += -Wl,--disable-new-dtags
