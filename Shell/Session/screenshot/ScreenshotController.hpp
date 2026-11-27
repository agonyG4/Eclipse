#pragma once

#include <QImage>
#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QTimer>

#include <cstdint>
#include <functional>

#include "screenshot/ScreenshotConfiguration.hpp"
#include "screenshot/ScreenshotUiBarrier.hpp"

class TyphonScreenCaptureClient;

class ScreenshotController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool visible READ isVisible NOTIFY visibleChanged)
    Q_PROPERTY(QString imageSource READ imageSource NOTIFY imageChanged)
    Q_PROPERTY(ScreenshotIntent intent READ intent NOTIFY intentChanged)
    Q_PROPERTY(QRectF selection READ selection WRITE setSelection NOTIFY selectionChanged)
    Q_PROPERTY(bool selectionImageVisible READ selectionImageVisible NOTIFY selectionImageVisibleChanged)
    Q_PROPERTY(ScreenshotPhase phase READ phase NOTIFY phaseChanged)
    Q_PROPERTY(bool thumbnailVisible READ thumbnailVisible NOTIFY thumbnailVisibleChanged)
    Q_PROPERTY(bool demonstrationActive READ demonstrationActive NOTIFY demonstrationChanged)
    Q_PROPERTY(bool demonstrationStopping READ demonstrationStopping NOTIFY demonstrationStoppingChanged)
    Q_PROPERTY(bool previewVisible READ previewVisible NOTIFY previewVisibleChanged)
    Q_PROPERTY(QRectF thumbnailRect READ thumbnailRect WRITE setThumbnailRect NOTIFY thumbnailRectChanged)
    Q_PROPERTY(int imageWidth READ imageWidth NOTIFY imageChanged)
    Q_PROPERTY(int imageHeight READ imageHeight NOTIFY imageChanged)
    Q_PROPERTY(QString resultPath READ resultPath NOTIFY resultChanged)
    Q_PROPERTY(QString resultUri READ resultUri NOTIFY resultChanged)
    Q_PROPERTY(QByteArray imagePngData READ imagePngData NOTIFY imageChanged)
    Q_PROPERTY(bool thumbnailDragActive READ thumbnailDragActive NOTIFY thumbnailDragActiveChanged)
    Q_PROPERTY(ScreenshotConfiguration *configuration READ configuration CONSTANT)

public:
    enum class ScreenshotIntent {
        QuickFullscreen,
        FrozenRegion,
        LiveRegion,
    };
    Q_ENUM(ScreenshotIntent)

    enum class ScreenshotPhase {
        Idle,
        PreparingCapture,
        WaitingCapture,
        FrozenSelecting,
        LiveSelecting,
        WaitingLiveCapture,
    };
    Q_ENUM(ScreenshotPhase)

    explicit ScreenshotController(TyphonScreenCaptureClient *client, QObject *parent = nullptr,
                                  QString configurationPath = {});

    bool isVisible() const { return m_visible; }
    QString imageSource() const;
    ScreenshotIntent intent() const { return m_intent; }
    QImage image() const;
    QRectF selection() const { return m_selection; }
    bool selectionImageVisible() const { return m_selectionImageVisible; }
    ScreenshotPhase phase() const { return m_phase; }
    bool thumbnailVisible() const { return m_thumbnailVisible; }
    bool demonstrationActive() const { return m_demoActive; }
    bool demonstrationStopping() const { return m_demoStopping; }
    bool previewVisible() const { return m_previewVisible; }
    QRectF thumbnailRect() const { return m_thumbnailRect; }
    int imageWidth() const { return m_resultEvicted ? m_evictedSize.width() : m_image.width(); }
    int imageHeight() const { return m_resultEvicted ? m_evictedSize.height() : m_image.height(); }
    QString resultPath() const { return m_resultPath; }
    QString resultUri() const;
    QByteArray imagePngData() const;
    bool thumbnailDragActive() const { return m_thumbnailDragActive; }
    ScreenshotConfiguration *configuration() const { return m_configuration; }
    QString phaseName() const;
    QString intentName() const;
    bool hasPendingOperation() const { return m_phase != ScreenshotPhase::Idle; }
    int operationDeadlineRemainingMs() const;
    QString lastFailureReason() const { return m_lastFailureReason; }
    QString lastFailureStage() const { return m_lastFailureStage; }
    std::uint64_t rejectedOperationCount() const { return m_rejectedOperationCount; }
    bool captureClientReady() const;

    Q_INVOKABLE bool startQuickCapture();
    Q_INVOKABLE bool startFrozenRegionCapture();
    Q_INVOKABLE bool startLiveRegionCapture();
    Q_INVOKABLE bool capture();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE bool saveSelection();
    Q_INVOKABLE bool finishSelection();
    Q_INVOKABLE void dismissThumbnail();
    bool startDemonstration();
    void stopDemonstration();
    void requestDemonstrationStop();
    Q_INVOKABLE void finishDemonstrationStop();
    void replayDemonstration();
    void renewDemonstration();
    Q_INVOKABLE bool copyScreenshot();
    Q_INVOKABLE void setThumbnailDragActive(bool active);
    Q_INVOKABLE void openPreview();
    Q_INVOKABLE void closePreview();
    Q_INVOKABLE void setOverlaySize(qreal width, qreal height);
    void setSelection(const QRectF &selection);
    void setThumbnailRect(const QRectF &rect);
    void setUiBarrier(ScreenshotUiBarrier *barrier) { m_uiBarrier = barrier; }

signals:
    void visibleChanged();
    void imageChanged();
    void intentChanged();
    void selectionChanged();
    void selectionImageVisibleChanged();
    void phaseChanged();
    void thumbnailVisibleChanged();
    void demonstrationChanged();
    void demonstrationStoppingChanged();
    void previewVisibleChanged();
    void thumbnailRectChanged();
    void resultChanged();
    void thumbnailDragActiveChanged();
    void captureFailed(QString reason);
    void saved(QString path);

private slots:
    void handleCaptureReady(QImage image, std::uint64_t generation,
                            std::uint64_t operationToken);
    void handleCaptureFailed(QString reason, std::uint64_t generation,
                             std::uint64_t operationToken);

private:
    friend class ScreenshotControllerTest;
    friend class ScreenshotOverlayQmlSmokeTest;
    friend class ScreenshotThumbnailQmlTest;
    bool begin(ScreenshotIntent intent);
    void handleUiBarrierFinished(std::uint64_t token, bool success, QString reason);
    void requestCapture(std::uint64_t token);
    void setPhase(ScreenshotPhase phase);
    void setVisible(bool visible);
    void setSelectionImageVisible(bool visible);
    void setThumbnailVisible(bool visible);
    void setPreviewVisible(bool visible);
    void failOperation(const QString &reason, std::uint64_t token,
                       const QString &stage = QStringLiteral("capture"));
    void returnToIdle();
    void armWatchdog(int timeoutMs);
    void disarmWatchdog();
    void handleWatchdogExpired(std::uint64_t operationToken, std::uint64_t watchdogGeneration);
    QRect mappedSelection() const;
    QRect mappedSelection(const QImage &image, const QRectF &selection, qreal width,
                          qreal height) const;
    QString nextOutputPath() const;
    bool persistResult(const QImage &result, std::uint64_t token);
    void scheduleResultRelease();
    void releaseIdleResult();
    void restoreResult();

    TyphonScreenCaptureClient *m_client = nullptr;
    QTimer m_demoLease;
    bool m_demoActive = false;
    bool m_demoStopping = false;
    bool m_demoPending = false;
    std::uint64_t m_demoToken = 0;
    QImage m_demoPreviousImage;
    QByteArray m_demoPreviousPng;
    QString m_demoPreviousPath;
    QSize m_demoPreviousEvictedSize;
    bool m_demoPreviousResultEvicted = false;
    ScreenshotConfiguration *m_configuration = nullptr;
    ScreenshotUiBarrier *m_uiBarrier = nullptr;
    QImage m_image;
    QTimer m_resultReleaseTimer;
    QSize m_evictedSize;
    bool m_resultEvicted = false;
    QRectF m_selection;
    QRectF m_pendingSelection;
    qreal m_overlayWidth = 0.0;
    qreal m_overlayHeight = 0.0;
    qreal m_pendingOverlayWidth = 0.0;
    qreal m_pendingOverlayHeight = 0.0;
    QRectF m_thumbnailRect;
    QString m_resultPath;
    QByteArray m_imagePngData;
    ScreenshotIntent m_intent = ScreenshotIntent::QuickFullscreen;
    ScreenshotPhase m_phase = ScreenshotPhase::Idle;
    std::uint64_t m_operationToken = 0;
    std::uint64_t m_requestGeneration = 0;
    std::uint64_t m_requestOperationToken = 0;
    std::uint64_t m_imageGeneration = 0;
    std::function<bool(std::uint64_t)> m_captureRequest;
    std::uint64_t m_captureGeneration = 0;
    QTimer m_watchdog;
    QMetaObject::Connection m_watchdogConnection;
    QElapsedTimer m_watchdogClock;
    int m_deadlineMs = 0;
    std::uint64_t m_watchdogGeneration = 0;
    int m_uiTimeoutMs = 5000;
    int m_captureTimeoutMs = 15000;
    QString m_lastFailureReason;
    QString m_lastFailureStage;
    std::uint64_t m_rejectedOperationCount = 0;
    bool m_visible = false;
    bool m_selectionImageVisible = false;
    bool m_thumbnailVisible = false;
    bool m_previewVisible = false;
    bool m_thumbnailDragActive = false;
};

using ScreenshotIntent = ScreenshotController::ScreenshotIntent;
using ScreenshotPhase = ScreenshotController::ScreenshotPhase;

Q_DECLARE_METATYPE(ScreenshotController::ScreenshotIntent)
Q_DECLARE_METATYPE(ScreenshotController::ScreenshotPhase)
