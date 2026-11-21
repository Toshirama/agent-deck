#include "notemodel.h"
#include "inputhelpers.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#include "claudesession.h"
#include "sessionmanager.h"
#include "taskstore.h"

NoteModel::NoteModel(SessionManager *manager, const QString &directory, QObject *parent)
    : QObject(parent), m_manager(manager),
      m_directory(directory.isEmpty()
                      ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/agent-deck/notes"
                      : directory) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(600);
    connect(&m_debounce, &QTimer::timeout, this, &NoteModel::save);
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
    return isSafeFileName(sessionId) ? m_directory + "/sessions/" + sessionId + ".md" : QString();
}

void NoteModel::setSession(const QString &sessionId, const QString &project) {
    if (sessionId == m_sessionId && project == m_project)
        return;
    save();
    m_sessionId = sessionId;
    m_project = project;
    m_file = fileFor(sessionId);
    // A project's notes from before per-session notes: the first session
    // opened there takes them over.
    if (!m_file.isEmpty() && !project.isEmpty() && !QFileInfo::exists(m_file)) {
        const QString legacy = TaskStore::fileFor(project, m_directory).replace(".json", ".md");
        if (QFileInfo::exists(legacy)) {
            QDir().mkpath(m_directory + "/sessions");
            QFile::rename(legacy, m_file);
        }
    }
    QString text;
    QFile file(m_file);
    if (!m_file.isEmpty() && file.open(QIODevice::ReadOnly))
        text = QString::fromUtf8(file.readAll());
    m_text = text;
    m_dirty = false;
    emit projectChanged();
    emit textChanged();
    emit savedChanged();
}

void NoteModel::renameSession(const QString &oldId, const QString &newId) {
    if (oldId != m_sessionId || newId.isEmpty() || newId == oldId)
        return;
    save();
    const QString target = fileFor(newId);
    if (QFileInfo::exists(m_file) && !QFileInfo::exists(target))
        QFile::copy(m_file, target);
    m_sessionId = newId;
    m_file = target;
    if (m_dirty || !m_text.isEmpty()) {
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
    QDir().mkpath(m_directory + "/sessions");
    QSaveFile file(m_file);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(m_text.toUtf8());
        if (file.commit()) {
            m_dirty = false;
            emit savedChanged();
        }
    }
}
