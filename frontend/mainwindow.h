#pragma once
#include "qabstractspinbox.h"
#include "qjsonobject.h"
#include "qlabel.h"
#include "qlistwidget.h"
#include "qlocalsocket.h"
#include "qobject.h"
#include "qpushbutton.h"
#include <QMainWindow>

class MainWindow : public QMainWindow {
  Q_OBJECT
public:
  explicit MainWindow(QWidget *parent = nullptr);

  private slots:
  void onConnected();
  void tryReconnect();
  void onDisconnected();
  void onreadyRead();
  // void onError(QLocalSocket::LocalSocketError err);
private:
void processEvent(const QJsonObject &obj);
void filterLogList(const QString &text);
void sendCommand(const QString &cmd);
  void addLogItem(QListWidget *list, const QString &type,
                  const QString &message);
  QLocalSocket *socket;
  QByteArray buffer;QListWidget *loglist;
  QLineEdit *searchBar;
  QLabel *statusLabel;
  QPushButton *clearbtn, *filterBtn, *pauseBtn;
  QTimer *reconnectedTimer;
};
