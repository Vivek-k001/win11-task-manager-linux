QT += core gui widgets

CONFIG += c++17 release warn_on
TARGET = win11-task-manager
TEMPLATE = app

INCLUDEPATH += $$PWD/src

SOURCES += \
    src/device_info.cpp \
    src/device_info_page.cpp \
    src/device_widgets.cpp \
    src/main.cpp \
    src/main_window.cpp \
    src/monitor_worker.cpp \
    src/perf_chart.cpp \
    src/process_models.cpp \
    src/system_monitor.cpp

HEADERS += \
    src/device_info.h \
    src/device_info_page.h \
    src/device_widgets.h \
    src/main_window.h \
    src/monitor_worker.h \
    src/perf_chart.h \
    src/process_models.h \
    src/system_monitor.h

RESOURCES += \
    resources.qrc

isEmpty(PREFIX): PREFIX = /usr

target.path = $$PREFIX/bin

desktop.files = $$PWD/packaging/win11-task-manager.desktop
desktop.path = $$PREFIX/share/applications

svg_icon.files = $$PWD/assets/win11-task-manager.svg
svg_icon.path = $$PREFIX/share/icons/hicolor/scalable/apps

icon16.files = $$PWD/assets/icons/hicolor/16x16/apps/win11-task-manager.png
icon16.path = $$PREFIX/share/icons/hicolor/16x16/apps

icon32.files = $$PWD/assets/icons/hicolor/32x32/apps/win11-task-manager.png
icon32.path = $$PREFIX/share/icons/hicolor/32x32/apps

icon48.files = $$PWD/assets/icons/hicolor/48x48/apps/win11-task-manager.png
icon48.path = $$PREFIX/share/icons/hicolor/48x48/apps

icon64.files = $$PWD/assets/icons/hicolor/64x64/apps/win11-task-manager.png
icon64.path = $$PREFIX/share/icons/hicolor/64x64/apps

icon128.files = $$PWD/assets/icons/hicolor/128x128/apps/win11-task-manager.png
icon128.path = $$PREFIX/share/icons/hicolor/128x128/apps

icon256.files = $$PWD/assets/icons/hicolor/256x256/apps/win11-task-manager.png
icon256.path = $$PREFIX/share/icons/hicolor/256x256/apps

INSTALLS += target desktop svg_icon icon16 icon32 icon48 icon64 icon128 icon256
