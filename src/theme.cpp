// Theme watching follows Omacut (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QProcess>
#include <algorithm>
#include <cmath>

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Corners follow Hyprland's effective rounding, which themes and personal
    // overrides can both set, so ask hyprctl rather than reading its config.
    // Without Hyprland the corners stay sharp, like Omarchy's default.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
              : directory.isEmpty() && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
                  ? QStandardPaths::findExecutable("hyprctl") : QString();
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value("int");
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble() || value.toInt(-1) < 0)
            return;
        if (value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
    });
    m_roundingPoll.setInterval(1000);
    connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::refreshRounding);
    if (!m_hyprctl.isEmpty())
        m_roundingPoll.start();
    reload();
}

Theme::~Theme() {
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding() {
    if (m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingProcess.start(m_hyprctl, {"-j", "getoption", "decoration:rounding"});
    m_roundingTimeout.start();
}

QString Theme::readAccent(const QString &path) {
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const QRegularExpression expression(R"re(^\s*accent\s*=\s*["'](#[0-9a-fA-F]{6})["'])re",
                                            QRegularExpression::MultilineOption);
        const auto match = expression.match(QString::fromUtf8(file.readAll()));
        if (match.hasMatch())
            return match.captured(1);
    }
    return "#FFD60A";
}

// Falls back to a neutral dark palette so the app reads well without Omarchy.
QVariantMap Theme::readColors(const QString &path) {
    QVariantMap colors{{"background", "#1c1c1e"}, {"dark_background", "#161618"},
                       {"lighter_background", "#2c2c2e"}, {"foreground", "#f5f5f7"},
                       {"dark_foreground", "#98989d"}, {"muted", "#8e8e93"}, {"selection", "#3a3a3c"},
                       {"red", "#ff5f4a"}, {"green", "#7ed491"}, {"yellow", "#ffc27a"}, {"blue", "#8fb8de"},
                       {"cyan", "#a6dcef"}, {"magenta", "#ff8fa3"}};
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const QRegularExpression expression(R"re(^\s*([a-z_0-9]+)\s*=\s*["'](#[0-9a-fA-F]{6})["'])re",
                                            QRegularExpression::MultilineOption);
        auto it = expression.globalMatch(QString::fromUtf8(file.readAll()));
        while (it.hasNext()) {
            const auto m = it.next();
            colors.insert(m.captured(1), m.captured(2));
        }
    }
    return colors;
}

QHash<QString, QString> Theme::readToml(const QString &path) {
    QHash<QString, QString> values;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return values;
    QString section;
    static const QRegularExpression header(R"(^\s*\[([^\]]+)\]\s*$)");
    static const QRegularExpression pair(R"re(^\s*([A-Za-z0-9_-]+)\s*=\s*("([^"]*)"|'([^']*)'|([^#]*)))re");
    for (const QString &line : QString::fromUtf8(file.readAll()).split('\n')) {
        if (const auto m = header.match(line); m.hasMatch()) {
            section = m.captured(1).trimmed();
            continue;
        }
        if (const auto m = pair.match(line); m.hasMatch()) {
            const QString value = !m.captured(3).isNull() ? m.captured(3)
                                : !m.captured(4).isNull() ? m.captured(4) : m.captured(5).trimmed();
            values.insert(section + "." + m.captured(1), value);
        }
    }
    return values;
}

// Asked of fontconfig, like `omarchy font current`, so the app shows the
// family the rest of the desktop uses.
QString Theme::resolveMonospace() {
    QProcess fc;
    fc.start("fc-match", {"monospace", "-f", "%{family}"});
    if (!fc.waitForFinished(1500) || fc.exitCode() != 0)
        return "monospace";
    const QString family = QString::fromUtf8(fc.readAllStandardOutput()).section(',', 0, 0).trimmed();
    return family.isEmpty() ? QStringLiteral("monospace") : family;
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QString Theme::accentForeground() const {
    const QColor c(m_accent);
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    const double luminance = .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
    return luminance > .179 ? "black" : "white";
}

void Theme::reload() {
    refreshRounding();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    // A theme switch replaces symlinks and files, so watch the parents too and
    // re-arm after every change. Watching the nearest existing ancestor means
    // installing Omarchy later works without restarting the app.
    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory,
                           m_directory + "/theme", m_directory + "/theme/colors.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    // `omarchy font set` rewrites fontconfig's file, so watch it as well.
    const QString fontconfig = QDir::homePath() + "/.config/fontconfig";
    for (const auto &path : {fontconfig, fontconfig + "/fonts.conf", m_directory + "/theme/shell.toml"})
        if (QFileInfo::exists(path) && !m_watcher.files().contains(path) && !m_watcher.directories().contains(path))
            m_watcher.addPath(path);
    m_fontFamily = resolveMonospace();
    const auto shell = readToml(m_directory + "/theme/shell.toml");
    m_fontBase = std::max(6, shell.value("font.base-size", "12").toInt());
    m_spacing = shell.value("spacing.scale", "1.0").toDouble();
    if (m_spacing <= 0)
        m_spacing = 1.0;
    m_spacingWithFont = shell.value("spacing.scale-with-font", "true") != "false";
    m_alpha.clear();
    for (const auto &key : {"normal-fill-alpha", "hover-cursor-fill-alpha", "selected-fill-alpha", "pressed-fill-alpha",
                            "normal-border-alpha", "hover-cursor-border-alpha"}) {
        bool ok = false;
        const double v = shell.value(QString("controls.") + key).toDouble(&ok);
        if (ok)
            m_alpha.insert(key, std::clamp(v, 0.0, 1.0));
    }
    // A Hyprland border can be a gradient ("rgba(..) rgba(..) 45deg"); the
    // first colour stands in for it.
    static const QRegularExpression firstColor(R"((#[0-9a-fA-F]{6,8}|rgba?\([^)]*\)))");
    const auto border = firstColor.match(shell.value("hyprland.active-border"));
    m_activeBorder.clear();
    if (border.hasMatch()) {
        const QString token = border.captured(1);
        const QColor color = QColor::fromString(token.startsWith("rgba(") ? "#" + token.mid(5, 6) : token);
        if (color.isValid())
            m_activeBorder = color.name();
    }
    emit changed();

    const auto accent = readAccent(m_directory + "/theme/colors.toml");
    const auto colors = readColors(m_directory + "/theme/colors.toml");
    if (accent != m_accent || colors != m_colors) {
        m_accent = accent;
        m_colors = colors;
        emit changed();
    }
}
