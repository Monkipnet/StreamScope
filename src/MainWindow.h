#pragma once

#include <QMainWindow>

class QLineEdit;
class QPushButton;
class QLabel;
class QPlainTextEdit;

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void checkInput();

private:
    void checkGStreamerPlugins();
    void appendStatus(const QString& text);

    QLineEdit* urlEdit_ = nullptr;
    QPushButton* startButton_ = nullptr;
    QLabel* gstVersionLabel_ = nullptr;
    QPlainTextEdit* log_ = nullptr;
};
