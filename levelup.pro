QT += core gui qml quick quickcontrols2 svg dbus sql network multimedia

CONFIG += c++17 release
TARGET = levelup
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/backend_db.cpp \
    src/backend_dhyana.cpp \
    src/backend_audio.cpp \
    src/backend_progression.cpp \
    src/backend_playbook.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
