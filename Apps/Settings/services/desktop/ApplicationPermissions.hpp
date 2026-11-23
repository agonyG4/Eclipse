#pragma once
#include "NativeSettingsSupport.hpp"
#include <QVariantList>

// All methods run on the Settings worker. Transport boundaries are injectable;
// presentation never needs to know D-Bus names or construct process arguments.
class ApplicationPermissions
{
  public:
    struct PortalReply
    {
        QVariantList values;
        QString errorName;
        QString error;
    };
    using PortalCall = std::function<PortalReply(bool, const QString &, const QVariantList &)>;
    explicit ApplicationPermissions(NativeSettings::Runner runner = NativeSettings::run,
                                    PortalCall portal = callPortal);
    QVariantMap flatpakSnapshot(const QString &app, const QString &installation) const;
    void setFlatpak(const QString &app, const QString &key, const QString &value) const;
    void resetFlatpak(const QString &app) const;
    QVariantMap portalSnapshot(const QString &app, bool sandboxed) const;
    void setPortal(const QString &app, bool sandboxed, const QString &key,
                   const QString &value) const;
    void revokeSession(const QString &app, const QString &table, const QString &id) const;

  private:
    static PortalReply callPortal(bool store, const QString &method, const QVariantList &args);
    QVariantMap lookup(const QString &table, const QString &id) const;
    bool supports(const QString &interface, uint minimumVersion = 1) const;
    void overrideApp(const QString &app, const QString &option) const;
    NativeSettings::Runner m_runner;
    PortalCall m_portal;
};
