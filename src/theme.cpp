#include "theme.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtMath>

namespace {
QColor blendColors(const QColor &a, const QColor &b, qreal ratio) {
    const qreal inv = 1.0 - ratio;
    return QColor::fromRgbF(
        a.redF() * ratio + b.redF() * inv,
        a.greenF() * ratio + b.greenF() * inv,
        a.blueF() * ratio + b.blueF() * inv);
}

qreal relativeLuminance(const QColor &c) {
    const auto lin = [](qreal ch) {
        return ch <= 0.03928 ? ch / 12.92 : qPow((ch + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}

qreal contrastRatio(const QColor &a, const QColor &b) {
    const qreal la = relativeLuminance(a);
    const qreal lb = relativeLuminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}

QColor bestContrastColor(const QColor &bg, const QList<QColor> &candidates) {
    QColor best = candidates.first();
    qreal bestRatio = -1.0;
    for (const QColor &c : candidates) {
        if (!c.isValid()) continue;
        const qreal ratio = contrastRatio(c, bg);
        if (ratio > bestRatio) {
            bestRatio = ratio;
            best = c;
        }
    }
    return best;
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
    m_border = QColor("#333333");
    m_foreground = QColor("#bebebe");
    m_mutedForeground = QColor("#555555");
    m_disabledForeground = QColor("#555555");
    m_accent = QColor("#e68e0d");
    m_selection = QColor("#2a2a2a");
    m_selectionForeground = QColor("#bebebe");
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
        const QColor muted = colorFor("muted", blendColors(m_foreground, m_panel, 0.30));
        const QColor darkFg = colorFor("dark_foreground", QColor());

        m_border = contrastRatio(muted, m_panel) >= 1.4
            ? muted
            : (contrastRatio(m_surface, m_panel) >= 1.4
                ? m_surface
                : blendColors(m_foreground, m_panel, 0.28));

        if (darkFg.isValid() && contrastRatio(darkFg, m_background) >= 2.2) {
            m_mutedForeground = darkFg;
        } else if (contrastRatio(muted, m_background) >= 2.5) {
            m_mutedForeground = muted;
        } else {
            m_mutedForeground = blendColors(m_foreground, m_background, 0.55);
        }

        if (darkFg.isValid() && contrastRatio(darkFg, m_panel) >= 2.4) {
            m_disabledForeground = darkFg;
        } else if (contrastRatio(muted, m_panel) >= 2.4) {
            m_disabledForeground = muted;
        } else {
            m_disabledForeground = blendColors(m_foreground, m_panel, 0.45);
        }

        m_selection = colorFor("selection",
            colorFor("selection_background", blendColors(m_accent, m_background, 0.30)));
        if (contrastRatio(m_selection, m_background) < 1.35) {
            m_selection = blendColors(m_accent, m_background, 0.25);
        }

        const QColor explicitSelFg = colorFor("selection_foreground", QColor());
        if (explicitSelFg.isValid() && contrastRatio(explicitSelFg, m_selection) >= 4.5) {
            m_selectionForeground = explicitSelFg;
        } else if (contrastRatio(m_foreground, m_selection) >= 4.5) {
            m_selectionForeground = m_foreground;
        } else {
            m_selectionForeground = bestContrastColor(m_selection,
                {m_foreground, m_background, QColor("#ffffff"), QColor("#000000")});
        }
    }
    QFile nameFile(statePath("theme.name"));
    if (nameFile.open(QIODevice::ReadOnly | QIODevice::Text)) m_name = QString::fromUtf8(nameFile.readAll()).trimmed();
    emit changed();
}
