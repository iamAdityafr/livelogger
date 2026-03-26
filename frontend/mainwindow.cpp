#include "mainwindow.h"
#include <QBoxLayout>
#include <QByteArrayView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QListWidget>
#include <QLocalSocket>
#include <QObject>
#include <QPushButton>
#include <QScrollBar>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include <iostream>
MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
  setWindowTitle("live logger");
  setMinimumSize(1000, 800);
  setStyleSheet("background:#12101e");

  auto *central = new QWidget(this);
  auto *vbox = new QVBoxLayout(central);
  vbox->setSpacing(20);
  vbox->setContentsMargins(28, 28, 28, 28);
  statusLabel = new QLabel("Connecting...");
  statusLabel->setStyleSheet("font-size:15px; border-radius:12px");
  statusLabel->setAlignment(Qt::AlignCenter);

  loglist = new QListWidget(central);
  loglist->setSelectionMode(QAbstractItemView::NoSelection);
  loglist->setFocusPolicy(Qt::NoFocus);
  loglist->setStyleSheet(
      "QListWidget { background: #261a38; border: none; }"
      "QScrollBar:vertical { background: #7d3aec; width: 7px; margin: 4px; }"
      "QScrollBar:vertical {"
      "  background: transparent;"
      "  width: 6px;"
      "  margin: 4px 2px;"
      "}"
      "QScrollBar::handle:vertical {"
      "  background: #7c3aed;"
      "  border-radius: 2px;"
      "  min-height: 18px;"
      "}"
      "QScrollBar::handle:vertical:hover {"
      "  background: #a78bfa;"
      "}"
      "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
      "  height: 0px;"
      "}"
      "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
      "  background: transparent;"
      "}"
      "QListWidget::item { margin-bottom: 4px; }");

  // MOCK

  addLogItem(loglist, "info", "mock");
  addLogItem(loglist, "warn", "mock");
  addLogItem(loglist, "error", "mock");
  loglist->scrollToBottom();
  auto *hbox = new QHBoxLayout();
  hbox->setSpacing(20);

  searchBar = new QLineEdit(this);
  searchBar->setPlaceholderText("Search logs...");
  searchBar->hide();

  clearbtn = new QPushButton("Clear");
  filterBtn = new QPushButton("Filter");
  pauseBtn = new QPushButton("Pause");
  QString btnStyle = "QPushButton { background: #1f1a31; color: #D9D5E6; "
                     "border-radius: 6px; padding: 3px 3px }"
                     "QPushButton:hover{ } ";
  clearbtn->setStyleSheet(btnStyle);
  filterBtn->setStyleSheet(btnStyle);
  pauseBtn->setStyleSheet(btnStyle);
  hbox->addWidget(filterBtn);
  hbox->addWidget(clearbtn);
  hbox->addWidget(pauseBtn);

  vbox->addWidget(statusLabel);
  vbox->addWidget(loglist);
  vbox->addWidget(searchBar);
  vbox->addLayout(hbox);
  setCentralWidget(central);

  // Socket
  socket = new QLocalSocket(this);
  connect(socket, &QLocalSocket::connected, this, &MainWindow::onConnected);
  connect(socket, &QLocalSocket::disconnected, this,
          &MainWindow::onDisconnected);
  connect(socket, &QLocalSocket::readyRead, this, &MainWindow::onreadyRead);
  // TODO: add onError maybe...

  // buttons
  connect(clearbtn, &QPushButton::clicked, this, [&]() { loglist->clear(); });
  connect(filterBtn, &QPushButton::clicked, this, [this]() {
    searchBar->show();
    searchBar->setFocus();
    searchBar->setStyleSheet("QLineEdit {"
                             "  background:#1f1a31;"
                             "  color:#e5e1f5;"
                             "  border:1px solid #3b2f57;"
                             "  border-radius:6px;"
                             "  padding:6px 8px;"
                             "}"
                             "QLineEdit:focus {"
                             "  border:2px solid #7c3aed;"
                             "  background:#231b38;"
                             "}");
  });
  connect(searchBar, &QLineEdit::textChanged, this,
          [this](const QString &text) { filterLogList(text); });
  tryReconnect();
}
void MainWindow::addLogItem(QListWidget *list, const QString &type,
                            const QString &message) {
  QWidget *item = new QWidget();
  QHBoxLayout *layout = new QHBoxLayout(item);
  layout->setContentsMargins(8, 6, 8, 6);
  layout->setSpacing(12);

  QLabel *badge = new QLabel(type);
  badge->setFixedSize(60, 24);
  badge->setAlignment(Qt::AlignCenter);
  badge->setStyleSheet(
      QString("background: %1; border-radius: 4px; font-weight: bold; "
              "font-size: 10px; color: black;").arg(type == "error"  ? "#EB2A2A": type == "warn" ? "#F0CF6E" : "#f0f0f0"));

  QLabel *msg = new QLabel(message);
  msg->setStyleSheet("color: #e0e0e0; font-size: 12px;");

  layout->addWidget(badge);
  layout->addWidget(msg);
  layout->addStretch();

  // spacer gap between items
  QListWidgetItem *listItem = new QListWidgetItem(list);
  listItem->setSizeHint(QSize(0, 44));
  listItem->setFlags(Qt::NoItemFlags); // say no to selection
  listItem->setData(Qt::UserRole, type + " " + message);
  item->setStyleSheet("background: #261a38; border-radius: 6px;");
  list->setItemWidget(listItem, item);
}
void MainWindow::processEvent(const QJsonObject &obj) {
  QString type = obj.value("type").toString();
  if (type == "log") {
    QJsonObject dataObj = obj.value("data").toObject();

    QString line = dataObj.value("line").toString();
    QString level = dataObj.value("level").toString();
    // QString ts = dataObj.value("ts").toString();

    QScrollBar *bar = loglist->verticalScrollBar();
    bool atBottom = bar->value() >= bar->maximum() - 5;

    addLogItem(loglist, level, line);

    if (atBottom) {
      loglist->scrollToBottom();
    }
  }
}
void MainWindow::filterLogList(const QString &text) {
  for (int i = 0; i < loglist->count(); ++i) {
    QListWidgetItem *item = loglist->item(i);
    QString stored = item->data(Qt::UserRole).toString();
    bool match = text.isEmpty() || stored.contains(text, Qt::CaseInsensitive);
    item->setHidden(!match);
  }
}
void MainWindow::sendCommand(const QString &cmd) {
  if (socket->state() != QLocalSocket::ConnectedState)
    return;
  QJsonObject obj;
  obj["cmd"] = cmd;
  QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
  data.append('\n');
  socket->write(data);
}
void MainWindow::tryReconnect() {
  socket->connectToServer("/tmp/livelogstreamer.sock");
}
void MainWindow::onConnected() {
  statusLabel->setText(" Connected ! ");
  statusLabel->setStyleSheet("font-size:12px; color:#4ecdc4;");
}
void MainWindow::onDisconnected() {
  statusLabel->setText(" !! Disconnected !!");
  statusLabel->setStyleSheet("font-size:12px; color:#f4a261;");
}
void MainWindow::onreadyRead() {
  QByteArray incoming = socket->readAll();

  buffer += incoming;
  int index;
  while ((index = buffer.indexOf('\n')) != -1) {
    QByteArray line = buffer.left(index);
    buffer = buffer.mid(index + 1);

    if (line.trimmed().isEmpty()) {
      continue;
    }
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
      qWarning() << "err parsing Json:" << parseError.errorString();
      continue;
    }
    if (!doc.isObject())
      continue;
    QJsonObject obj = doc.object();
    QJsonDocument tempDoc(obj);
    std::cout << "Read conn: "
              << tempDoc.toJson(QJsonDocument::Compact).toStdString()
              << std::endl;
    processEvent(obj);
  }
}
