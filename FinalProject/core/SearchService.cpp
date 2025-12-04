#include "SearchService.h"

#include "../shared/DatabaseUtils.h"

#include <QDateTime>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QVariantMap>
#include <QVariantList>
#include <QStringList>
#include <QDebug>

namespace
{
QString normalizeQuery(const QString &query)
{
    QString trimmed = query.trimmed();
    return trimmed.left(200);
}
}

bool SearchService::ensureTable() const
{
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-search-history"));
    if (!db.isOpen() && !db.open())
    {
        return false;
    }

    QSqlQuery query(db);
    const QString ddl = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS search_history ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "user_id INTEGER NOT NULL,"
        "profile_id INTEGER,"
        "query TEXT NOT NULL,"
        "created_at TEXT DEFAULT (datetime('now'))"
        ")");
    if (!query.exec(ddl))
    {
        qWarning() << "[search] failed to create table:" << query.lastError();
        return false;
    }

    // ensure profile_id column exists
    QSqlQuery info(db);
    if (info.exec(QStringLiteral("PRAGMA table_info(search_history)")))
    {
        bool hasProfileId = false;
        while (info.next())
        {
            if (info.value(1).toString() == QStringLiteral("profile_id"))
            {
                hasProfileId = true;
                break;
            }
        }
        if (!hasProfileId)
        {
            QSqlQuery alter(db);
            alter.exec(QStringLiteral("ALTER TABLE search_history ADD COLUMN profile_id INTEGER"));
        }
    }
    return true;
}

bool SearchService::resolveUserId(const QString &email, int &userId, QString &error) const
{
    userId = -1;
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-search-history"));
    if (!db.isOpen() && !db.open())
    {
        error = QStringLiteral("Database unavailable");
        return false;
    }

    QSqlQuery query(db);
    query.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
    query.addBindValue(email.trimmed());
    if (!query.exec() || !query.next())
    {
        error = QStringLiteral("User not found");
        return false;
    }
    userId = query.value(0).toInt();
    return true;
}

static int activeProfileIdForUser(QSqlDatabase &db, int userId)
{
    int activeId = -1;
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT active_profile_id FROM users WHERE id = ? LIMIT 1"));
    q.addBindValue(userId);
    if (q.exec() && q.next())
    {
        activeId = q.value(0).toInt();
    }

    auto exists = [&](int pid) -> bool {
        if (pid <= 0)
            return false;
        QSqlQuery c(db);
        c.prepare(QStringLiteral("SELECT 1 FROM profiles WHERE id = ? AND user_id = ? AND IFNULL(is_active,1)=1 LIMIT 1"));
        c.addBindValue(pid);
        c.addBindValue(userId);
        return c.exec() && c.next();
    };

    if (exists(activeId))
    {
        return activeId;
    }

    QSqlQuery pick(db);
    pick.prepare(QStringLiteral("SELECT id FROM profiles WHERE user_id = ? AND IFNULL(is_active,1)=1 ORDER BY datetime(created_at) ASC LIMIT 1"));
    pick.addBindValue(userId);
    if (pick.exec() && pick.next())
    {
        const int pid = pick.value(0).toInt();
        QSqlQuery upd(db);
        upd.prepare(QStringLiteral("UPDATE users SET active_profile_id = ? WHERE id = ?"));
        upd.addBindValue(pid);
        upd.addBindValue(userId);
        upd.exec();
        return pid;
    }

    return activeId;
}

QVariantMap SearchService::recordSearch(const QString &email, const QString &query) const
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    const QString normalized = normalizeQuery(query);
    if (normalized.isEmpty())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Query is empty"));
        return result;
    }

    if (!ensureTable())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    int userId = -1;
    QString error;
    if (!resolveUserId(email, userId, error))
    {
        result.insert(QStringLiteral("message"), error);
        return result;
    }

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-search-history"));
    const int profileId = activeProfileIdForUser(db, userId);
    QSqlQuery insert(db);
    insert.prepare(QStringLiteral("INSERT INTO search_history (user_id, profile_id, query) VALUES (?, ?, ?)"));
    insert.addBindValue(userId);
    insert.addBindValue(profileId > 0 ? profileId : QVariant());
    insert.addBindValue(normalized);
    if (!insert.exec())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Failed to save search"));
        return result;
    }

    result.insert(QStringLiteral("success"), true);
    return result;
}

QVariantList SearchService::recentSearches(const QString &email, int limit) const
{
    QVariantList list;
    if (!ensureTable())
    {
        return list;
    }

    int userId = -1;
    QString error;
    if (!resolveUserId(email, userId, error))
    {
        return list;
    }

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-search-history"));
    QSqlQuery query(db);
    query.prepare(QStringLiteral("SELECT query, created_at FROM search_history WHERE user_id = ? ORDER BY created_at DESC LIMIT ?"));
    query.addBindValue(userId);
    query.addBindValue(limit > 0 ? limit : 10);
    if (!query.exec())
    {
        return list;
    }

    while (query.next())
    {
        QVariantMap row;
        row.insert(QStringLiteral("query"), query.value(0).toString());
        row.insert(QStringLiteral("createdAt"), query.value(1).toString());
        list.append(row);
    }
    return list;
}

QVariantList SearchService::fetchTitlesByKeywords(const QStringList &keywords, int limit) const
{
    QVariantList list;
    if (keywords.isEmpty())
    {
        return list;
    }

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-search-reco"));
    if (!db.isOpen() && !db.open())
    {
        return list;
    }

    QString whereParts;
    QStringList params;
    for (const QString &kw : keywords)
    {
        whereParts += QStringLiteral("(lower(t.name) LIKE ? OR lower(t.description) LIKE ?)");
        params << QStringLiteral("%%1%").arg(kw.toLower()) << QStringLiteral("%%1%").arg(kw.toLower());
        if (kw != keywords.last())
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
    int paramIdx = 0;
    if (!query.prepare(sql))
    {
        qWarning() << "[search] prepare failed:" << query.lastError();
        return list;
    }
    for (const QString &p : params)
    {
        query.addBindValue(p);
    }

    if (!query.exec())
    {
        qWarning() << "[search] fetch titles failed:" << query.lastError();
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

QVariantList SearchService::fetchLatestTitles(int limit) const
{
    QVariantList list;
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-search-reco"));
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

QVariantList SearchService::recommendations(const QString &email, int limit) const
{
    ensureTable();

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-search-reco"));
    if (!db.isOpen() && !db.open())
    {
        return {};
    }

    int userId = -1;
    QString error;
    if (!resolveUserId(email, userId, error))
    {
        return fetchLatestTitles(limit);
    }

    QStringList keywords;

    // Recent searches
    QSqlQuery searches(db);
    searches.prepare(QStringLiteral("SELECT query FROM search_history WHERE user_id = ? ORDER BY created_at DESC LIMIT 5"));
    searches.addBindValue(userId);
    if (searches.exec())
    {
        while (searches.next())
        {
            const QString kw = searches.value(0).toString().trimmed();
            if (!kw.isEmpty() && !keywords.contains(kw, Qt::CaseInsensitive))
            {
                keywords.append(kw);
            }
        }
    }

    // Recent watch history titles as keywords
    QSqlQuery history(db);
    history.prepare(QStringLiteral(
        "SELECT t.name FROM watch_history wh "
        "JOIN titles t ON t.id = wh.title_id "
        "WHERE wh.profile_id IN (SELECT id FROM profiles WHERE user_id = ?) "
        "ORDER BY wh.updated_at DESC LIMIT 5"));
    history.addBindValue(userId);
    if (history.exec())
    {
        while (history.next())
        {
            const QString kw = history.value(0).toString().trimmed();
            if (!kw.isEmpty() && !keywords.contains(kw, Qt::CaseInsensitive))
            {
                keywords.append(kw);
            }
        }
    }

    // My list titles
    QSqlQuery list(db);
    list.prepare(QStringLiteral(
        "SELECT t.name FROM my_list l "
        "JOIN titles t ON t.id = l.title_id "
        "WHERE l.profile_id IN (SELECT id FROM profiles WHERE user_id = ?) "
        "ORDER BY l.added_at DESC LIMIT 5"));
    list.addBindValue(userId);
    if (list.exec())
    {
        while (list.next())
        {
            const QString kw = list.value(0).toString().trimmed();
            if (!kw.isEmpty() && !keywords.contains(kw, Qt::CaseInsensitive))
            {
                keywords.append(kw);
            }
        }
    }

    if (keywords.isEmpty())
    {
        return fetchLatestTitles(limit);
    }

    return fetchTitlesByKeywords(keywords, limit);
}
