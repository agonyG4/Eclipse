#pragma once

#include <QObject>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class MotionRegistry : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(double speed READ speed NOTIFY changed)
    Q_PROPERTY(QString configText READ configText NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)
    Q_PROPERTY(QString configPath READ configPath CONSTANT)
public:
    explicit MotionRegistry(QObject *parent = nullptr);
    explicit MotionRegistry(const QString &path, QObject *parent = nullptr);
    QVariantMap values() const { return m_values; }
    bool enabled() const { return m_enabled; }
    double speed() const { return m_speed; }
    static QString defaultPath();
    QString configText() const { return m_configText; }
    QString lastError() const { return m_lastError; }
    QString configPath() const { return m_path; }
    Q_INVOKABLE bool saveConfigText(const QString &text, const QString &expectedText);
    Q_INVOKABLE bool setEnabled(bool value);
    Q_INVOKABLE bool setSpeed(double value);
    Q_INVOKABLE bool resetConfig(const QString &expectedText);
    Q_INVOKABLE QString defaultsText() const;
public slots:
    void reload();
signals:
    void changed();
    void errorChanged();
private:
    void updateWatchPaths();
    bool writeConfig(const QString &text, const QString &expectedText);
    bool setGlobal(const QString &key, const QVariant &value);
    bool fail(const QString &message);
    QString m_path;
    QString m_configText;
    QString m_lastError;
    QVariantMap m_values;
    bool m_enabled = true;
    double m_speed = 1.0;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
