#pragma once

#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

class QWindow;

// Omarchy's system dictation (`omarchy dictation`, backed by Voxtype or
// Superwhisper) types what you say into the focused window. This object
// starts and stops it from the app and follows its state, so the message
// box can show a recording microphone.
//
// It also guards the lists: dictated text arrives as plain key presses, and
// in a focused list those are shortcuts (N new chat, K fork, Space tick a
// task off). While dictation runs, and for a few seconds after (the text is
// typed once transcription ends), a printable key aimed at anything but a
// text field moves the focus to the message box and lands there instead.
class Dictation : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY stateChanged)
    Q_PROPERTY(bool transcribing READ transcribing NOTIFY stateChanged)

public:
    // stateFile: Voxtype's state file (tests pass a temporary one).
    explicit Dictation(const QString &stateFile = {}, QObject *parent = nullptr);

    bool available() const { return m_available; }
    QString state() const { return m_state; }
    bool recording() const { return m_state == "recording"; }
    bool transcribing() const { return m_state == "transcribing"; }

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void refreshAvailability();

    // True while typed keys may be dictation: recording, transcribing, or
    // within the grace period after it ended.
    bool guarding() const;
    void setWindow(QWindow *window) { m_window = window; }
    // Reads the state file now (the watcher calls it on changes).
    void readState();
    int redirectedKeys() const { return m_redirected; }

signals:
    void availableChanged();
    void stateChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QString m_stateFile;
    QString m_state;
    bool m_available = false;
    bool m_toggledHere = false;   // backends without a state file
    QElapsedTimer m_sinceActive;  // since recording/transcribing last ended
    QFileSystemWatcher m_watcher;
    QTimer m_poll;
    QWindow *m_window = nullptr;
    bool m_redirecting = false;
    int m_redirected = 0;
};
