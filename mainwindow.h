#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSplitter>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QToolBar>
#include <QClipboard>
#include <QApplication>
#include <QScreen>
#include <QPixmap>
#include <QBuffer>
#include <QDateTime>
#include <QMessageBox>
#include <QKeyEvent>
#include <QProcess>
#include <QSocketNotifier>
#include <QFont>
#include <QFontDatabase>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QFileDialog>

#ifdef QT_WEBENGINEWIDGETS_LIB
#include <QWebEngineView>
#else
// Fallback si no hay webengine
class QWebEngineView : public QWidget {
    Q_OBJECT
public:
    QWebEngineView(QWidget* p=nullptr):QWidget(p){}
    void load(const QUrl&){}
    void setUrl(const QUrl&){}
};
#endif

#include <pty.h>
#include <unistd.h>
#include <sys/wait.h>
#include <termios.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>

class TerminalWidget : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit TerminalWidget(QWidget *parent = nullptr);
    ~TerminalWidget();

    void startShell(const QString &shell = "/bin/bash");
    bool isRunning() const { return pid > 0; }
    void sendText(const QString &text);
    QPixmap captureTerminal();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private slots:
    void readPtyOutput();
    void handleProcessExit();

private:
    void setupTerminal();
    void appendOutput(const QByteArray &data);
    void processAnsiCodes(const QByteArray &data);
    void updateTermSize();

    int masterFd;
    pid_t pid;
    QSocketNotifier *notifier;

    // Estado del terminal
    QTextCharFormat currentFormat;
    bool escapeSequence;
    QByteArray escapeBuffer;
    int currentRow;
    int currentCol;

    // Colores ANSI básicos
    QColor ansiColors[16];

    QString selectedTextForCopy;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onUrlEntered();
    void onCaptureScreen();
    void onCopySelection();
    void onPasteToTerminal();
    void onGoHome();
    void onLoadFinished(bool ok);

private:
    void setupUI();
    void applyDarkTheme();

    QWidget *centralWidget;
    QSplitter *splitter;

    // Panel Terminal
    QWidget *terminalPanel;
    QVBoxLayout *terminalLayout;
    QToolBar *terminalToolbar;
    TerminalWidget *terminal;
    QPushButton *btnCapture;
    QPushButton *btnCopy;
    QPushButton *btnPaste;
    QLabel *lblStatus;

    // Panel Navegador
    QWidget *browserPanel;
    QVBoxLayout *browserLayout;
    QToolBar *browserToolbar;
    QLineEdit *urlEdit;
    QPushButton *btnGo;
    QPushButton *btnBack;
    QPushButton *btnHome;
#ifdef QT_WEBENGINEWIDGETS_LIB
    QWebEngineView *webView;
#else
    QWebEngineView *webView;
#endif

    const QString DEFAULT_URL = "https://chat.openai.com";
};

#endif // MAINWINDOW_H
