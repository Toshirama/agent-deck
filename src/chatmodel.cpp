#include "chatmodel.h"

#include <QDir>
#include <QJsonDocument>

int ChatModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_items.size();
}

QVariant ChatModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    const auto &item = m_items.at(index.row());
    switch (role) {
    case KindRole: return item.kind;
    case TextRole: return item.text;
    case ToolNameRole: return item.toolName;
    case DetailRole: return item.detail;
    case ResultRole: return item.result;
    case StatusRole: return item.status;
    case StreamingRole: return item.streaming;
    case QuestionsRole: return item.input.value("questions").toArray().toVariantList();
    case CanAlwaysRole: return !item.suggestions.isEmpty();
    case ImagesRole: return item.images;
    // A Choice row's buttons: [{label, action}]
    case OptionsRole: return item.input.value("options").toArray().toVariantList();
    }
    return {};
}

QHash<int, QByteArray> ChatModel::roleNames() const {
    return {{KindRole, "kind"}, {TextRole, "text"}, {ToolNameRole, "toolName"}, {DetailRole, "detail"},
            {ResultRole, "result"}, {StatusRole, "status"}, {StreamingRole, "streaming"},
            {QuestionsRole, "questions"}, {CanAlwaysRole, "canAlways"}, {ImagesRole, "images"}, {OptionsRole, "options"}};
}

void ChatModel::clear() {
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

int ChatModel::append(const Item &item) {
    beginInsertRows({}, m_items.size(), m_items.size());
    m_items << item;
    endInsertRows();
    emit countChanged();
    return m_items.size() - 1;
}

void ChatModel::removeLast() {
    if (m_items.isEmpty())
        return;
    beginRemoveRows({}, m_items.size() - 1, m_items.size() - 1);
    m_items.removeLast();
    endRemoveRows();
    emit countChanged();
}

int ChatModel::findKey(const QString &key) const {
    for (int i = m_items.size() - 1; i >= 0; --i)
        if (m_items[i].key == key)
            return i;
    return -1;
}

int ChatModel::findRequest(const QString &requestId) const {
    for (int i = m_items.size() - 1; i >= 0; --i)
        if (m_items[i].requestId == requestId)
            return i;
    return -1;
}

void ChatModel::touch(int row) {
    if (row >= 0 && row < m_items.size())
        emit dataChanged(index(row), index(row));
}

QString ChatModel::summarize(const QString &tool, const QJsonObject &input) {
    auto home = [](QString path) {
        const QString h = QDir::homePath();
        return path.startsWith(h) ? "~" + path.mid(h.size()) : path;
    };
    QString s;
    if (tool == "Bash")
        s = input.value("description").toString(input.value("command").toString());
    else if (input.contains("file_path"))
        s = home(input.value("file_path").toString());
    else if (input.contains("notebook_path"))
        s = home(input.value("notebook_path").toString());
    else if (input.contains("pattern"))
        s = input.value("pattern").toString();
    else if (input.contains("url"))
        s = input.value("url").toString();
    else if (input.contains("query"))
        s = input.value("query").toString();
    else if (input.contains("description"))
        s = input.value("description").toString();
    else if (input.contains("skill"))
        s = input.value("skill").toString();
    else if (input.contains("title"))
        s = input.value("title").toString();
    else if (input.contains("prompt"))
        s = input.value("prompt").toString();
    s = s.simplified();
    return s.size() > 140 ? s.left(139) + QChar(0x2026) : s;
}
