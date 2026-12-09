#include "notemodel.h"
#include "inputhelpers.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include "claudesession.h"
#include "sessionmanager.h"
#include "projectbinding.h"

NoteModel::NoteModel(SessionManager *manager, ProjectBinding *binding, QObject *parent)
    : QObject(parent), m_manager(manager), m_binding(binding) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(600);
    connect(&m_debounce, &QTimer::timeout, this, &NoteModel::save);
    // Binding the chat to a project (or not) moves the notes file.
    if (binding)
        connect(binding, &ProjectBinding::bindingChanged, this, [this](const QString &sid) {
            if (sid != m_sessionId)
                return;
            const QString file = fileFor(sid);
            if (file == m_file)
                return;
            save();
            m_file = file;
            load();
            emit projectChanged();
        });
    if (manager)
        connect(manager, &SessionManager::currentChanged, this, [this] {
            if (m_session)
                disconnect(m_session, nullptr, this, nullptr);
            m_session = m_manager->current();
            if (m_session)
                connect(m_session, &ClaudeSession::sessionIdChanged, this, [this](const QString &old) {
                    renameSession(old, m_session->sessionId());
                });
            setSession(m_session ? m_session->sessionId() : QString(), m_session ? m_session->projectPath() : QString());
        });
}

NoteModel::~NoteModel() {
    save();
}

QString NoteModel::fileFor(const QString &sessionId) const {
    return m_binding && !sessionId.isEmpty() ? m_binding->notesPathFor(sessionId) : QString();
}

void NoteModel::load() {
    QString text;
    QFile file(m_file);
    if (!m_file.isEmpty() && file.open(QIODevice::ReadOnly))
        text = QString::fromUtf8(file.readAll());
    m_text = text;
    m_dirty = false;
    emit textChanged();
    emit savedChanged();
}

void NoteModel::setSession(const QString &sessionId, const QString &project) {
    if (sessionId == m_sessionId && project == m_project)
        return;
    save();
    m_sessionId = sessionId;
    m_project = project;
    m_file = fileFor(sessionId);
    load();
    emit projectChanged();
}

void NoteModel::renameSession(const QString &oldId, const QString &newId) {
    if (oldId != m_sessionId || newId.isEmpty() || newId == oldId)
        return;
    save();
    // A bound chat keeps the project's notes file; only an unbound one has
    // a file of its own to carry over.
    const bool bound = m_binding && !m_binding->projectFor(oldId).isEmpty();
    const QString target = bound ? m_file : fileFor(newId);
    if (!bound && QFileInfo::exists(m_file) && !QFileInfo::exists(target))
        QFile::copy(m_file, target);
    m_sessionId = newId;
    m_file = target;
    if (!bound && (m_dirty || !m_text.isEmpty())) {
        m_dirty = true;  // make sure the new file holds the text
        save();
    }
    emit projectChanged();
}

void NoteModel::setText(const QString &text) {
    if (text == m_text || m_sessionId.isEmpty())
        return;
    m_text = text;
    emit textChanged();
    if (!m_dirty) {
        m_dirty = true;
        emit savedChanged();
    }
    m_debounce.start();
}

void NoteModel::save() {
    m_debounce.stop();
    if (!m_dirty || m_file.isEmpty())
        return;
    QDir().mkpath(QFileInfo(m_file).path());
    QSaveFile file(m_file);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(m_text.toUtf8());
        if (file.commit()) {
            m_dirty = false;
            emit savedChanged();
        }
    }
}
