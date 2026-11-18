#pragma once

#include <QMargins>
#include <QString>

class QQuickWindow;
class QScreen;

struct AstreaLayerShellConfig {
    enum class Layer { Background, Bottom, Top, Overlay };
    enum class KeyboardInteractivity { None, Exclusive, OnDemand };

    QString scope;
    Layer layer = Layer::Top;
    KeyboardInteractivity keyboardInteractivity = KeyboardInteractivity::None;
    bool anchorTop = false;
    bool anchorBottom = false;
    bool anchorLeft = false;
    bool anchorRight = false;
    int exclusiveZone = 0;
    QMargins margins;
    QScreen *screen = nullptr;
};

class AstreaLayerShellHelper final {
public:
    static bool protocolAdvertised(QString *errorOut = nullptr);
    static bool validateRuntime(bool waylandBackend, bool protocolAvailable,
                                QString *errorOut = nullptr);
    static bool configure(QQuickWindow *window, const AstreaLayerShellConfig &config,
                          QString *errorOut = nullptr);
    static bool compiled();
    // Updates the margins of an already configured layer surface. Margins are
    // pending layer state, applied with the surface's next buffer commit.
    static bool setMargins(QQuickWindow *window, const QMargins &margins,
                           QString *errorOut = nullptr);
    // Updates the keyboard interactivity of an already configured layer
    // surface; applied with the surface's next commit.
    static bool setKeyboardInteractivity(QQuickWindow *window,
                                         AstreaLayerShellConfig::KeyboardInteractivity mode,
                                         QString *errorOut = nullptr);
};
