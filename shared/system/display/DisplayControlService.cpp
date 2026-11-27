#include "system/display/DisplayControlService.hpp"

#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>

#include <functional>
#include <memory>

namespace Astrea::System {

namespace {

using Completion = std::function<void(bool ok, const QByteArray &output, const QString &error)>;

QString toolFromEnvironment(const char *variable, const char *fallback)
{
    const QString value = qEnvironmentVariable(variable).trimmed();
    return value.isEmpty() ? QString::fromLatin1(fallback) : value;
}

QString firstLine(const QByteArray &bytes)
{
    const QString text = QString::fromUtf8(bytes).trimmed();
    const qsizetype newline = text.indexOf(QLatin1Char('\n'));
    return newline < 0 ? text : text.left(newline).trimmed();
}

// Runs one command and reports exactly once, whether it fails to start,
// crashes or exits.
QProcess *runCommand(QObject *owner, const QString &program, const QStringList &arguments,
                     Completion completion)
{
    auto *process = new QProcess(owner);
    auto reported = std::make_shared<bool>(false);
    auto report = [process, reported, completion = std::move(completion)](
                      bool ok, const QByteArray &output, const QString &error) {
        if (*reported)
            return;
        *reported = true;
        process->deleteLater();
        completion(ok, output, error);
    };
    QObject::connect(process, &QProcess::finished, owner,
                     [process, report](int exitCode, QProcess::ExitStatus status) {
        const QByteArray output = process->readAllStandardOutput();
        if (status != QProcess::NormalExit || exitCode != 0) {
            QString error = firstLine(process->readAllStandardError());
            if (error.isEmpty())
                error = firstLine(output);
            if (error.isEmpty())
                error = QStringLiteral("%1 exited with status %2")
                            .arg(process->program()).arg(exitCode);
            report(false, output, error);
            return;
        }
        report(true, output, {});
    });
    QObject::connect(process, &QProcess::errorOccurred, owner,
                     [process, report](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            report(false, {}, QStringLiteral("%1 is not installed").arg(process->program()));
    });
    process->start(program, arguments, QIODevice::ReadOnly);
    return process;
}

} // namespace

DisplayControlService::DisplayControlService(QObject *parent)
    : QObject(parent)
    , m_ddcutil(toolFromEnvironment("ASTREA_DDCUTIL", "ddcutil"))
    , m_astreactl(toolFromEnvironment("ASTREA_ASTREACTL", "astreactl"))
{
}

DisplayControlService::~DisplayControlService()
{
    for (QProcess *process : {m_detectProcess.data(), m_readProcess.data(),
                              m_writeProcess.data(), m_vrrProcess.data()}) {
        if (!process)
            continue;
        process->disconnect();
        process->kill();
        process->waitForFinished(200);
    }
}

QString DisplayControlService::brightnessConnector() const
{
    const Monitor *monitor = targetMonitor();
    return monitor ? monitor->connector : QString();
}

QStringList DisplayControlService::brightnessConnectors() const
{
    QStringList connectors;
    for (const Monitor &monitor : m_monitors)
        connectors.append(monitor.connector);
    return connectors;
}

void DisplayControlService::setTargetConnector(const QString &connector)
{
    if (m_targetConnector == connector)
        return;
    m_targetConnector = connector;
    emit targetConnectorChanged();
    // The level shown belongs to the previous display until it is re-read.
    m_brightnessReady = false;
    m_brightnessAvailable = targetMonitor() != nullptr;
    emit brightnessChanged();
    if (m_detected && m_brightnessAvailable)
        startRead();
}

const DisplayControlService::Monitor *DisplayControlService::targetMonitor() const
{
    if (m_monitors.isEmpty())
        return nullptr;
    if (m_targetConnector.isEmpty())
        return &m_monitors.constFirst();
    for (const Monitor &monitor : m_monitors) {
        if (monitor.connector == m_targetConnector)
            return &monitor;
    }
    return nullptr;
}

void DisplayControlService::refresh()
{
    refreshBrightness();
    refreshVrr();
}

void DisplayControlService::refreshBrightness()
{
    if (!m_detected) {
        m_readAfterDetect = true;
        startDetect();
        return;
    }
    startRead();
}

void DisplayControlService::startDetect()
{
    if (m_detectProcess)
        return;
    m_detectProcess = runCommand(this, m_ddcutil, {QStringLiteral("detect"), QStringLiteral("--terse")},
                                 [this](bool ok, const QByteArray &output, const QString &error) {
        m_detectProcess.clear();
        if (!ok) {
            m_monitors.clear();
            m_brightnessAvailable = false;
            m_brightnessReady = false;
            setBrightnessError(error);
            return;
        }
        m_monitors = parseDetect(QString::fromUtf8(output));
        m_detected = true;
        m_brightnessAvailable = targetMonitor() != nullptr;
        if (m_monitors.isEmpty())
            setBrightnessError(QStringLiteral("No display answers DDC/CI"));
        else
            emit brightnessChanged();
        if (m_readAfterDetect && m_brightnessAvailable) {
            m_readAfterDetect = false;
            startRead();
        }
    });
}

void DisplayControlService::startRead()
{
    const Monitor *monitor = targetMonitor();
    // A write in flight already defines the level; a read would only race it.
    if (!monitor || m_readProcess || m_writeProcess)
        return;
    const QString connector = monitor->connector;
    m_readProcess = runCommand(this, m_ddcutil,
        {QStringLiteral("--bus"), QString::number(monitor->bus), QStringLiteral("getvcp"),
         QStringLiteral("10"), QStringLiteral("--terse")},
        [this, connector](bool ok, const QByteArray &output, const QString &error) {
        m_readProcess.clear();
        if (brightnessConnector() != connector)
            return; // The target changed while reading.
        if (!ok) {
            // The monitor may have been unplugged or renumbered: detect again
            // on the next refresh.
            m_detected = false;
            m_brightnessReady = false;
            setBrightnessError(error);
            return;
        }
        const auto [current, maximum] = parseVcp(QString::fromUtf8(output));
        if (current < 0) {
            setBrightnessError(QStringLiteral("Unexpected ddcutil reply"));
            return;
        }
        m_maximum = maximum;
        m_brightness = qBound(0, qRound(current * 100.0 / maximum), 100);
        m_brightnessAvailable = true;
        m_brightnessReady = true;
        m_brightnessError.clear();
        emit brightnessChanged();
    });
}

void DisplayControlService::setBrightness(int percent)
{
    const int next = qBound(0, percent, 100);
    if (!targetMonitor())
        return;
    const bool changed = next != m_brightness || !m_brightnessReady;
    m_brightness = next;
    m_brightnessReady = true;
    if (changed)
        emit brightnessChanged();
    if (m_readProcess) {
        // The user's value wins over a level that is still being read.
        QProcess *read = m_readProcess.data();
        m_readProcess.clear();
        read->disconnect();
        read->kill();
        read->deleteLater();
    }
    if (m_writeProcess) {
        m_pendingWrite = next;
        return;
    }
    startWrite(next);
}

void DisplayControlService::adjustBrightness(int delta)
{
    setBrightness(m_brightness + delta);
}

void DisplayControlService::startWrite(int percent)
{
    const Monitor *monitor = targetMonitor();
    if (!monitor)
        return;
    const int raw = qBound(0, qRound(percent * m_maximum / 100.0), m_maximum);
    m_writeProcess = runCommand(this, m_ddcutil,
        {QStringLiteral("--bus"), QString::number(monitor->bus), QStringLiteral("setvcp"),
         QStringLiteral("10"), QString::number(raw), QStringLiteral("--noverify"),
         QStringLiteral("--sleep-multiplier=0.05")},
        [this](bool ok, const QByteArray &, const QString &error) {
        m_writeProcess.clear();
        if (!ok)
            setBrightnessError(error);
        else if (!m_brightnessError.isEmpty())
            setBrightnessError({});
        finishWrite();
    });
}

void DisplayControlService::finishWrite()
{
    if (m_pendingWrite < 0)
        return;
    const int next = m_pendingWrite;
    m_pendingWrite = -1;
    startWrite(next);
}

void DisplayControlService::setBrightnessError(const QString &message)
{
    m_brightnessError = message;
    emit brightnessChanged();
}

void DisplayControlService::refreshVrr()
{
    startVrr({QStringLiteral("--json"), QStringLiteral("vrr"), QStringLiteral("get")});
}

void DisplayControlService::setVrrPolicy(const QString &policy)
{
    const QString next = normalizedVrrPolicy(policy);
    if (next.isEmpty())
        return;
    if (m_vrrPolicy != next) {
        m_vrrPolicy = next;
        if (next != QStringLiteral("off"))
            m_lastOnPolicy = next;
        emit vrrChanged();
    }
    startVrr({QStringLiteral("--json"), QStringLiteral("vrr"), QStringLiteral("set"), next});
}

void DisplayControlService::setVrrEnabled(bool enabled)
{
    setVrrPolicy(enabled ? m_lastOnPolicy : QStringLiteral("off"));
}

void DisplayControlService::startVrr(const QStringList &arguments)
{
    if (m_vrrProcess) {
        // Only the newest request matters; a later get never overrides a set.
        if (m_pendingVrr.size() < 4 || arguments.size() >= 4)
            m_pendingVrr = arguments;
        return;
    }
    const bool isSet = arguments.size() >= 4;
    m_vrrProcess = runCommand(this, m_astreactl, arguments,
                              [this, isSet](bool ok, const QByteArray &output, const QString &error) {
        m_vrrProcess.clear();
        if (ok) {
            applyVrrSnapshot(output);
        } else {
            setVrrError(error);
            if (!isSet && m_vrrAvailable) {
                m_vrrAvailable = false;
                emit vrrChanged();
            }
        }
        if (!m_pendingVrr.isEmpty()) {
            const QStringList next = m_pendingVrr;
            m_pendingVrr.clear();
            startVrr(next);
        } else if (!ok && isSet) {
            // Show the policy the compositor really runs.
            refreshVrr();
        } else {
            emit vrrChanged();
        }
    });
    emit vrrChanged();
}

void DisplayControlService::applyVrrSnapshot(const QByteArray &json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json.trimmed());
    const QString policy = document.isObject()
        ? normalizedVrrPolicy(document.object().value(QStringLiteral("policy")).toString())
        : QString();
    if (policy.isEmpty()) {
        setVrrError(QStringLiteral("Typhon returned no VRR policy"));
        return;
    }
    m_vrrAvailable = true;
    m_vrrError.clear();
    // A queued set keeps the optimistic value until it is answered.
    if (m_pendingVrr.size() < 4)
        m_vrrPolicy = policy;
    if (policy != QStringLiteral("off"))
        m_lastOnPolicy = policy;
    emit vrrChanged();
}

void DisplayControlService::setVrrError(const QString &message)
{
    m_vrrError = message;
    emit vrrChanged();
}

QList<DisplayControlService::Monitor> DisplayControlService::parseDetect(const QString &output)
{
    static const QRegularExpression busPattern(QStringLiteral("/dev/i2c-(\\d+)"));
    static const QRegularExpression cardPrefix(QStringLiteral("^card\\d+-"));
    QList<Monitor> monitors;
    bool inValidDisplay = false;
    Monitor current;
    const auto flush = [&] {
        if (inValidDisplay && current.bus >= 0)
            monitors.append(current);
        current = {};
    };
    for (const QString &rawLine : output.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;
        if (!rawLine.startsWith(QLatin1Char(' ')) && !rawLine.startsWith(QLatin1Char('\t'))) {
            flush();
            // "Display 1" is usable; "Invalid display" and "Phantom display"
            // are not.
            inValidDisplay = line.startsWith(QStringLiteral("Display "));
            continue;
        }
        if (!inValidDisplay)
            continue;
        if (line.startsWith(QStringLiteral("I2C bus:"))) {
            const auto match = busPattern.match(line);
            if (match.hasMatch())
                current.bus = match.captured(1).toInt();
        } else if (line.startsWith(QStringLiteral("DRM connector:"))) {
            QString connector = line.mid(line.indexOf(QLatin1Char(':')) + 1).trimmed();
            connector.remove(cardPrefix);
            current.connector = connector;
        }
    }
    flush();
    return monitors;
}

QPair<int, int> DisplayControlService::parseVcp(const QString &output)
{
    for (const QString &line : output.split(QLatin1Char('\n'))) {
        const QStringList parts = line.simplified().split(QLatin1Char(' '));
        if (parts.size() >= 5 && parts.at(0) == QStringLiteral("VCP")
            && parts.at(1).compare(QStringLiteral("10"), Qt::CaseInsensitive) == 0
            && parts.at(2) == QStringLiteral("C")) {
            bool currentOk = false;
            bool maximumOk = false;
            const int current = parts.at(3).toInt(&currentOk);
            const int maximum = parts.at(4).toInt(&maximumOk);
            if (currentOk && maximumOk && maximum > 0 && current >= 0)
                return {qMin(current, maximum), maximum};
        }
    }
    return {-1, -1};
}

QString DisplayControlService::normalizedVrrPolicy(const QString &policy)
{
    const QString value = policy.trimmed().toLower();
    if (value == QStringLiteral("off") || value == QStringLiteral("auto")
        || value == QStringLiteral("on"))
        return value;
    return {};
}

} // namespace Astrea::System
