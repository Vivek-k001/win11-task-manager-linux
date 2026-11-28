QT += core gui widgets testlib

CONFIG += c++17 warn_on console
CONFIG -= app_bundle
TARGET = win11-task-manager-tests
TEMPLATE = app

INCLUDEPATH += $$PWD/../src

SOURCES += \
    test_app.cpp \
    ../src/device_info.cpp \
    ../src/device_info_page.cpp \
    ../src/device_widgets.cpp \
    ../src/main_window.cpp \
    ../src/monitor_worker.cpp \
    ../src/perf_chart.cpp \
    ../src/process_models.cpp \
    ../src/system_monitor.cpp

HEADERS += \
    ../src/device_info.h \
    ../src/device_info_page.h \
    ../src/device_widgets.h \
    ../src/main_window.h \
    ../src/monitor_worker.h \
    ../src/perf_chart.h \
    ../src/process_models.h \
    ../src/system_monitor.h

RESOURCES += \
    ../resources.qrc
