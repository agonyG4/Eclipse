#pragma once

#include "core/AltTabWindowModel.hpp"
#include "core/CompositorBackend.hpp"
#include "apps/appidentity/AppIdentityResolver.hpp"

#include <QBasicTimer>
#include <QObject>

struct AltTabPolicyState;

class AltTabController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    Q_PROPERTY(bool surfaceVisible READ surfaceVisible NOTIFY surfaceVisibleChanged)
    Q_PROPERTY(AltTabWindowModel *windowModel READ windowModel CONSTANT)
    Q_PROPERTY(int windowCount READ windowCount NOTIFY windowCountChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY selectedIndexChanged)
    Q_PROPERTY(QString stateName READ stateName NOTIFY stateChanged)

public:
    enum class State {
        Hidden,
        Opening,
        Open,
        Committing,
        Closing
    };
    Q_ENUM(State)

    explicit AltTabController(CompositorBackend *backend, AppIdentityResolver *identityResolver,
                              QObject *parent = nullptr);
    ~AltTabController() override;

    State state() const;
    QString stateName() const;
    bool isOpen() const { return state() == State::Open || state() == State::Opening; }
    bool surfaceVisible() const { return m_surfaceVisible; }
    AltTabWindowModel *windowModel() { return &m_model; }
    int windowCount() const { return m_model.count(); }
    int selectedIndex() const { return m_selectedIndex; }
    AppIdentityResolver *identityResolver() const { return m_identityResolver; }
    CompositorBackend *backend() const { return m_backend; }

    Q_INVOKABLE void step(int direction);
    Q_INVOKABLE void preview(int index);
    Q_INVOKABLE void commit();
    Q_INVOKABLE void commitIndex(int index);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void show();
    Q_INVOKABLE void hide();
    Q_INVOKABLE void reloadWindows();

    void setSelectedIndex(int index);

    QString buildStatusJson() const;

signals:
    void openChanged();
    void surfaceVisibleChanged();
    void windowCountChanged();
    void selectedIndexChanged();
    void stateChanged();
    void focusRequested();
    void closed();

private slots:
    void onSnapshotReady(RequestToken token, const WindowSnapshot &snapshot);
    void onIdentityResolved(const QString &address, const AppIdentity &identity);
    void onActivationFinished(ActivationToken token, ActivationResult result);
    void onBackendStateChanged(BackendState state);

private:
    void setState(State s);
    void requestOpeningSnapshot(quint64 expectedGeneration);
    void onLiveSnapshotChanged(const WindowSnapshot &snapshot);
    void applySnapshot(const WindowSnapshot &snapshot, quint64 expectedGeneration);
    void resolveIconsForWindows(const QVector<WindowInfo> &windows, quint64 expectedGeneration);
    void finishOpening(quint64 expectedGeneration);
    void doCommitForGeneration(quint64 expectedGeneration);
    void onCommitComplete(bool success, const QString &error);
    void timerEvent(QTimerEvent *event) override;
    void cleanup();

    AltTabPolicyState *m_policyState = nullptr;
    bool m_surfaceVisible = false;
    int m_selectedIndex = -1;

    quint64 m_activationRequestGen = 0;
    ActivationResult m_lastActivationResult;
    // Ticket for the active Qt timer; Rust checks it against the owned session generation.
    quint64 m_timeoutGeneration = 0;

    AltTabWindowModel m_model;
    CompositorBackend *m_backend;
    AppIdentityResolver *m_identityResolver;
    QBasicTimer m_snapshotTimeout;
};
