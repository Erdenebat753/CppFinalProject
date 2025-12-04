#include "PlaybackService.h"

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

bool PlaybackService::resolveUserAndProfile(const QString &email, int &userId, int &profileId, QString &error) const
{
    userId = -1;
    profileId = -1;

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-playback"));
    if (!db.isOpen() && !db.open())
    {
        error = QStringLiteral("Database unavailable");
        return false;
    }

    QSqlQuery userQuery(db);
    userQuery.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
    userQuery.addBindValue(email.trimmed());
    if (!userQuery.exec() || !userQuery.next())
    {
        error = QStringLiteral("User not found");
        return false;
    }
    userId = userQuery.value(0).toInt();

    QSqlQuery profileQuery(db);
    profileQuery.prepare(QStringLiteral("SELECT id FROM profiles WHERE user_id = ? ORDER BY created_at LIMIT 1"));
    profileQuery.addBindValue(userId);
    if (profileQuery.exec() && profileQuery.next())
    {
        profileId = profileQuery.value(0).toInt();
    }
    else
    {
        QSqlQuery createProfile(db);
        createProfile.prepare(QStringLiteral("INSERT INTO profiles (user_id, name, avatar_url, is_kid) VALUES (?, ?, '', 0)"));
        createProfile.addBindValue(userId);
        createProfile.addBindValue(QStringLiteral("Profile 1"));
        if (!createProfile.exec())
        {
            error = QStringLiteral("Failed to create profile");
            return false;
        }
        profileId = createProfile.lastInsertId().toInt();
    }

    return true;
}

QVariantMap PlaybackService::logPlayback(const QString &email, const QString &title, int positionSec, bool finished) const
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    if (email.trimmed().isEmpty() || title.trimmed().isEmpty())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User and title are required"));
        return result;
    }

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-watch"));
    if (!db.isOpen())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    int userId = -1;
    int profileId = -1;
    QString error;
    if (!resolveUserAndProfile(email, userId, profileId, error))
    {
        result.insert(QStringLiteral("message"), error);
        return result;
    }

    QSqlQuery titleQuery(db);
    titleQuery.prepare(QStringLiteral("SELECT id FROM titles WHERE lower(name) = lower(?) LIMIT 1"));
    titleQuery.addBindValue(title.trimmed());
    if (!titleQuery.exec() || !titleQuery.next())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Title not found"));
        return result;
    }
    const int titleId = titleQuery.value(0).toInt();

    QSqlQuery upsert(db);
    upsert.prepare(QStringLiteral(
        "INSERT INTO watch_history (profile_id, title_id, position_sec, is_finished, updated_at) "
        "VALUES (?, ?, ?, ?, datetime('now')) "
        "ON CONFLICT(profile_id, title_id) DO UPDATE SET "
        "position_sec = excluded.position_sec, "
        "is_finished = excluded.is_finished, "
        "updated_at = excluded.updated_at"));
    upsert.addBindValue(profileId);
    upsert.addBindValue(titleId);
    upsert.addBindValue(positionSec);
    upsert.addBindValue(finished ? 1 : 0);
    if (!upsert.exec())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Failed to save playback"));
        return result;
    }

    result.insert(QStringLiteral("success"), true);
    result.insert(QStringLiteral("message"), QStringLiteral("Playback saved"));
    return result;
}

QVariantList PlaybackService::recentWatchHistory(const QString &email, int limit) const
{
    QVariantList list;
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-watch"));
    if (!db.isOpen() && !db.open())
    {
        return list;
    }

    int userId = -1;
    int profileId = -1;
    QString error;
    if (!resolveUserAndProfile(email, userId, profileId, error))
    {
        return list;
    }

    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "SELECT t.name, t.runtime_min, IFNULL(m.thumbnail_url, ''), IFNULL(m.video_url, ''), "
        "wh.position_sec, wh.is_finished, wh.updated_at "
        "FROM watch_history wh "
        "JOIN titles t ON t.id = wh.title_id "
        "LEFT JOIN media_files m ON m.title_id = t.id "
        "WHERE wh.profile_id = ? "
        "ORDER BY wh.updated_at DESC LIMIT ?"));
    query.addBindValue(profileId);
    query.addBindValue(limit > 0 ? limit : 10);
    if (!query.exec())
    {
        return list;
    }

    while (query.next())
    {
        QVariantMap h;
        h.insert(QStringLiteral("title"), query.value(0).toString());
        h.insert(QStringLiteral("runtime"), query.value(1).toInt());
        h.insert(QStringLiteral("thumbnailUrl"), DatabaseUtils::toFileUrl(query.value(2).toString()));
        h.insert(QStringLiteral("videoUrl"), DatabaseUtils::toFileUrl(query.value(3).toString()));
        h.insert(QStringLiteral("positionSec"), query.value(4).toInt());
        h.insert(QStringLiteral("finished"), query.value(5).toInt() != 0);
        h.insert(QStringLiteral("updatedAt"), query.value(6).toString());
        list.append(h);
    }
    return list;
}

