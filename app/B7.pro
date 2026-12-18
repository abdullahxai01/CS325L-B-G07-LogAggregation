QT += widgets concurrent
CONFIG += c++17
TARGET = dashboard
SOURCES += main.cpp dashboard.cpp pipeline.cpp graphs.cpp ../common/ipc.cpp ../common/signals.cpp
HEADERS += dashboard.h
qtHaveModule(svg) {
    QT += svg
    DEFINES += B7_QTSVG
} else {
    LIBS += -l:librsvg-2.so.2 -l:libcairo.so.2 -l:libgobject-2.0.so.0
}
