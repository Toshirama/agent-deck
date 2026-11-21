#pragma once

#include <QAbstractListModel>
#include <QJsonArray>
#include <QJsonObject>

// The main agent's conversation as a flat list of items: the user's
// messages, the assistant's text, tool calls with their results, and
// permission questions waiting for an answer. Sub-agent traffic is not part
// of the chat; it feeds the agent graph instead.
class ChatModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Kind { User, Assistant, Tool, Permission, Question, Notice, Error, Choice, Thinking };
    Q_ENUM(Kind)

    struct Item {
        Kind kind = Notice;
        QString text;          // markdown for messages, a one-line summary for tools
        QString key;           // message id + block index while streaming, or the tool_use id
        QString toolName;
        QString detail;        // full tool input or permission description
        QString result;        // tool output
        QString requestId;     // permission control request
        QJsonObject input;     // original tool input, echoed back on allow
        QJsonArray suggestions;
        QString status;        // running | done | error | pending | allowed | denied
        bool streaming = false;
        QStringList images;    // data: URLs of images in a user message
        QString parent;        // user messages: the record before it (rewind point)
    };

    enum Role { KindRole = Qt::UserRole + 1, TextRole, ToolNameRole, DetailRole, ResultRole, StatusRole,
                StreamingRole, QuestionsRole, CanAlwaysRole, ImagesRole, OptionsRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void clear();
    int append(const Item &item);
    void removeLast();
    int findKey(const QString &key) const;
    int findRequest(const QString &requestId) const;
    Item &at(int row) { return m_items[row]; }
    const Item &at(int row) const { return m_items[row]; }
    void touch(int row);

    // One-line description of a tool call for the collapsed row.
    static QString summarize(const QString &tool, const QJsonObject &input);

signals:
    void countChanged();

private:
    QList<Item> m_items;
};
