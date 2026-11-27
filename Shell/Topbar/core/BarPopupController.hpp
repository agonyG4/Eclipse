#pragma once

#include <QObject>

class BarPopupController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool popupOpen READ isOpen NOTIFY changed)
    Q_PROPERTY(PopupKind kind READ kind NOTIFY changed)
    Q_PROPERTY(bool closing READ closing NOTIFY changed)
    Q_PROPERTY(bool surfaceRequired READ surfaceRequired NOTIFY changed)
    Q_PROPERTY(int anchorX READ anchorX NOTIFY changed)
    Q_PROPERTY(QString contextKey READ contextKey NOTIFY changed)
    // 0 hangs popups from the top bar. A positive value opens them upward
    // from that distance above the bottom edge (the taskbar's height).
    Q_PROPERTY(int bottomInset READ bottomInset NOTIFY changed)
    // An item's own popover replaced the edit gallery while the menu bar is
    // edited. Edit mode goes on, and the gallery comes back once the
    // popover closes.
    Q_PROPERTY(bool editGalleryParked READ editGalleryParked NOTIFY changed)

public:
    enum class PopupKind {
        None,
        AstreaMenu,
        Network = 3,
        Bluetooth = 4,
        Volume = 5,
        // Right-click menu of the status pill ("Edit Menu Bar...").
        BarContextMenu = 6,
        // Gallery of hidden items shown while the menu bar is edited.
        EditMenuBar = 7,
        Microphone = 8,
        Display = 9,
    };
    Q_ENUM(PopupKind)

    explicit BarPopupController(QObject *parent = nullptr);

    bool isOpen() const { return m_open; }
    PopupKind kind() const { return m_kind; }
    bool closing() const { return m_closing; }
    bool surfaceRequired() const { return m_surfaceRequired; }
    int anchorX() const { return m_anchorX; }
    QString contextKey() const { return m_contextKey; }
    int bottomInset() const { return m_bottomInset; }
    bool editGalleryParked() const { return m_editGalleryParked; }
    // The gallery or a popover opened over it: the edit session owns the
    // overlay.
    bool editSessionActive() const
    {
        return m_editGalleryParked
            || (m_kind == PopupKind::EditMenuBar && m_surfaceRequired);
    }

    Q_INVOKABLE void open(PopupKind kind, int anchorX);
    Q_INVOKABLE void toggle(PopupKind kind, int anchorX);
    Q_INVOKABLE void toggleAstreaMenu(int anchorX);
    Q_INVOKABLE void toggleNetwork(int anchorX);
    Q_INVOKABLE void toggleBluetooth(int anchorX);
    Q_INVOKABLE void toggleVolume(int anchorX);
    Q_INVOKABLE void toggleMicrophone(int anchorX);
    Q_INVOKABLE void toggleDisplay(int anchorX);
    Q_INVOKABLE void openBarContextMenu(int anchorX);
    Q_INVOKABLE void openEditMenuBar(int anchorX);
    Q_INVOKABLE void close();
    Q_INVOKABLE void setBottomInset(int inset);
    Q_INVOKABLE void completeClose();
    Q_INVOKABLE void clearForOutput();

signals:
    void changed();
    // The edit gallery went away (closed, replaced or cleared with its output):
    // edit mode ends with it.
    void editMenuBarDismissed();

private:
    static bool isSupported(PopupKind kind);
    // Item popovers that may open over the edit gallery without ending edit
    // mode.
    static bool opensOverEditGallery(PopupKind kind);
    void openWithContext(PopupKind kind, int anchorX, const QString &contextKey);
    PopupKind m_kind = PopupKind::None;
    bool m_open = false;
    bool m_closing = false;
    bool m_surfaceRequired = false;
    int m_anchorX = 0;
    QString m_contextKey;
    int m_bottomInset = 0;
    bool m_editGalleryParked = false;
    int m_parkedGalleryAnchorX = 0;
    int m_parkedGalleryBottomInset = 0;
};
