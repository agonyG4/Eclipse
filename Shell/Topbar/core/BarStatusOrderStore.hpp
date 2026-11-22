#pragma once

#include <QObject>
#include <QHash>
#include <QStringList>
#include <QVariantList>

class BarStatusOrderStore final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList order READ order NOTIFY orderChanged)
    Q_PROPERTY(QStringList hidden READ hidden NOTIFY hiddenChanged)
    // The menu bar has left/right groups. Taskbars also have a center group;
    // order within each group follows `order`.
    Q_PROPERTY(QStringList leftItems READ leftItems NOTIFY leftItemsChanged)
    Q_PROPERTY(QStringList centerItems READ centerItems NOTIFY centerItemsChanged)
    Q_PROPERTY(bool taskbar READ taskbar CONSTANT)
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
    // Vertical centre of the bar the probe is over (output coordinates).
    Q_PROPERTY(qreal dropBarCenterY READ dropBarCenterY NOTIFY dropProbeChanged)
    // "left", "center" (taskbar) or "right".
    Q_PROPERTY(QString dropSide READ dropSide NOTIFY dropProbeChanged)
    // The key the dragged item would be inserted in front of ("" = at the end)
    // and the width of the slot the bar should open for it (0 = none).
    Q_PROPERTY(QString dropBefore READ dropBefore NOTIFY dropProbeChanged)
    Q_PROPERTY(qreal dropGapWidth READ dropGapWidth NOTIFY dropProbeChanged)
    // A bar item being pulled out of the menu bar while editing (see
    // updateOutboundDrag): the gallery overlay draws it under the pointer.
    Q_PROPERTY(QString outboundKey READ outboundKey NOTIFY outboundChanged)
    Q_PROPERTY(QString outboundOutput READ outboundOutput NOTIFY outboundChanged)
    Q_PROPERTY(qreal outboundX READ outboundX NOTIFY outboundChanged)
    Q_PROPERTY(qreal outboundY READ outboundY NOTIFY outboundChanged)
    // True once the pointer is far enough below the bar for a release to remove.
    Q_PROPERTY(bool outboundRemoving READ outboundRemoving NOTIFY outboundChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit BarStatusOrderStore(QString configFilePath = {}, QObject *parent = nullptr,
                                 bool taskbar = false);

    QStringList order() const { return m_order; }
    QStringList hidden() const { return m_hidden; }
    QStringList leftItems() const { return m_left; }
    QStringList centerItems() const { return m_center; }
    bool taskbar() const { return m_taskbar; }
    Q_INVOKABLE QString sideOf(const QString &key) const;
    QVariantMap variants() const;
    QVariantList hiddenItems() const;
    QVariantList availableItems() const;
    bool dropActive() const { return m_dropActive; }
    QString dropOutput() const { return m_dropOutput; }
    qreal dropIndicatorX() const { return m_dropIndicatorX; }
    qreal dropBarCenterY() const { return m_dropBarCenterY; }
    QString dropSide() const { return m_dropSide; }
    QString dropBefore() const { return m_dropBefore; }
    qreal dropGapWidth() const { return m_dropGapWidth; }
    QString outboundKey() const { return m_outboundKey; }
    QString outboundOutput() const { return m_outboundOutput; }
    qreal outboundX() const { return m_outboundX; }
    qreal outboundY() const { return m_outboundY; }
    bool outboundRemoving() const { return m_outboundRemoving; }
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
    // `side` ("left"/"center"/"right") moves it to that group; empty
    // keeps its side.
    Q_INVOKABLE bool showItemAt(const QString &key, const QString &beforeKey,
                                const QString &side = QString());
    // Each bar publishes its visible items' output-space geometry so a drag in
    // the gallery overlay can find the slot under the pointer.
    Q_INVOKABLE void publishBarLayout(const QString &outputKey, const QStringList &keys,
                                      const QVariantList &lefts, const QVariantList &rights,
                                      qreal barLeft, qreal barRight, qreal barBottom,
                                      qreal barTop = -1,
                                      const QString &side = QStringLiteral("right"));
    // Result: {inside, before, indicatorX, side}. `inside` is true over the status
    // pill's band of that output; `before` is the key to insert in front of
    // (empty = at the end).
    Q_INVOKABLE QVariantMap dropTarget(const QString &outputKey, qreal x, qreal y) const;
    // `gapWidth` is the width of the incoming item; the bar opens a gap of that
    // size at the drop position (0 leaves the bar alone).
    Q_INVOKABLE void probeDrop(const QString &outputKey, qreal x, qreal y, qreal gapWidth = 0);
    Q_INVOKABLE void clearDropProbe();
    // A bar reports an item pulled out of it, in output coordinates; an empty
    // key ends the pull. endOutboundDrag says how it ended (removed or put
    // back) so the overlay can play the matching animation.
    Q_INVOKABLE void updateOutboundDrag(const QString &outputKey, const QString &key,
                                        qreal x, qreal y, bool removing);
    Q_INVOKABLE void endOutboundDrag(bool removed);
    Q_INVOKABLE QString trayKey(const QString &id, const QString &addressKey) const;

    static QStringList defaultOrder();
    static QStringList defaultLeftItems();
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
    void leftItemsChanged();
    void centerItemsChanged();
    void variantsChanged();
    void hiddenItemsChanged();
    void availableItemsChanged();
    void dropProbeChanged();
    void outboundChanged();
    void outboundFinished(const QString &outputKey, const QString &key,
                          qreal x, qreal y, bool removed);
    void lastErrorChanged();
    void persistenceFailed(const QString &error);

private:
    void load();
    bool persist(const QStringList &order, const QStringList &hidden,
                 const QStringList *left = nullptr, const QStringList *center = nullptr);
    void setLastError(const QString &error);

    QStringList layoutDefaultOrder() const;
    QStringList layoutDefaultCenter() const;
    bool m_taskbar = false;
    QString m_configFilePath;
    QStringList m_order;
    QStringList m_hidden;
    QStringList m_left = defaultLeftItems();
    QStringList m_center;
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
        qreal barTop = -1;
    };
    QHash<QString, BarLayout> m_layouts;
    bool m_dropActive = false;
    QString m_dropOutput;
    qreal m_dropIndicatorX = 0;
    qreal m_dropBarCenterY = 0;
    QString m_dropSide;
    QString m_dropBefore;
    qreal m_dropGapWidth = 0;
    QString m_outboundKey;
    QString m_outboundOutput;
    qreal m_outboundX = 0;
    qreal m_outboundY = 0;
    bool m_outboundRemoving = false;
    QString m_lastError;
};
