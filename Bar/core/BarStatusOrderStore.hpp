#pragma once

#include <QObject>
#include <QHash>
#include <QStringList>
#include <QVariantList>

class BarStatusOrderStore final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList order READ order NOTIFY orderChanged)
    Q_PROPERTY(QStringList hidden READ hidden NOTIFY hiddenChanged)
    // Chosen display variant per item key ({key: variantId}); items without an
    // entry use their default (see variantOptions).
    Q_PROPERTY(QVariantMap variants READ variants NOTIFY variantsChanged)
    // Hidden items that are currently present in a bar, described for the
    // "customize menu bar" gallery: {key, title, icon, glyph}.
    Q_PROPERTY(QVariantList hiddenItems READ hiddenItems NOTIFY hiddenItemsChanged)
    // Every item present in a bar, hidden or not, for the gallery grid:
    // {key, title, icon, glyph, category, hidden, inBar, removable}.
    Q_PROPERTY(QVariantList availableItems READ availableItems NOTIFY availableItemsChanged)
    // Where a gallery drag would land in the menu bar (see probeDrop).
    Q_PROPERTY(bool dropActive READ dropActive NOTIFY dropProbeChanged)
    Q_PROPERTY(QString dropOutput READ dropOutput NOTIFY dropProbeChanged)
    Q_PROPERTY(qreal dropIndicatorX READ dropIndicatorX NOTIFY dropProbeChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit BarStatusOrderStore(QString configFilePath = {}, QObject *parent = nullptr);

    QStringList order() const { return m_order; }
    QStringList hidden() const { return m_hidden; }
    QVariantMap variants() const;
    QVariantList hiddenItems() const;
    QVariantList availableItems() const;
    bool dropActive() const { return m_dropActive; }
    QString dropOutput() const { return m_dropOutput; }
    qreal dropIndicatorX() const { return m_dropIndicatorX; }
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void registerItem(const QString &key);
    Q_INVOKABLE bool commitVisibleOrder(const QStringList &visibleOrder);
    Q_INVOKABLE bool setHidden(const QString &key, bool hidden);
    Q_INVOKABLE bool resetToDefault();
    // Swaps `key` with the next visible item (delta -1 = towards the left edge,
    // +1 = towards the right); false at either end.
    Q_INVOKABLE bool moveItem(const QString &key, int delta);
    // The variant in use for `key` (its default when none was chosen).
    Q_INVOKABLE QString variantOf(const QString &key) const;
    // Picks a variant; unknown ids and items without variants are refused.
    Q_INVOKABLE bool setVariant(const QString &key, const QString &variant);
    Q_INVOKABLE bool isHidden(const QString &key) const { return m_hidden.contains(key); }
    // Bars retain/release the items they host (reference counted across
    // outputs) so the gallery can name hidden items and skip absent ones.
    Q_INVOKABLE void retainItem(const QString &key, const QString &title,
                                const QString &icon, const QString &glyph);
    Q_INVOKABLE void describeItem(const QString &key, const QString &title,
                                  const QString &icon, const QString &glyph);
    Q_INVOKABLE void releaseItem(const QString &key);
    // Un-hides `key` (if hidden) and places it right before `beforeKey` in the
    // saved order (at the end when empty/unknown), in one write.
    Q_INVOKABLE bool showItemAt(const QString &key, const QString &beforeKey);
    // Each bar publishes its visible items' output-space geometry so a drag in
    // the gallery overlay can find the slot under the pointer.
    Q_INVOKABLE void publishBarLayout(const QString &outputKey, const QStringList &keys,
                                      const QVariantList &lefts, const QVariantList &rights,
                                      qreal barLeft, qreal barRight, qreal barBottom);
    // Result: {inside, before, indicatorX}. `inside` is true over the status
    // pill's band of that output; `before` is the key to insert in front of
    // (empty = at the end).
    Q_INVOKABLE QVariantMap dropTarget(const QString &outputKey, qreal x, qreal y) const;
    Q_INVOKABLE void probeDrop(const QString &outputKey, qreal x, qreal y);
    Q_INVOKABLE void clearDropProbe();
    Q_INVOKABLE QString trayKey(const QString &id, const QString &addressKey) const;

    static QStringList defaultOrder();
    // [{id, label}] the item can be shown as; empty when it has only one look.
    // The first entry is the default.
    static QVariantList variantOptions(const QString &key);
    // The clock stays in the bar, like on macOS.
    static bool isRemovable(const QString &key);
    // "system" for builtin indicators, "apps" for tray items.
    static QString categoryOf(const QString &key);
    // Gallery section of a builtin: Connectivity, Sound, Time or Other.
    static QString groupOf(const QString &key);

signals:
    void orderChanged();
    void hiddenChanged();
    void variantsChanged();
    void hiddenItemsChanged();
    void availableItemsChanged();
    void dropProbeChanged();
    void lastErrorChanged();
    void persistenceFailed(const QString &error);

private:
    void load();
    bool persist(const QStringList &order, const QStringList &hidden);
    void setLastError(const QString &error);

    QString m_configFilePath;
    QStringList m_order;
    QStringList m_hidden;
    QHash<QString, QString> m_variants;
    struct ItemInfo {
        QString title;
        QString icon;
        QString glyph;
        int refs = 0;
    };
    QHash<QString, ItemInfo> m_items;
    struct BarLayout {
        QStringList keys;
        QList<qreal> lefts;
        QList<qreal> rights;
        qreal barLeft = 0;
        qreal barRight = 0;
        qreal barBottom = 0;
    };
    QHash<QString, BarLayout> m_layouts;
    bool m_dropActive = false;
    QString m_dropOutput;
    qreal m_dropIndicatorX = 0;
    QString m_lastError;
};
