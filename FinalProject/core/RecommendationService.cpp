#include "RecommendationService.h"

#include "../shared/DatabaseUtils.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariantMap>
#include <QVariantList>
#include <QFileInfo>
#include <QDir>
#include <QUrl>
#include <QDebug>

QStringList RecommendationService::collectKeywords(const QString &email) const
{
    QStringList keywords;
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-reco"));
    if (!db.isOpen() && !db.open())
    {
        return keywords;
    }

    auto activeProfileIdForUser = [](QSqlDatabase &dbRef, int userId) -> int {
        int activeId = -1;
        QSqlQuery q(dbRef);
        q.prepare(QStringLiteral("SELECT active_profile_id FROM users WHERE id = ? LIMIT 1"));
        q.addBindValue(userId);
        if (q.exec() && q.next())
        {
            activeId = q.value(0).toInt();
        }

        auto exists = [&](int pid) -> bool {
            if (pid <= 0)
                return false;
            QSqlQuery c(dbRef);
            c.prepare(QStringLiteral("SELECT 1 FROM profiles WHERE id = ? AND user_id = ? AND IFNULL(is_active,1)=1 LIMIT 1"));
            c.addBindValue(pid);
            c.addBindValue(userId);
            return c.exec() && c.next();
        };

        if (exists(activeId))
        {
            return activeId;
        }

        QSqlQuery pick(dbRef);
        pick.prepare(QStringLiteral(
            "SELECT id FROM profiles WHERE user_id = ? AND IFNULL(is_active,1)=1 ORDER BY datetime(created_at) ASC LIMIT 1"));
        pick.addBindValue(userId);
        if (pick.exec() && pick.next())
        {
            const int pid = pick.value(0).toInt();
            QSqlQuery upd(dbRef);
            upd.prepare(QStringLiteral("UPDATE users SET active_profile_id = ? WHERE id = ?"));
            upd.addBindValue(pid);
            upd.addBindValue(userId);
            upd.exec();
            return pid;
        }

        return activeId;
    };

    // Resolve user id
    QSqlQuery userQuery(db);
    userQuery.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
    userQuery.addBindValue(email.trimmed());
    int userId = -1;
    if (userQuery.exec() && userQuery.next())
    {
        userId = userQuery.value(0).toInt();
    }
    if (userId <= 0)
    {
        return keywords;
    }
    const int activeProfileId = activeProfileIdForUser(db, userId);

    auto appendKeyword = [&keywords](const QString &kw) {
        const QString norm = kw.trimmed();
        if (!norm.isEmpty() && !keywords.contains(norm, Qt::CaseInsensitive))
        {
            keywords.append(norm);
        }
    };

    // Recent searches
    QSqlQuery searches(db);
    searches.prepare(QStringLiteral("SELECT query FROM search_history WHERE profile_id = ? ORDER BY created_at DESC LIMIT 5"));
    searches.addBindValue(activeProfileId);
    if (searches.exec())
    {
        while (searches.next())
        {
            appendKeyword(searches.value(0).toString());
        }
    }

    // Watch history titles
    QSqlQuery history(db);
    history.prepare(QStringLiteral(
        "SELECT t.name FROM watch_history wh "
        "JOIN titles t ON t.id = wh.title_id "
        "WHERE wh.profile_id = ? "
        "ORDER BY wh.updated_at DESC LIMIT 5"));
    history.addBindValue(activeProfileId);
    if (history.exec())
    {
        while (history.next())
        {
            appendKeyword(history.value(0).toString());
        }
    }

    // My list titles
    QSqlQuery list(db);
    list.prepare(QStringLiteral(
        "SELECT t.name FROM my_list l "
        "JOIN titles t ON t.id = l.title_id "
        "WHERE l.profile_id = ? "
        "ORDER BY l.added_at DESC LIMIT 5"));
    list.addBindValue(activeProfileId);
    if (list.exec())
    {
        while (list.next())
        {
            appendKeyword(list.value(0).toString());
        }
    }

    return keywords;
}

QVariantList RecommendationService::fetchTitlesByKeywords(const QStringList &keywords, int limit) const
{
    QVariantList list;
    if (keywords.isEmpty())
    {
        return list;
    }

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-reco"));
    if (!db.isOpen() && !db.open())
    {
        return list;
    }

    QString whereParts;
    QStringList params;
    for (int i = 0; i < keywords.size(); ++i)
    {
        const QString kw = keywords.at(i).toLower();
        whereParts += QStringLiteral("(lower(t.name) LIKE ? OR lower(t.description) LIKE ?)");
        params << QStringLiteral("%%1%").arg(kw) << QStringLiteral("%%1%").arg(kw);
        if (i < keywords.size() - 1)
        {
            whereParts += QStringLiteral(" OR ");
        }
    }

    const QString sql = QStringLiteral(
        "SELECT t.id, t.type, t.name, t.description, IFNULL(t.age_rating, ''), "
        "IFNULL(t.runtime_min, 0), IFNULL(t.accent_color, ''), "
        "IFNULL(m.thumbnail_url, ''), IFNULL(m.video_url, ''), IFNULL(m.trailer_url, '') "
        "FROM titles t LEFT JOIN media_files m ON m.title_id = t.id "
        "WHERE %1 "
        "GROUP BY t.id "
        "ORDER BY t.created_at DESC, t.name ASC "
        "LIMIT %2")
                         .arg(whereParts.isEmpty() ? QStringLiteral("1=1") : whereParts)
                         .arg(limit > 0 ? limit : 12);

    QSqlQuery query(db);
    if (!query.prepare(sql))
    {
        qWarning() << "[reco] prepare failed:" << query.lastError();
        return list;
    }
    for (const QString &p : params)
    {
        query.addBindValue(p);
    }

    if (!query.exec())
    {
        qWarning() << "[reco] exec failed:" << query.lastError();
        return list;
    }

    while (query.next())
    {
        QVariantMap item;
        item.insert(QStringLiteral("id"), query.value(0).toInt());
        item.insert(QStringLiteral("type"), query.value(1).toString());
        item.insert(QStringLiteral("title"), query.value(2).toString());
        item.insert(QStringLiteral("description"), query.value(3).toString());
        item.insert(QStringLiteral("rating"), query.value(4).toString());
        item.insert(QStringLiteral("duration"), query.value(5).toInt() > 0 ? QString::number(query.value(5).toInt()) + QStringLiteral("분") : QString());
        item.insert(QStringLiteral("accentColor"), query.value(6).toString());
        item.insert(QStringLiteral("thumbnailUrl"), DatabaseUtils::toFileUrl(query.value(7).toString()));
        item.insert(QStringLiteral("videoUrl"), DatabaseUtils::toFileUrl(query.value(8).toString()));
        item.insert(QStringLiteral("trailerUrl"), DatabaseUtils::toFileUrl(query.value(9).toString()));
        list.append(item);
    }
    return list;
}

QVariantList RecommendationService::fetchLatestTitles(int limit) const
{
    QVariantList list;
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-reco"));
    if (!db.isOpen() && !db.open())
    {
        return list;
    }

    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "SELECT t.id, t.type, t.name, t.description, IFNULL(t.age_rating, ''), "
        "IFNULL(t.runtime_min, 0), IFNULL(t.accent_color, ''), "
        "IFNULL(m.thumbnail_url, ''), IFNULL(m.video_url, ''), IFNULL(m.trailer_url, '') "
        "FROM titles t LEFT JOIN media_files m ON m.title_id = t.id "
        "ORDER BY t.created_at DESC, t.name ASC LIMIT ?"));
    query.addBindValue(limit > 0 ? limit : 12);
    if (!query.exec())
    {
        return list;
    }

    while (query.next())
    {
        QVariantMap item;
        item.insert(QStringLiteral("id"), query.value(0).toInt());
        item.insert(QStringLiteral("type"), query.value(1).toString());
        item.insert(QStringLiteral("title"), query.value(2).toString());
        item.insert(QStringLiteral("description"), query.value(3).toString());
        item.insert(QStringLiteral("rating"), query.value(4).toString());
        item.insert(QStringLiteral("duration"), query.value(5).toInt() > 0 ? QString::number(query.value(5).toInt()) + QStringLiteral("분") : QString());
        item.insert(QStringLiteral("accentColor"), query.value(6).toString());
        item.insert(QStringLiteral("thumbnailUrl"), DatabaseUtils::toFileUrl(query.value(7).toString()));
        item.insert(QStringLiteral("videoUrl"), DatabaseUtils::toFileUrl(query.value(8).toString()));
        item.insert(QStringLiteral("trailerUrl"), DatabaseUtils::toFileUrl(query.value(9).toString()));
        list.append(item);
    }
    return list;
}

QVariantList RecommendationService::recommendations(const QString &email, int limit) const
{
    const QStringList keywords = collectKeywords(email);
    if (keywords.isEmpty())
    {
        return fetchLatestTitles(limit);
    }
    return fetchTitlesByKeywords(keywords, limit);
}
