#pragma once

#include <QtCore/QJsonArray>
#include <QtCore/QAbstractListModel>
#include <QtCore/QByteArray>
#include <QtCore/QString>

namespace Astrea::StatusNotifier {
QObject *createRustMenuChildModel(QAbstractListModel *parent, int nodeId);
void setRustMenuChildRows(QObject *child, const QJsonArray &rows);
void deleteRustMenuChildModel(QObject *child);
QString updateRustMenuIcon(QObject *store, const QString &key,
                           const QByteArray &imageData, const QString &iconName);
void clearRustMenuIcon(QObject *store, const QString &key);
}
