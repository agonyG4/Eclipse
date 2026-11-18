#pragma once

#include <QObject>
#include <QHash>
#include <QStringList>
#include <QVariantList>

class BarStatusOrderStore final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList order READ order NOTIFY orderChanged)
    Q_PROPERTY(QStringList hidden READ hidden NOTIFY hiddenChanged)
    // Hidden items that are currently present in a bar, described for the
    // "customize menu bar" gallery: {key, title, icon, glyph}.
    Q_PROPERTY(QVariantList hiddenItems READ hiddenItems NOTIFY hiddenItemsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit BarStatusOrderStore(QString configFilePath = {}, QObject *parent = nullptr);

    QStringList order() const { return m_order; }
    QStringList hidden() const { return m_hidden; }
    QVariantList hiddenItems() const;
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void registerItem(const QString &key);
    Q_INVOKABLE bool commitVisibleOrder(const QStringList &visibleOrder);
    Q_INVOKABLE bool setHidden(const QString &key, bool hidden);
    Q_INVOKABLE bool resetToDefault();
    Q_INVOKABLE bool isHidden(const QString &key) const { return m_hidden.contains(key); }
    // Bars retain/release the items they host (reference counted across
    // outputs) so the gallery can name hidden items and skip absent ones.
    Q_INVOKABLE void retainItem(const QString &key, const QString &title,
                                const QString &icon, const QString &glyph);
    Q_INVOKABLE void describeItem(const QString &key, const QString &title,
                                  const QString &icon, const QString &glyph);
    Q_INVOKABLE void releaseItem(const QString &key);
    Q_INVOKABLE QString trayKey(const QString &id, const QString &addressKey) const;

    static QStringList defaultOrder();
    // The clock stays in the bar, like on macOS.
    static bool isRemovable(const QString &key);

signals:
    void orderChanged();
    void hiddenChanged();
    void hiddenItemsChanged();
    void lastErrorChanged();
    void persistenceFailed(const QString &error);

private:
    void load();
    bool persist(const QStringList &order, const QStringList &hidden);
    void setLastError(const QString &error);

    QString m_configFilePath;
    QStringList m_order;
    QStringList m_hidden;
    struct ItemInfo {
        QString title;
        QString icon;
        QString glyph;
        int refs = 0;
    };
    QHash<QString, ItemInfo> m_items;
    QString m_lastError;
};
