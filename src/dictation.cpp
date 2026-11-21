#include "dictation.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QProcess>
#include <QStandardPaths>
#include <QWindow>

namespace {
// Typing the transcript takes a moment after the daemon reports idle again.
constexpr qint64 graceMs = 4000;
}

Dictation::Dictation(const QString &stateFile, QObject *parent)
    : QObject(parent),
      m_stateFile(stateFile.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/voxtype/state"
                                      : stateFile) {
    // The daemon rewrites the file; watch the folder too, so a replaced
    // file is picked up again. A slow poll covers a daemon started later.
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &Dictation::readState);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &Dictation::readState);
    m_poll.setInterval(2000);
    connect(&m_poll, &QTimer::timeout, this, &Dictation::readState);
    m_poll.start();
    readState();
}

void Dictation::refreshAvailability() {
    // A backend is configured and its adapter exists: Omarchy's own check.
    auto *probe = new QProcess(this);
    connect(probe, &QProcess::finished, this, [this, probe](int code) {
        probe->deleteLater();
        const bool on = code == 0 && !probe->readAllStandardOutput().trimmed().isEmpty();
        if (on != m_available) {
            m_available = on;
            emit availableChanged();
        }
    });
    connect(probe, &QProcess::errorOccurred, probe, &QObject::deleteLater);
    probe->start("omarchy-default-dictation", {});
}

void Dictation::readState() {
    const QString dir = QFileInfo(m_stateFile).absolutePath();
    if (QFileInfo::exists(dir) && !m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);
    if (QFileInfo::exists(m_stateFile) && !m_watcher.files().contains(m_stateFile))
        m_watcher.addPath(m_stateFile);
    QFile file(m_stateFile);
    QString state;
    if (file.open(QIODevice::ReadOnly))
        state = QString::fromUtf8(file.read(64)).trimmed().toLower();
    if (state == m_state)
        return;
    const bool wasActive = recording() || transcribing();
    m_state = state;
    if (wasActive && !(recording() || transcribing()))
        m_sinceActive.start();
    if (recording())
        m_toggledHere = false;  // the daemon reports; no need to guess
    emit stateChanged();
}

void Dictation::toggle() {
    // Some backends have no state file; then the guard follows our own toggles.
    if (!QFileInfo::exists(m_stateFile)) {
        m_toggledHere = !m_toggledHere;
        if (!m_toggledHere)
            m_sinceActive.start();
    }
    QProcess::startDetached("omarchy-dictation", {"toggle"});
}

bool Dictation::guarding() const {
    return recording() || transcribing() || m_toggledHere
           || (m_sinceActive.isValid() && m_sinceActive.elapsed() < graceMs);
}

bool Dictation::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() != QEvent::KeyPress || !m_window || m_redirecting || !guarding())
        return QObject::eventFilter(watched, event);
    auto *key = static_cast<QKeyEvent *>(event);
    // Only printable keys from dictation; shortcuts with Ctrl/Alt stay as they are.
    if (key->text().isEmpty() || (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
        return QObject::eventFilter(watched, event);
    QObject *focus = QGuiApplication::focusObject();
    const bool textField = focus && (focus->inherits("QQuickTextInput") || focus->inherits("QQuickTextEdit"));
    if (textField)
        return QObject::eventFilter(watched, event);
    // A list or button has the focus: move it to the message box and
    // deliver the key there.
    QObject *chat = m_window->findChild<QObject *>("chatView");
    if (!chat || !QMetaObject::invokeMethod(chat, "focusInput"))
        return QObject::eventFilter(watched, event);
    QKeyEvent copy(key->type(), key->key(), key->modifiers(), key->text(), key->isAutoRepeat(), key->count());
    m_redirecting = true;  // the copy passes straight through
    QCoreApplication::sendEvent(m_window, &copy);
    m_redirecting = false;
    ++m_redirected;
    return true;
}
