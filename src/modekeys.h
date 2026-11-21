#pragma once

#include <QObject>

class SessionManager;

// Shift+Tab switches the permission mode wherever focus is, as in the
// Claude Code terminal. Wayland delivers the chord as Tab with Shift held,
// other platforms as Backtab; QML shortcuts and text fields disagree on
// both, so it is caught here before any item sees it. Skipped while the
// window's `modalOpen` property is true, so dialogs keep normal Tab focus.
class ModeKeys : public QObject {
    Q_OBJECT
public:
    explicit ModeKeys(SessionManager *manager, QObject *parent = nullptr) : QObject(parent), m_manager(manager) {}
    void setWindow(QObject *window) { m_window = window; }

    static bool isModeChord(int key, Qt::KeyboardModifiers modifiers);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    SessionManager *m_manager;
    QObject *m_window = nullptr;
};
