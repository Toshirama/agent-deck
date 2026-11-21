#include "modekeys.h"

#include <QKeyEvent>

#include "sessionmanager.h"

bool ModeKeys::isModeChord(int key, Qt::KeyboardModifiers modifiers) {
    const auto others = modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    return !others && (key == Qt::Key_Backtab || (key == Qt::Key_Tab && (modifiers & Qt::ShiftModifier)));
}

bool ModeKeys::eventFilter(QObject *watched, QEvent *event) {
    const auto type = event->type();
    if (type != QEvent::KeyPress && type != QEvent::ShortcutOverride && type != QEvent::KeyRelease)
        return QObject::eventFilter(watched, event);
    auto *key = static_cast<QKeyEvent *>(event);
    if (!isModeChord(key->key(), key->modifiers()) || !m_manager->current()
        || (m_window && m_window->property("modalOpen").toBool()))
        return QObject::eventFilter(watched, event);
    // The same event reaches the app filter once per receiver (window, then
    // focus item); only the window's copy counts, the rest are swallowed.
    if (type == QEvent::KeyPress && watched == m_window && !key->isAutoRepeat())
        m_manager->current()->cycleMode();
    event->accept();
    return true;
}
