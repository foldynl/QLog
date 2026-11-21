# zlib 1.4 renamed the MSVC import library to libz.lib.
contains(QMAKE_COMPILER, msvc):!isEmpty(ZLIBLIBPATH):!exists("$$ZLIBLIBPATH/zlib.lib"):exists("$$ZLIBLIBPATH/libz.lib") {
    LIBS += -llibz
} else {
    LIBS += -lzlib
}
