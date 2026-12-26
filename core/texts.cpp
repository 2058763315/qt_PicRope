#include "texts.h"

#include <QUuid>
#include <QDateTime>
#include <QSet>

void TextCollection::setCollectClipboard(bool on)
{
    if (store_->state.collectTextClipboard == on) return;
    store_->state.collectTextClipboard = on;
    store_->save();
    emit changed();
}

TextItem *TextCollection::add(const QString &content)
{
    if (content.trimmed().isEmpty()) return nullptr;
    // 相同内容视为删除旧记录后新建：移除原记录，新记录置顶并刷新时间；
    // 若旧记录已收藏，则新记录继续保留收藏状态
    auto &list = store_->state.texts;
    bool favorite = false;
    for (int i = list.size() - 1; i >= 0; --i) {
        if (list.at(i).content == content) {
            favorite = favorite || list.at(i).favorite;
            list.removeAt(i);
        }
    }
    TextItem t;
    t.id = QUuid::createUuid().toString(QUuid::WithoutBraces).replace("-", "");
    t.content = content;
    t.favorite = favorite;
    t.createdUtc = QDateTime::currentDateTimeUtc();
    list.prepend(t);
    store_->save();
    emit changed();
    return &list[0];
}

void TextCollection::remove(TextItem *item)
{
    auto &list = store_->state.texts;
    for (int i = 0; i < list.size(); ++i) {
        if (&list[i] == item || list[i].id == item->id) {
            list.removeAt(i);
            store_->save();
            emit changed();
            return;
        }
    }
}

void TextCollection::removeMany(const QVector<TextItem *> &selected)
{
    QSet<QString> ids;
    for (TextItem *t : selected) ids.insert(t->id);
    auto &list = store_->state.texts;
    QVector<TextItem> kept;
    for (const TextItem &t : list)
        if (!ids.contains(t.id)) kept.append(t);
    if (kept.size() == list.size()) return;
    list = kept;
    store_->save();
    emit changed();
}

void TextCollection::setFavorite(const QStringList &ids, bool favorite)
{
    bool modified = false;
    for (TextItem &item : store_->state.texts) {
        if (!ids.contains(item.id) || item.favorite == favorite) continue;
        item.favorite = favorite;
        modified = true;
    }
    if (!modified) return;
    store_->save();
    emit changed();
}

void TextCollection::clear()
{
    if (store_->state.texts.isEmpty()) return;
    store_->state.texts.clear();
    store_->save();
    emit changed();
}
