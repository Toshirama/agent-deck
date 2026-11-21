#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QHash>
#include <QVariantMap>
#include <cmath>

class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    // Every key="#rrggbb" pair from colors.toml (background, foreground, muted, red...).
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    // Typography follows the Omarchy shell: the system monospace family
    // (fontconfig is the source of truth, `omarchy font set` rewrites it) and
    // the size scale from theme/shell.toml's [font] base-size.
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY changed)
    Q_PROPERTY(int caption READ caption NOTIFY changed)
    Q_PROPERTY(int bodySmall READ bodySmall NOTIFY changed)
    Q_PROPERTY(int body READ body NOTIFY changed)
    Q_PROPERTY(int subtitle READ subtitle NOTIFY changed)
    Q_PROPERTY(int title READ title NOTIFY changed)
    Q_PROPERTY(int heading READ heading NOTIFY changed)
    // Shared spacing scale ([spacing] scale, tracking the font size).
    Q_PROPERTY(double spacing READ spacing NOTIFY changed)
    // Control state tokens from shell.toml [controls]: fills and borders are
    // the foreground at these alphas, exactly as the shell paints them.
    Q_PROPERTY(double normalFill READ normalFill NOTIFY changed)
    Q_PROPERTY(double hoverFill READ hoverFill NOTIFY changed)
    Q_PROPERTY(double selectedFill READ selectedFill NOTIFY changed)
    Q_PROPERTY(double pressedFill READ pressedFill NOTIFY changed)
    Q_PROPERTY(double normalBorder READ normalBorder NOTIFY changed)
    Q_PROPERTY(double hoverBorder READ hoverBorder NOTIFY changed)
    // Popups, notifications and polkit use Hyprland's active border colour.
    Q_PROPERTY(QString activeBorder READ activeBorder NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString accent() const { return m_accent; }
    QString accentForeground() const;
    int radius() const { return m_radius; }
    QVariantMap colors() const { return m_colors; }
    QString fontFamily() const { return m_fontFamily; }
    int caption() const { return px(0.833); }
    int bodySmall() const { return px(0.917); }
    int body() const { return px(1.0); }
    int subtitle() const { return px(1.083); }
    int title() const { return px(1.167); }
    int heading() const { return px(1.333); }
    double spacing() const { return m_spacing * (m_spacingWithFont ? m_fontBase / 12.0 : 1.0); }
    double normalFill() const { return m_alpha.value("normal-fill-alpha", 0.04); }
    double hoverFill() const { return m_alpha.value("hover-cursor-fill-alpha", 0.08); }
    double selectedFill() const { return m_alpha.value("selected-fill-alpha", 0.18); }
    double pressedFill() const { return m_alpha.value("pressed-fill-alpha", 0.22); }
    double normalBorder() const { return m_alpha.value("normal-border-alpha", 0.4); }
    double hoverBorder() const { return m_alpha.value("hover-cursor-border-alpha", 0.25); }
    QString activeBorder() const { return m_activeBorder.isEmpty() ? m_accent : m_activeBorder; }

    static QString readAccent(const QString &path);
    static QVariantMap readColors(const QString &path);
    // "section.key" -> raw value for a flat TOML file like shell.toml.
    static QHash<QString, QString> readToml(const QString &path);
    static QString resolveMonospace();

signals:
    void changed();

private:
    void reload();
    void refreshRounding();

    QString m_directory;
    QString m_accent = "#FFD60A";
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QVariantMap m_colors;
    QString m_fontFamily = "monospace";
    int m_fontBase = 12;
    double m_spacing = 1.0;
    bool m_spacingWithFont = true;
    QHash<QString, double> m_alpha;
    QString m_activeBorder;
    int px(double factor) const { return int(std::lround(m_fontBase * factor)); }
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
};
