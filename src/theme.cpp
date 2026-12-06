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

namespace {
double relativeLuminance(const QColor &c) {
    auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
}

double wcagContrast(const QColor &fg, const QColor &bg) {
    const double l1 = relativeLuminance(fg);
    const double l2 = relativeLuminance(bg);
    const double lighter = std::max(l1, l2);
    const double darker = std::min(l1, l2);
    return (lighter + 0.05) / (darker + 0.05);
}
} // namespace

QString Theme::readAccent(const QString &path) {
    const QVariantMap colors = readColors(path);
    return colors.value("accent", "#FFD60A").toString();
}

QVariantMap Theme::readColors(const QString &path) {
    QVariantMap result;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return result;

    const QString content = QString::fromUtf8(file.readAll());
    const QRegularExpression hexRe(R"re(^\s*([a-zA-Z0-9_]+)\s*=\s*["'](#[0-9a-fA-F]{6})["'])re",
                                   QRegularExpression::MultilineOption);
    auto it = hexRe.globalMatch(content);
    while (it.hasNext()) {
        const auto m = it.next();
        result.insert(m.captured(1), m.captured(2));
    }

    const QRegularExpression modeRe(R"re(^\s*mode\s*=\s*["'](dark|light)["'])re",
                                    QRegularExpression::MultilineOption);
    const auto modeMatch = modeRe.match(content);
    if (modeMatch.hasMatch())
        result.insert("mode", modeMatch.captured(1));

    return result;
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QString Theme::accentForeground() const {
    return foregroundFor(m_accent);
}

QString Theme::foregroundFor(const QString &bgHex) const {
    const QColor c(bgHex);
    return relativeLuminance(c) > 0.179 ? "black" : "white";
}

double Theme::contrastRatio(const QString &fgHex, const QString &bgHex) const {
    const QColor fg(fgHex);
    const QColor bg(bgHex);
    if (!fg.isValid() || !bg.isValid())
        return 1.0;
    return wcagContrast(fg, bg);
}

QString Theme::ensureContrast(const QString &fgHex, const QString &bgHex, double minRatio) const {
    const QColor fg(fgHex);
    const QColor bg(bgHex);
    if (!fg.isValid() || !bg.isValid())
        return fgHex;
    if (wcagContrast(fg, bg) >= minRatio)
        return fg.name(QColor::HexRgb);

    const bool bgIsDark = relativeLuminance(bg) < 0.179;
    const QColor target = bgIsDark ? QColor(255, 255, 255) : QColor(0, 0, 0);

    double lo = 0.0;
    double hi = 1.0;
    QColor best = target;
    for (int i = 0; i < 16; ++i) {
        const double mid = 0.5 * (lo + hi);
        const QColor rawCandidate = QColor::fromRgbF(
            fg.redF() * (1.0 - mid) + target.redF() * mid,
            fg.greenF() * (1.0 - mid) + target.greenF() * mid,
            fg.blueF() * (1.0 - mid) + target.blueF() * mid);
        const QColor candidate(rawCandidate.name(QColor::HexRgb));
        if (wcagContrast(candidate, bg) >= minRatio) {
            best = candidate;
            hi = mid;
        } else {
            lo = mid;
        }
    }
    return best.name(QColor::HexRgb);
}

QString Theme::mixColors(const QString &colorAHex, const QString &colorBHex, double weightA) const {
    const QColor a(colorAHex);
    const QColor b(colorBHex);
    if (!a.isValid())
        return b.isValid() ? b.name(QColor::HexRgb) : colorBHex;
    if (!b.isValid())
        return a.name(QColor::HexRgb);
    const double w = std::clamp(weightA, 0.0, 1.0);
    const QColor mixed = QColor::fromRgbF(
        a.redF() * w + b.redF() * (1.0 - w),
        a.greenF() * w + b.greenF() * (1.0 - w),
        a.blueF() * w + b.blueF() * (1.0 - w));
    return mixed.name(QColor::HexRgb);
}

QString Theme::withAlpha(const QString &hex, double alpha) const {
    QColor c(hex);
    if (!c.isValid())
        return hex;
    c.setAlphaF(std::clamp(alpha, 0.0, 1.0));
    return c.name(QColor::HexArgb);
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

    const QVariantMap colors = readColors(m_directory + "/theme/colors.toml");
    auto pick = [&](const QString &key, const QString &fallback) {
        return colors.value(key, fallback).toString();
    };

    const QString accent = pick("accent", "#FFD60A");
    const QString background = pick("background", "#1e1e2e");
    const QString darkBackground = pick("dark_background", "#171723");
    const QString darkerBackground = pick("darker_background", "#0f0f17");
    const QString selection = pick("selection", "#353543");
    const QString foreground = pick("foreground", "#cdd6f4");
    const QString darkForeground = pick("dark_foreground", "#9aa1b7");
    const QString brightForeground = pick("bright_foreground", "#dae0f7");
    const QString red = pick("red", "#f38ba8");
    const QString yellow = pick("yellow", "#f9e2af");
    const QString green = pick("green", "#a6e3a1");
    const QString blue = pick("blue", "#89b4fa");
    const QString mode = pick("mode", "dark");

    if (accent != m_accent || background != m_background || darkBackground != m_darkBackground
        || darkerBackground != m_darkerBackground || selection != m_selection
        || foreground != m_foreground || darkForeground != m_darkForeground
        || brightForeground != m_brightForeground || red != m_red || yellow != m_yellow
        || green != m_green || blue != m_blue || mode != m_mode) {
        m_accent = accent;
        m_background = background;
        m_darkBackground = darkBackground;
        m_darkerBackground = darkerBackground;
        m_selection = selection;
        m_foreground = foreground;
        m_darkForeground = darkForeground;
        m_brightForeground = brightForeground;
        m_red = red;
        m_yellow = yellow;
        m_green = green;
        m_blue = blue;
        m_mode = mode;
        emit changed();
    }
}
