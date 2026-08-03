QT       += core gui widgets

# Navegador web integrado
QT       += webenginewidgets

CONFIG += c++17

TARGET = asistente_terminal
TEMPLATE = app

SOURCES += \
    main.cpp \
    mainwindow.cpp

HEADERS += \
    mainwindow.h

# Enlace con librerías POSIX para PTY
LIBS += -lutil

# Opcional: si tienes QTermWidget instalado, descomenta:
# CONFIG += link_pkgconfig
# PKGCONFIG += qtermwidget5

# Instalación
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
