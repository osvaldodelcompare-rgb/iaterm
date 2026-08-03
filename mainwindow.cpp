#include "mainwindow.h"
#include <QDebug>
#include <QRegularExpression>

// ==================== TerminalWidget ====================

TerminalWidget::TerminalWidget(QWidget *parent)
    : QPlainTextEdit(parent)
    , masterFd(-1)
    , pid(-1)
    , notifier(nullptr)
    , escapeSequence(false)
    , currentRow(0)
    , currentCol(0)
{
    setupTerminal();

    // Colores ANSI estándar
    ansiColors[0]  = QColor("#000000"); // Negro
    ansiColors[1]  = QColor("#cd0000"); // Rojo
    ansiColors[2]  = QColor("#00cd00"); // Verde
    ansiColors[3]  = QColor("#cdcd00"); // Amarillo
    ansiColors[4]  = QColor("#0000ee"); // Azul
    ansiColors[5]  = QColor("#cd00cd"); // Magenta
    ansiColors[6]  = QColor("#00cdcd"); // Cyan
    ansiColors[7]  = QColor("#e5e5e5"); // Blanco
    ansiColors[8]  = QColor("#7f7f7f"); // Negro brillante
    ansiColors[9]  = QColor("#ff0000"); // Rojo brillante
    ansiColors[10] = QColor("#00ff00"); // Verde brillante
    ansiColors[11] = QColor("#ffff00"); // Amarillo brillante
    ansiColors[12] = QColor("#5c5cff"); // Azul brillante
    ansiColors[13] = QColor("#ff00ff"); // Magenta brillante
    ansiColors[14] = QColor("#00ffff"); // Cyan brillante
    ansiColors[15] = QColor("#ffffff"); // Blanco brillante

    setCursorWidth(8);
    setWordWrapMode(QTextOption::NoWrap);

    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSize(10);
    setFont(font);

    setStyleSheet("QPlainTextEdit { background-color: #1e1e1e; color: #d4d4d4; border: none; }");
}

TerminalWidget::~TerminalWidget()
{
    if (pid > 0) {
        kill(pid, SIGTERM);
        waitpid(pid, nullptr, 0);
    }
    if (masterFd >= 0) {
        close(masterFd);
    }
}

void TerminalWidget::setupTerminal()
{
    setReadOnly(true);
    setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    setContextMenuPolicy(Qt::CustomContextMenu);
}

void TerminalWidget::startShell(const QString &shell)
{
    if (pid > 0) return;

    masterFd = posix_openpt(O_RDWR | O_NOCTTY);
    if (masterFd < 0) {
        appendPlainText("Error: No se pudo abrir PTY\n");
        return;
    }

    if (grantpt(masterFd) < 0 || unlockpt(masterFd) < 0) {
        appendPlainText("Error: No se pudo configurar PTY\n");
        close(masterFd);
        masterFd = -1;
        return;
    }

    char *slaveName = ptsname(masterFd);
    if (!slaveName) {
        appendPlainText("Error: No se pudo obtener nombre del PTY\n");
        close(masterFd);
        masterFd = -1;
        return;
    }

    pid = fork();
    if (pid < 0) {
        appendPlainText("Error: fork() falló\n");
        close(masterFd);
        masterFd = -1;
        return;
    }

    if (pid == 0) {
        // Proceso hijo
        close(masterFd);

        setsid();

        int slaveFd = open(slaveName, O_RDWR);
        if (slaveFd < 0) {
            _exit(1);
        }

        // Configurar terminal
        struct termios tios;
        tcgetattr(slaveFd, &tios);
        cfmakeraw(&tios);
        tios.c_lflag |= ISIG;
        tcsetattr(slaveFd, TCSANOW, &tios);

        dup2(slaveFd, STDIN_FILENO);
        dup2(slaveFd, STDOUT_FILENO);
        dup2(slaveFd, STDERR_FILENO);

        if (slaveFd > STDERR_FILENO) {
            close(slaveFd);
        }

        // Variables de entorno útiles
        setenv("TERM", "xterm-256color", 1);
        setenv("COLORTERM", "truecolor", 1);

        execl(shell.toUtf8().constData(), shell.section('/', -1).toUtf8().constData(), "-l", nullptr);
        _exit(1);
    }

    // Proceso padre
    int flags = fcntl(masterFd, F_GETFL, 0);
    fcntl(masterFd, F_SETFL, flags | O_NONBLOCK);

    notifier = new QSocketNotifier(masterFd, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, &TerminalWidget::readPtyOutput);

    updateTermSize();

    appendPlainText("=== Terminal iniciada ===\n");
    appendPlainText("Puedes usar: su, sudo, root, etc.\n\n");
}

void TerminalWidget::updateTermSize()
{
    if (masterFd < 0) return;

    QFontMetrics fm(font());
    int cols = qMax(1, viewport()->width() / fm.horizontalAdvance(' '));
    int rows = qMax(1, viewport()->height() / fm.height());

    struct winsize ws;
    ws.ws_row = rows;
    ws.ws_col = cols;
    ws.ws_xpixel = viewport()->width();
    ws.ws_ypixel = viewport()->height();

    ioctl(masterFd, TIOCSWINSZ, &ws);
}

void TerminalWidget::readPtyOutput()
{
    if (masterFd < 0) return;

    char buffer[4096];
    ssize_t n;

    while ((n = read(masterFd, buffer, sizeof(buffer) - 1)) > 0) {
        buffer[n] = '\0';
        appendOutput(QByteArray(buffer, n));
    }

    if (n == 0 || (n < 0 && errno != EAGAIN)) {
        handleProcessExit();
    }
}

void TerminalWidget::appendOutput(const QByteArray &data)
{
    // Procesamiento básico de ANSI - mejora progresiva
    QString text = QString::fromUtf8(data);

    // Eliminar secuencias ANSI básicas para mostrar texto limpio
    // Nota: Esto es una simplificación. Una terminal completa requiere
    // un emulador de terminal completo (como VTE o QTermWidget).

    QRegularExpression ansiRe("\x1B\[[0-9;?]*[A-Za-z]");
    text.remove(ansiRe);

    // Eliminar otros códigos de control comunes
    text.remove(QChar('\r'));
    text.remove(QChar('\x07')); // BEL
    text.remove(QChar('\x0E')); // SO
    text.remove(QChar('\x0F')); // SI

    // Manejar backspace básico
    QString result;
    for (const QChar &c : text) {
        if (c == '\b') {
            if (!result.isEmpty()) result.chop(1);
        } else if (c >= '\x20' || c == '\n' || c == '\t') {
            result.append(c);
        }
    }

    if (!result.isEmpty()) {
        moveCursor(QTextCursor::End);
        insertPlainText(result);
        ensureCursorVisible();
    }
}

void TerminalWidget::processAnsiCodes(const QByteArray &data)
{
    // Implementación avanzada de secuencias ANSI
    // Por simplicidad, delegamos a appendOutput que hace un filtrado básico
    appendOutput(data);
}

void TerminalWidget::sendText(const QString &text)
{
    if (masterFd < 0 || pid <= 0) return;

    QByteArray data = text.toUtf8();
    ssize_t written = 0;
    while (written < data.size()) {
        ssize_t n = write(masterFd, data.constData() + written, data.size() - written);
        if (n < 0) {
            if (errno == EAGAIN) continue;
            break;
        }
        written += n;
    }
}

void TerminalWidget::keyPressEvent(QKeyEvent *event)
{
    if (masterFd < 0 || pid <= 0) {
        QPlainTextEdit::keyPressEvent(event);
        return;
    }

    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        sendText("\r");
        break;
    case Qt::Key_Backspace:
        sendText("\b");
        break;
    case Qt::Key_Tab:
        sendText("\t");
        break;
    case Qt::Key_Escape:
        sendText("\x1B");
        break;
    case Qt::Key_Up:
        sendText("\x1B[A");
        break;
    case Qt::Key_Down:
        sendText("\x1B[B");
        break;
    case Qt::Key_Right:
        sendText("\x1B[C");
        break;
    case Qt::Key_Left:
        sendText("\x1B[D");
        break;
    case Qt::Key_Home:
        sendText("\x1B[H");
        break;
    case Qt::Key_End:
        sendText("\x1B[F");
        break;
    case Qt::Key_PageUp:
        sendText("\x1B[5~");
        break;
    case Qt::Key_PageDown:
        sendText("\x1B[6~");
        break;
    case Qt::Key_Delete:
        sendText("\x1B[3~");
        break;
    case Qt::Key_Insert:
        sendText("\x1B[2~");
        break;
    case Qt::Key_Control:
    case Qt::Key_Shift:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
        break;
    default:
        if (event->modifiers() & Qt::ControlModifier) {
            int key = event->key();
            if (key >= Qt::Key_A && key <= Qt::Key_Z) {
                char c = (key - Qt::Key_A + 1);
                sendText(QString(QChar(c)));
            } else if (key == Qt::Key_C) {
                // Ctrl+C -> SIGINT
                sendText("\x03");
            } else if (key == Qt::Key_D) {
                // Ctrl+D -> EOF
                sendText("\x04");
            } else if (key == Qt::Key_L) {
                // Ctrl+L -> clear
                sendText("\x0C");
            } else if (key == Qt::Key_Z) {
                sendText("\x1A");
            } else {
                QPlainTextEdit::keyPressEvent(event);
            }
        } else if (event->modifiers() & Qt::AltModifier) {
            sendText("\x1B" + event->text());
        } else {
            sendText(event->text());
        }
        break;
    }
}

void TerminalWidget::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    updateTermSize();
}

void TerminalWidget::mousePressEvent(QMouseEvent *event)
{
    QPlainTextEdit::mousePressEvent(event);
}

void TerminalWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    QPlainTextEdit::mouseDoubleClickEvent(event);
}

void TerminalWidget::mouseMoveEvent(QMouseEvent *event)
{
    QPlainTextEdit::mouseMoveEvent(event);
}

void TerminalWidget::mouseReleaseEvent(QMouseEvent *event)
{
    QPlainTextEdit::mouseReleaseEvent(event);
    selectedTextForCopy = textCursor().selectedText();
}

void TerminalWidget::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);

    QAction *copyAct = menu.addAction("Copiar selección");
    QAction *pasteAct = menu.addAction("Pegar");
    menu.addSeparator();
    QAction *selAllAct = menu.addAction("Seleccionar todo");
    menu.addSeparator();
    QAction *capAct = menu.addAction("📸 Capturar terminal");

    connect(copyAct, &QAction::triggered, this, [this]() {
        if (!selectedTextForCopy.isEmpty()) {
            QApplication::clipboard()->setText(selectedTextForCopy);
        }
    });

    connect(pasteAct, &QAction::triggered, this, [this]() {
        QString text = QApplication::clipboard()->text();
        if (!text.isEmpty()) {
            sendText(text);
        }
    });

    connect(selAllAct, &QAction::triggered, this, [this]() {
        selectAll();
    });

    connect(capAct, &QAction::triggered, this, [this]() {
        QPixmap cap = captureTerminal();
        if (!cap.isNull()) {
            QApplication::clipboard()->setPixmap(cap);
            // También guardar opcionalmente
            QString path = QDir::home().filePath("asistente_terminal_captura.png");
            cap.save(path);
        }
    });

    menu.exec(event->globalPos());
}

void TerminalWidget::wheelEvent(QWheelEvent *event)
{
    QPlainTextEdit::wheelEvent(event);
}

QPixmap TerminalWidget::captureTerminal()
{
    QPixmap pixmap(viewport()->size());
    viewport()->render(&pixmap);
    return pixmap;
}

void TerminalWidget::handleProcessExit()
{
    appendPlainText("\n\n=== Terminal cerrada ===\n");
    if (notifier) {
        notifier->setEnabled(false);
        notifier->deleteLater();
        notifier = nullptr;
    }
    if (masterFd >= 0) {
        close(masterFd);
        masterFd = -1;
    }
    pid = -1;
}

// ==================== MainWindow ====================

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    applyDarkTheme();
    setupUI();

    setWindowTitle("Asistente de Terminal");
    resize(1400, 900);
}

MainWindow::~MainWindow() = default;

void MainWindow::applyDarkTheme()
{
    qApp->setStyleSheet(R"(
        QMainWindow { background-color: #2d2d2d; }
        QToolBar { background-color: #3c3c3c; border: none; padding: 4px; spacing: 4px; }
        QLineEdit { 
            background-color: #1e1e1e; 
            color: #d4d4d4; 
            border: 1px solid #555; 
            border-radius: 4px; 
            padding: 6px 10px;
            selection-background-color: #264f78;
        }
        QPushButton {
            background-color: #0e639c;
            color: white;
            border: none;
            border-radius: 4px;
            padding: 6px 14px;
            font-weight: bold;
        }
        QPushButton:hover { background-color: #1177bb; }
        QPushButton:pressed { background-color: #094771; }
        QPushButton:disabled { background-color: #555; color: #888; }
        QLabel { color: #cccccc; font-size: 12px; }
        QSplitter::handle { background-color: #555; }
    )");
}

void MainWindow::setupUI()
{
    centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);

    QHBoxLayout *mainLayout = new QHBoxLayout(centralWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    splitter = new QSplitter(Qt::Horizontal, this);
    mainLayout->addWidget(splitter);

    // ===== Panel Terminal =====
    terminalPanel = new QWidget(this);
    terminalLayout = new QVBoxLayout(terminalPanel);
    terminalLayout->setContentsMargins(0, 0, 0, 0);
    terminalLayout->setSpacing(0);

    // Toolbar terminal
    terminalToolbar = new QToolBar(this);
    terminalToolbar->setMovable(false);

    btnCapture = new QPushButton("📸 Capturar", this);
    btnCapture->setToolTip("Captura la terminal y copia al portapapeles");
    btnCapture->setMinimumWidth(100);

    btnCopy = new QPushButton("📋 Copiar", this);
    btnCopy->setToolTip("Copiar texto seleccionado");

    btnPaste = new QPushButton("📥 Pegar", this);
    btnPaste->setToolTip("Pegar texto en la terminal");

    lblStatus = new QLabel("🟢 Terminal activa", this);

    terminalToolbar->addWidget(btnCapture);
    terminalToolbar->addWidget(btnCopy);
    terminalToolbar->addWidget(btnPaste);
    terminalToolbar->addSeparator();
    terminalToolbar->addWidget(lblStatus);

    terminalLayout->addWidget(terminalToolbar);

    // Terminal real
    terminal = new TerminalWidget(this);
    terminal->startShell("/bin/bash");
    terminalLayout->addWidget(terminal, 1);

    // ===== Panel Navegador =====
    browserPanel = new QWidget(this);
    browserLayout = new QVBoxLayout(browserPanel);
    browserLayout->setContentsMargins(0, 0, 0, 0);
    browserLayout->setSpacing(0);

    // Toolbar navegador
    browserToolbar = new QToolBar(this);
    browserToolbar->setMovable(false);

    btnBack = new QPushButton("◀", this);
    btnBack->setToolTip("Atrás");
    btnBack->setMaximumWidth(40);

    btnHome = new QPushButton("🏠", this);
    btnHome->setToolTip("ChatGPT (Inicio)");
    btnHome->setMaximumWidth(40);

    urlEdit = new QLineEdit(this);
    urlEdit->setPlaceholderText("Ingresa URL... (ej: chatgpt.com)");
    urlEdit->setText(DEFAULT_URL);

    btnGo = new QPushButton("🚀 Ir", this);
    btnGo->setToolTip("Navegar a la URL");

    browserToolbar->addWidget(btnBack);
    browserToolbar->addWidget(btnHome);
    browserToolbar->addWidget(urlEdit, 1);
    browserToolbar->addWidget(btnGo);

    browserLayout->addWidget(browserToolbar);

    // WebView
#ifdef QT_WEBENGINEWIDGETS_LIB
    webView = new QWebEngineView(this);
    webView->setUrl(QUrl(DEFAULT_URL));
    connect(webView, &QWebEngineView::loadFinished, this, &MainWindow::onLoadFinished);
#else
    webView = new QWebEngineView(this);
    QLabel *lblNoWeb = new QLabel("⚠️ Qt WebEngine no disponible.\nInstala libqt5webengine5-dev o libqt6webengine6-dev", this);
    lblNoWeb->setAlignment(Qt::AlignCenter);
    lblNoWeb->setStyleSheet("color: #ff6b6b; font-size: 16px;");
    QVBoxLayout *vwLayout = new QVBoxLayout(webView);
    vwLayout->addWidget(lblNoWeb);
#endif

    browserLayout->addWidget(webView, 1);

    // Agregar al splitter
    splitter->addWidget(terminalPanel);
    splitter->addWidget(browserPanel);
    splitter->setSizes(QList<int>() << 700 << 700);
    splitter->setHandleWidth(4);

    // Conexiones
    connect(btnCapture, &QPushButton::clicked, this, &MainWindow::onCaptureScreen);
    connect(btnCopy, &QPushButton::clicked, this, &MainWindow::onCopySelection);
    connect(btnPaste, &QPushButton::clicked, this, &MainWindow::onPasteToTerminal);
    connect(urlEdit, &QLineEdit::returnPressed, this, &MainWindow::onUrlEntered);
    connect(btnGo, &QPushButton::clicked, this, &MainWindow::onUrlEntered);
    connect(btnHome, &QPushButton::clicked, this, &MainWindow::onGoHome);
    connect(btnBack, &QPushButton::clicked, this, [this]() {
#ifdef QT_WEBENGINEWIDGETS_LIB
        webView->back();
#endif
    });
}

void MainWindow::onUrlEntered()
{
#ifdef QT_WEBENGINEWIDGETS_LIB
    QString url = urlEdit->text().trimmed();
    if (url.isEmpty()) return;

    if (!url.startsWith("http://") && !url.startsWith("https://")) {
        url = "https://" + url;
    }

    webView->setUrl(QUrl(url));
#endif
}

void MainWindow::onCaptureScreen()
{
    QPixmap capture = terminal->captureTerminal();
    if (capture.isNull()) {
        QMessageBox::warning(this, "Captura", "No se pudo capturar la terminal.");
        return;
    }

    // Copiar al portapapeles
    QApplication::clipboard()->setPixmap(capture);

    // Guardar también en archivo
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss");
    QString filename = QDir::home().filePath(QString("terminal_capture_%1.png").arg(timestamp));

    if (capture.save(filename)) {
        lblStatus->setText(QString("✅ Captura guardada: %1").arg(filename));
    } else {
        lblStatus->setText("✅ Captura copiada al portapapeles");
    }

    // Restaurar texto después de 3 segundos
    QTimer::singleShot(3000, this, [this]() {
        lblStatus->setText("🟢 Terminal activa");
    });
}

void MainWindow::onCopySelection()
{
    terminal->copy();
    lblStatus->setText("📋 Texto copiado al portapapeles");
    QTimer::singleShot(2000, this, [this]() {
        lblStatus->setText("🟢 Terminal activa");
    });
}

void MainWindow::onPasteToTerminal()
{
    QString text = QApplication::clipboard()->text();
    if (!text.isEmpty()) {
        terminal->sendText(text);
    }
}

void MainWindow::onGoHome()
{
    urlEdit->setText(DEFAULT_URL);
    onUrlEntered();
}

void MainWindow::onLoadFinished(bool ok)
{
#ifdef QT_WEBENGINEWIDGETS_LIB
    if (ok) {
        urlEdit->setText(webView->url().toString());
    }
#endif
}
