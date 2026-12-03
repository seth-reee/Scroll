#include "theme.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {
QColor blendColors(const QColor &a, const QColor &b, qreal ratio) {
    const qreal inv = 1.0 - ratio;
    return QColor::fromRgbF(
        a.redF() * ratio + b.redF() * inv,
        a.greenF() * ratio + b.greenF() * inv,
        a.blueF() * ratio + b.blueF() * inv);
}
}

Theme::Theme(QObject *parent, const QString &stateDir) : QObject(parent), m_stateDir(stateDir) {
    const auto onThemeChanged = [this] {
        reload();
        watchFiles(); // Atomic Omarchy theme replacement removes the old watch.
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, onThemeChanged);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, onThemeChanged);
    reload();
    watchFiles();
}

QString Theme::stateBaseDir() const {
    if (!m_stateDir.isEmpty()) return m_stateDir;
    const QString envDir = qEnvironmentVariable("SCROLL_THEME_DIR");
    if (!envDir.isEmpty()) return envDir;
    return QStandardPaths::writableLocation(QStandardPaths::HomeLocation)
        + "/.local/state/omarchy/current";
}

QString Theme::statePath(const QString &file) const {
    const QString base = stateBaseDir();
    if (file.isEmpty()) return base;
    return base + "/" + file;
}

void Theme::watchFiles() {
    const QStringList wantedFiles{
        statePath("theme/colors.toml"),
        statePath("colors.toml"),
        statePath("theme.name"),
    };
    const QStringList watchedFiles = m_watcher.files();
    for (const auto &path : wantedFiles)
        if (QFile::exists(path) && !watchedFiles.contains(path)) m_watcher.addPath(path);

    const QStringList wantedDirs{stateBaseDir(), statePath("theme")};
    const QStringList watchedDirs = m_watcher.directories();
    for (const auto &dir : wantedDirs)
        if (QDir(dir).exists() && !watchedDirs.contains(dir)) m_watcher.addPath(dir);
}

void Theme::reload() {
    m_background = QColor("#121212");
    m_panel = QColor("#0d0d0d");
    m_surface = QColor("#1e1e1e");
    m_foreground = QColor("#bebebe");
    m_mutedForeground = QColor("#555555");
    m_accent = QColor("#e68e0d");
    m_selection = QColor("#2a2a2a");
    m_name = QStringLiteral("Omarchy");

    QString colorsPath = statePath("theme/colors.toml");
    if (!QFile::exists(colorsPath)) colorsPath = statePath("colors.toml");

    QFile colors(colorsPath);
    if (colors.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString data = QString::fromUtf8(colors.readAll());
        const auto colorFor = [&data](const QString &key, const QColor &fallback) {
            const QRegularExpression expression("^\\s*" + QRegularExpression::escape(key)
                + "\\s*=\\s*[\"']?(#[0-9a-fA-F]{6})[\"']?", QRegularExpression::MultilineOption);
            const auto match = expression.match(data);
            return match.hasMatch() ? QColor(match.captured(1)) : fallback;
        };
        m_background = colorFor("background", m_background);
        m_foreground = colorFor("foreground", m_foreground);
        m_accent = colorFor("accent", m_accent);
        const bool light = isLight();
        m_panel = colorFor("dark_background", light ? m_background.darker(106) : m_background.darker(125));
        m_surface = colorFor("lighter_background", light ? m_background.darker(112) : m_background.lighter(135));
        m_mutedForeground = colorFor("dark_foreground",
            colorFor("muted", blendColors(m_foreground, m_background, 0.55)));
        m_selection = colorFor("selection",
            colorFor("selection_background", blendColors(m_accent, m_background, 0.30)));
    }
    QFile nameFile(statePath("theme.name"));
    if (nameFile.open(QIODevice::ReadOnly | QIODevice::Text)) m_name = QString::fromUtf8(nameFile.readAll()).trimmed();
    emit changed();
}
