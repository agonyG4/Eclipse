#pragma once

#include <QObject>
#include <memory>

namespace Astrea::System { class DisplayControlService; }

class AstreaIconProvider;
class QGuiApplication;
class QQmlApplicationEngine;
class SettingsController;
class SettingsTranslationController;
class ThemeController;

class SettingsApplication final : public QObject {
    Q_OBJECT

public:
    explicit SettingsApplication(QGuiApplication &app);
    ~SettingsApplication() override;
    int run();

private:
    bool initializeQml();

    QGuiApplication &m_app;
    std::unique_ptr<SettingsController> m_controller;
    std::unique_ptr<SettingsTranslationController> m_translationController;
    std::unique_ptr<ThemeController> m_themeController;
    std::unique_ptr<Astrea::System::DisplayControlService> m_displayControls;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    AstreaIconProvider *m_iconProvider = nullptr;
};
