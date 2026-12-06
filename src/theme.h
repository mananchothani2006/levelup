#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>

class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(QString background READ background NOTIFY changed)
    Q_PROPERTY(QString darkBackground READ darkBackground NOTIFY changed)
    Q_PROPERTY(QString darkerBackground READ darkerBackground NOTIFY changed)
    Q_PROPERTY(QString selection READ selection NOTIFY changed)
    Q_PROPERTY(QString foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QString darkForeground READ darkForeground NOTIFY changed)
    Q_PROPERTY(QString brightForeground READ brightForeground NOTIFY changed)
    Q_PROPERTY(QString red READ red NOTIFY changed)
    Q_PROPERTY(QString yellow READ yellow NOTIFY changed)
    Q_PROPERTY(QString green READ green NOTIFY changed)
    Q_PROPERTY(QString blue READ blue NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString accent() const { return m_accent; }
    QString accentForeground() const;
    int radius() const { return m_radius; }
    QString background() const { return m_background; }
    QString darkBackground() const { return m_darkBackground; }
    QString darkerBackground() const { return m_darkerBackground; }
    QString selection() const { return m_selection; }
    QString foreground() const { return m_foreground; }
    QString darkForeground() const { return m_darkForeground; }
    QString brightForeground() const { return m_brightForeground; }
    QString red() const { return m_red; }
    QString yellow() const { return m_yellow; }
    QString green() const { return m_green; }
    QString blue() const { return m_blue; }
    QString mode() const { return m_mode; }

    Q_INVOKABLE double contrastRatio(const QString &fgHex, const QString &bgHex) const;
    Q_INVOKABLE QString ensureContrast(const QString &fgHex, const QString &bgHex, double minRatio = 4.5) const;
    Q_INVOKABLE QString mixColors(const QString &colorAHex, const QString &colorBHex, double weightA = 0.5) const;
    Q_INVOKABLE QString withAlpha(const QString &hex, double alpha) const;
    Q_INVOKABLE QString foregroundFor(const QString &bgHex) const;

    static QString readAccent(const QString &path);
    static QVariantMap readColors(const QString &path);

signals:
    void changed();

private:
    void reload();
    void refreshRounding();

    QString m_directory;
    QString m_accent = "#FFD60A";
    QString m_background = "#1e1e2e";
    QString m_darkBackground = "#171723";
    QString m_darkerBackground = "#0f0f17";
    QString m_selection = "#353543";
    QString m_foreground = "#cdd6f4";
    QString m_darkForeground = "#9aa1b7";
    QString m_brightForeground = "#dae0f7";
    QString m_red = "#f38ba8";
    QString m_yellow = "#f9e2af";
    QString m_green = "#a6e3a1";
    QString m_blue = "#89b4fa";
    QString m_mode = "dark";
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
};
