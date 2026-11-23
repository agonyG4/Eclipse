#pragma once
#include "NativeSettingsSupport.hpp"
#include "apps/DesktopEntryParser.hpp"
#include <QVariantList>
class ApplicationsBackend
{
  public:
    ApplicationsBackend(QString dataHome, QStringList dataDirs, QString desktop,
                        NativeSettings::Runner runner = NativeSettings::run);
    static ApplicationsBackend system();
    QVariantList inventory() const;
    QVariantMap details(const QString &id) const;
    void setFlatpakPermission(const QString &id, const QString &key, const QString &value) const;
    void resetFlatpakPermissions(const QString &id) const;
    void setPortalPermission(const QString &id, const QString &key, const QString &value) const;
    void setMicrophonePolicy(const QString &id, const QString &mode) const;
    void revokePortalSession(const QString &id, const QString &table, const QString &token) const;
    QString location(const QString &id) const;
    void shortcut(const QString &id) const;
    void uninstall(const QString &id, const QString &expectedTarget) const;

  private:
    QPair<QString, bool> permissionIdentity(const QString &id) const;
    QList<DesktopEntryRecord> records() const;
    DesktopEntryRecord resolve(const QString &id) const;
    QString m_dataHome;
    QStringList m_dataDirs;
    QString m_desktop;
    NativeSettings::Runner m_runner;
};
