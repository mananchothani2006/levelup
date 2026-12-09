QT += core gui quick quickcontrols2 svg testlib dbus sql network multimedia
CONFIG += c++17 testcase
TARGET = levelup_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/theme.h ../src/translator.h
SOURCES += levelup_tests.cpp ../src/backend.cpp ../src/backend_db.cpp ../src/backend_dhyana.cpp ../src/backend_audio.cpp ../src/backend_progression.cpp ../src/backend_playbook.cpp ../src/theme.cpp ../src/translator.cpp
RESOURCES += ../src/resources.qrc

