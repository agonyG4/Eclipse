#pragma once

#include "core/SpotlightBackend.hpp"
#include "core/SpotlightCatalogSource.hpp"
#include "core/SpotlightControllerPaths.hpp"
#include "core/SpotlightLauncher.hpp"
#include "core/SpotlightResultsModel.hpp"
#include "core/SpotlightWeatherProvider.hpp"

#include <QObject>
#include <QTimer>
#include <QDateTime>
#include <QUrl>
#include <QJsonObject>

class SpotlightController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int closeAnimationMs MEMBER m_closeAnimationMs NOTIFY closeAnimationMsChanged)
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    Q_PROPERTY(bool componentEnabled READ componentEnabled NOTIFY componentEnabledChanged)
    Q_PROPERTY(bool surfaceVisible READ surfaceVisible NOTIFY surfaceVisibleChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(SpotlightResultsModel *resultsModel READ resultsModel CONSTANT)
    Q_PROPERTY(int resultCount READ resultCount NOTIFY resultCountChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY selectedIndexChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily CONSTANT)
    Q_PROPERTY(bool weatherEnabled READ weatherEnabled NOTIFY weatherEnabledChanged)
    Q_PROPERTY(bool weatherReady READ weatherReady NOTIFY weatherChanged)
    Q_PROPERTY(bool weatherLoading READ weatherLoading NOTIFY weatherChanged)
    Q_PROPERTY(int weatherTemp READ weatherTemp NOTIFY weatherChanged)
    Q_PROPERTY(QString weatherCity READ weatherCity NOTIFY weatherChanged)
    Q_PROPERTY(QString weatherCondition READ weatherCondition NOTIFY weatherChanged)
    Q_PROPERTY(QString weatherStatusText READ weatherStatusText NOTIFY weatherChanged)
    Q_PROPERTY(QUrl weatherIconSource READ weatherIconSource NOTIFY weatherChanged)

public:
    explicit SpotlightController(const SpotlightControllerPaths &paths,
                                 SpotlightBackend &backend,
                                 SpotlightLauncher &launcher,
                                 SpotlightWeatherProvider &weather,
                                 SpotlightCatalogSource *catalog = nullptr,
                                 QObject *parent = nullptr);

    bool init(const QString &locale = QStringLiteral("en_US"), QString *errorOut = nullptr);
    bool setLocale(const QString &locale, QString *errorOut = nullptr);

    bool isOpen() const { return m_open; }
    bool componentEnabled() const { return m_componentEnabled; }
    bool surfaceVisible() const { return m_surfaceVisible; }
    QString query() const { return m_query; }
    SpotlightResultsModel *resultsModel() { return &m_results; }
    int resultCount() const { return m_results.resultCount(); }
    int selectedIndex() const { return m_selectedIndex; }
    QString fontFamily() const { return QStringLiteral("sans-serif"); }
    bool weatherEnabled() const { return m_weatherEnabled; }
    bool weatherReady() const { return m_weatherReady; }
    bool weatherLoading() const { return m_weatherLoading; }
    int weatherTemp() const { return m_weatherTemp; }
    QString weatherCity() const { return m_weatherCity; }
    QString weatherCondition() const { return m_weatherCondition; }
    QString weatherStatusText() const { return m_weatherStatusText; }
    QUrl weatherIconSource() const { return m_weatherIconSource; }

    Q_INVOKABLE void show();
    Q_INVOKABLE void close();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void setQuery(const QString &q);
    Q_INVOKABLE void scheduleSearch(const QString &q);
    Q_INVOKABLE void setSelectedIndex(int index);
    Q_INVOKABLE void moveSelection(int delta);
    Q_INVOKABLE void activateCurrent();
    Q_INVOKABLE void launch(int row);
    // A result dragged out of the panel, in surface (output) coordinates. The
    // shell offers it to the Dock; on its own the drag ends with no effect.
    Q_INVOKABLE void beginAppDrag(int row);
    Q_INVOKABLE void moveAppDrag(qreal x, qreal y);
    Q_INVOKABLE void finishAppDrag();
    Q_INVOKABLE void cancelAppDrag();
    Q_INVOKABLE void reloadIndex();
    Q_INVOKABLE void refreshWeather();
    Q_INVOKABLE void ensureConfig();
    QJsonArray watchedDirectories();

    void setGameModeActive(bool active);
    void setComponentEnabled(bool enabled);
    void setWeatherEnabled(bool enabled);
    void applyConfig(const QJsonObject &config);

signals:
    void closeAnimationMsChanged();
    void openChanged();
    void componentEnabledChanged();
    void surfaceVisibleChanged();
    void queryChanged();
    void resultCountChanged();
    void selectedIndexChanged();
    void weatherEnabledChanged();
    void weatherChanged();
    void focusRequested();
    void launchFailed(const QString &error);
    void appDragStarted(const QString &desktopFileName);
    void appDragMoved(qreal x, qreal y);
    void appDragFinished();
    void appDragCanceled();

private slots:
    void runSearch();
    void onLaunchFailed(const QString &desktopId, const QString &error);

private:
    bool m_appDragActive = false;
    void applyWeather(int temperature, const QString &city, const QString &condition);
    void applyWeatherError(const QString &error);
    void clearSearchState();

    SpotlightControllerPaths m_paths;
    SpotlightBackend &m_backend;
    SpotlightLauncher &m_launcher;
    SpotlightWeatherProvider &m_weather;
    SpotlightCatalogSource *m_catalog = nullptr;
    SpotlightResultsModel m_results;

    QTimer m_searchDebounce;
    QTimer m_closeAnimationTimer;
    QTimer m_weatherRefreshTimer;

    bool m_open = false;
    bool m_componentEnabled = true;
    bool m_surfaceVisible = false;
    int m_selectedIndex = -1;
    QString m_query;
    QString m_pendingQuery;

    bool m_weatherEnabled = true;
    bool m_weatherReady = false;
    bool m_weatherLoading = false;
    int m_weatherTemp = 0;
    QString m_weatherCity;
    QString m_weatherCondition;
    QString m_weatherStatusText{QStringLiteral("Loading")};
    QUrl m_weatherIconSource;
    QDateTime m_lastWeatherFetch;

    bool m_gameModeActive = false;
    QString m_locale = QStringLiteral("en_US");

    static constexpr int kSearchDebounceMs = 35;
    static constexpr int kWeatherStaleThresholdSec = 30 * 60;
    static constexpr int kWeatherRefreshIntervalMs = 30 * 60 * 1000;
    int m_closeAnimationMs = 190;
};
