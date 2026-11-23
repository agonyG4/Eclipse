#pragma once

#include "system/SystemServiceState.hpp"
#include "system/audio/AudioBackend.hpp"

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <memory>

namespace Astrea::System {

class AudioOutputModel;

class AudioService final : public QObject {
    Q_OBJECT
    Q_PROPERTY(SystemServiceState state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool available READ available NOTIFY healthChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY healthChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(double volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY mutedChanged)
    Q_PROPERTY(bool defaultStateAvailable READ defaultStateAvailable NOTIFY defaultStateAvailableChanged)
    Q_PROPERTY(AudioOutputModel *outputsModel READ outputsModel CONSTANT)
    Q_PROPERTY(AudioOutputModel *inputsModel READ inputsModel CONSTANT)
    Q_PROPERTY(double inputVolume READ inputVolume NOTIFY inputVolumeChanged)
    Q_PROPERTY(bool inputMuted READ inputMuted NOTIFY inputMutedChanged)
    Q_PROPERTY(bool inputStateAvailable READ inputStateAvailable NOTIFY inputStateAvailableChanged)
    Q_PROPERTY(bool microphoneInUse READ microphoneInUse NOTIFY microphoneInUseChanged)
    Q_PROPERTY(double inputPeak READ inputPeak NOTIFY inputPeakChanged)

public:
    explicit AudioService(std::unique_ptr<AudioBackend> backend = {}, QObject *parent = nullptr);
    ~AudioService() override;

    SystemServiceState state() const { return m_state; }
    bool available() const { return m_available; }
    bool ready() const { return m_ready; }
    QString errorString() const { return m_errorString; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    bool defaultStateAvailable() const { return m_defaultStateAvailable; }
    AudioOutputModel *outputsModel() const { return m_outputsModel; }
    AudioOutputModel *inputsModel() const { return m_inputsModel; }
    double inputVolume() const { return m_inputVolume; }
    bool inputMuted() const { return m_inputMuted; }
    bool inputStateAvailable() const { return m_inputStateAvailable; }
    bool microphoneInUse() const { return m_microphoneInUse; }
    double inputPeak() const { return m_inputPeak; }

    bool start();
    void stop();
    Q_INVOKABLE bool setVolume(double percent);
    Q_INVOKABLE void adjustVolume(double deltaPercent);
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE bool setDefaultOutput(quint32 nodeId);
    Q_INVOKABLE bool setDefaultInput(quint32 nodeId);
    Q_INVOKABLE bool setInputVolume(double percent);
    Q_INVOKABLE void setInputMuted(bool muted);
    Q_INVOKABLE void setInputMeterActive(QObject *owner, bool active);
    QJsonObject healthJson() const;

    static double uiPercentToLinear(double percent);
    static double linearToUiPercent(double linear);

signals:
    void stateChanged();
    void healthChanged();
    void errorStringChanged();
    void volumeChanged();
    void mutedChanged();
    void defaultStateAvailableChanged();
    void inputVolumeChanged();
    void inputMutedChanged();
    void inputStateAvailableChanged();
    void microphoneInUseChanged();
    void inputPeakChanged();

private:
    void setState(SystemServiceState state);
    void setErrorString(const QString &errorString);
    void setMicrophoneInUse(bool inUse);
    void removeInputMeterOwner(QObject *owner);
    void syncInputMeter();
    void setInputPeak(double peak);
    void applyOutputs(QVector<AudioOutput> outputs, quint32 defaultNodeId);
    void applyDefaultState(bool available, bool ready, const QString &errorString);
    AudioBackend::Callbacks callbacksForGeneration(quint64 generation, quint64 attemptGeneration);
    void startBackend();
    void scheduleReconnect();

    std::unique_ptr<AudioBackend> m_backend;
    AudioOutputModel *m_outputsModel = nullptr;
    AudioOutputModel *m_inputsModel = nullptr;
    double m_inputVolume = 100.0;
    bool m_inputMuted = false;
    bool m_inputStateAvailable = false;
    bool m_microphoneInUse = false;
    double m_inputPeak = 0;
    QSet<QObject *> m_inputMeterOwners;
    QTimer m_inputMeterTimer;
    quint32 m_defaultInputId = 0;
    SystemServiceState m_state = SystemServiceState::Stopped;
    bool m_available = false;
    bool m_ready = false;
    QString m_errorString;
    double m_volume = 100.0;
    bool m_muted = false;
    bool m_defaultStateAvailable = false;
    quint64 m_generation = 0;
    quint64 m_attemptGeneration = 0;
    quint32 m_defaultNodeId = 0;
    bool m_wantsRunning = false;
    int m_reconnectAttempt = 0;
    QTimer m_reconnectTimer;
};

} // namespace Astrea::System
