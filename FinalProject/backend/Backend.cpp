#include "Backend.h"

#include "../shared/DatabaseUtils.h"
#include "../core/SearchService.h"
#include "../core/SubscriptionService.h"
#include "../core/PlaybackService.h"
#include "../core/RecommendationService.h"

#include <QDebug>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <memory>
#include <utility>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QString>
#include <QSqlError>
#include <QUrl>
#include <QDate>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonParseError>
#include <QEventLoop>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QCoreApplication>
#include <QMap>
#include <QHash>
#include <QList>

namespace
{
QString copyMediaFile(const QString &sourcePath, const QString &targetDir, const QString &prefix)
{
    const QString trimmed = sourcePath.trimmed();
    if (trimmed.isEmpty())
    {
        return QString();
    }

    const QUrl url(trimmed);
    const QString localPath = url.isLocalFile() ? url.toLocalFile() : trimmed;

    QFileInfo info(localPath);
    if (!info.exists() || !info.isFile())
    {
        return QString();
    }

    QDir dir(targetDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral(".")))
    {
        return QString();
    }

    const QString ext = info.suffix().isEmpty() ? QStringLiteral("dat") : info.suffix();
    const QString baseName = info.completeBaseName().isEmpty() ? prefix : info.completeBaseName();
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddHHmmsszzz"));
    const QString fileName = QStringLiteral("%1_%2.%3").arg(baseName).arg(stamp).arg(ext);
    const QString destination = dir.filePath(fileName);
    QFile::remove(destination);
    if (!QFile::copy(info.absoluteFilePath(), destination))
    {
        return QString();
    }

    const QString projectRoot = QDir(DatabaseUtils::projectRoot()).filePath(QStringLiteral("FinalProject"));
    return QDir(projectRoot).relativeFilePath(destination);
}

int resolveUserId(QSqlDatabase &db, const QString &email)
{
    QSqlQuery userQuery(db);
    userQuery.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
    userQuery.addBindValue(email.trimmed());
    if (!userQuery.exec() || !userQuery.next())
    {
        return -1;
    }
    return userQuery.value(0).toInt();
}

int profileLimitForUser(QSqlDatabase &db, int userId)
{
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT sp.max_profiles FROM user_subscriptions us "
        "JOIN subscription_plans sp ON sp.id = us.plan_id "
        "WHERE us.user_id = ? AND us.is_active = 1 "
        "ORDER BY us.created_at DESC LIMIT 1"));
    q.addBindValue(userId);
    if (q.exec() && q.next())
    {
        const int val = q.value(0).toInt();
        return val > 0 ? val : 1;
    }
    return 1;
}

void enforceProfileLimit(QSqlDatabase &db, int userId, int maxProfiles)
{
    const int limit = (maxProfiles <= 0) ? 1 : maxProfiles;

    QSqlQuery deactivateAll(db);
    deactivateAll.prepare(QStringLiteral("UPDATE profiles SET is_active = 0 WHERE user_id = ?"));
    deactivateAll.addBindValue(userId);
    deactivateAll.exec();

    QSqlQuery reactivate(db);
    reactivate.prepare(QStringLiteral(
        "UPDATE profiles SET is_active = 1 WHERE id IN ("
        "SELECT id FROM profiles WHERE user_id = ? ORDER BY datetime(created_at) ASC LIMIT ?)"
    ));
    reactivate.addBindValue(userId);
    reactivate.addBindValue(limit);
    reactivate.exec();
}

class QtSqlDataProvider : public IDataProvider
{
public:
    QtSqlDataProvider()
    {
        DatabaseUtils::ensureDatabase();
        m_db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-backend"));
    }

    std::optional<RawMediaItem> fetchFeatured() override
    {
        if (!m_db.isOpen())
        {
            return std::nullopt;
        }

        QSqlQuery query(m_db);
        const QString heroSql = QStringLiteral(
            "SELECT t.id, t.type, t.name, t.description, t.age_rating, t.runtime_min, t.accent_color, "
            "IFNULL(m.thumbnail_url, '') AS thumbnail_url, IFNULL(m.video_url, '') AS video_url, "
            "IFNULL((SELECT g.name FROM genres g JOIN title_genres tg ON tg.genre_id = g.id "
            "WHERE tg.title_id = t.id ORDER BY g.name LIMIT 1), '') AS primary_genre "
            "FROM titles t LEFT JOIN media_files m ON m.title_id = t.id "
            "ORDER BY t.created_at DESC LIMIT 1");

        if (!query.exec(heroSql) || !query.next())
        {
            return std::nullopt;
        }

        return buildItem(query, query.value(8).toString().toStdString());
    }

    std::vector<CategoryWithItems> fetchCategories() override
    {
        std::vector<CategoryWithItems> result;
        if (!m_db.isOpen())
        {
            return result;
        }

        QSqlQuery genresQuery(m_db);
        if (!genresQuery.exec(QStringLiteral("SELECT id, name FROM genres ORDER BY name")))
        {
            return result;
        }

        while (genresQuery.next())
        {
            CategoryWithItems item;
            item.category.id = genresQuery.value(0).toInt();
            item.category.name = genresQuery.value(1).toString().toStdString();
            item.items = itemsForGenre(item.category.id, item.category.name);
            if (!item.items.empty())
            {
                result.push_back(std::move(item));
            }
        }

        return result;
    }

private:
    QSqlDatabase m_db;

    std::vector<RawMediaItem> itemsForGenre(int genreId, const std::string &genreName)
    {
        std::vector<RawMediaItem> items;
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral(
            "SELECT t.id, t.type, t.name, t.description, t.age_rating, t.runtime_min, t.accent_color, "
            "IFNULL(m.thumbnail_url, ''), IFNULL(m.video_url, '') "
            "FROM titles t "
            "JOIN title_genres tg ON tg.title_id = t.id "
            "LEFT JOIN media_files m ON m.title_id = t.id "
            "WHERE tg.genre_id = ? ORDER BY t.created_at DESC"));
        query.addBindValue(genreId);

        if (!query.exec())
        {
            return items;
        }

        while (query.next())
        {
            items.push_back(buildItem(query, genreName));
        }

        return items;
    }

    RawMediaItem buildItem(const QSqlQuery &query, const std::string &genreName)
    {
        RawMediaItem item;
        item.id = query.value(0).toInt();
        item.type = query.value(1).toString().toStdString();
        item.title = query.value(2).toString().toStdString();
        item.genre = genreName;
        item.description = query.value(3).toString().toStdString();
        item.rating = query.value(4).toString().toStdString();
        item.durationMinutes = query.value(5).toInt();
        item.accentColor = query.value(6).toString().toStdString();
        item.thumbnailUrl = DatabaseUtils::toFileUrl(query.value(7).toString()).toStdString();
        item.videoUrl = DatabaseUtils::toFileUrl(query.value(8).toString()).toStdString();
        return item;
    }
};

class QtAuthRepository : public IAuthRepository
{
public:
    QtAuthRepository()
    {
        DatabaseUtils::ensureDatabase();
        m_db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-auth"));
        ensureRoleColumn();
        ensureAdminUser("admin", "admin1234");
    }

    bool ensureAdminUser(const std::string &identifier, const std::string &password) override
    {
        if (!ensureOpen())
        {
            return false;
        }
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
        query.addBindValue(QString::fromStdString(identifier));
        if (query.exec() && query.next())
        {
            return true;
        }

        QSqlQuery insert(m_db);
        insert.prepare(QStringLiteral("INSERT INTO users (email, password, role) VALUES (?, ?, 'admin')"));
        insert.addBindValue(QString::fromStdString(identifier));
        insert.addBindValue(QString::fromStdString(password));
        return insert.exec();
    }

    std::optional<AuthUser> findUser(const std::string &identifier, const std::string &password) override
    {
        std::optional<AuthUser> result;
        if (!ensureOpen())
        {
            return result;
        }

        QSqlQuery query(m_db);
        query.prepare(QStringLiteral("SELECT role FROM users WHERE email = ? AND password = ? LIMIT 1"));
        query.addBindValue(QString::fromStdString(identifier));
        query.addBindValue(QString::fromStdString(password));

        if (query.exec() && query.next())
        {
            AuthUser user;
            user.identifier = identifier;
            user.role = query.value(0).toString().toStdString();
            result = user;
        }
        return result;
    }

    std::optional<AuthUser> createUser(const std::string &identifier, const std::string &password) override
    {
        std::optional<AuthUser> result;
        if (!ensureOpen())
        {
            return result;
        }

        if (identifier == "admin")
        {
            return result;
        }

        QSqlQuery exists(m_db);
        exists.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
        exists.addBindValue(QString::fromStdString(identifier));
        if (exists.exec() && exists.next())
        {
            return result;
        }

        QSqlQuery insert(m_db);
        insert.prepare(QStringLiteral("INSERT INTO users (email, password, role) VALUES (?, ?, 'user')"));
        insert.addBindValue(QString::fromStdString(identifier));
        insert.addBindValue(QString::fromStdString(password));
        if (insert.exec())
        {
            AuthUser user;
            user.identifier = identifier;
            user.role = "user";
            result = user;
        }
        return result;
    }

private:
    QSqlDatabase m_db;

    bool ensureOpen()
    {
        return m_db.isOpen() || m_db.open();
    }

    void ensureRoleColumn()
    {
        if (!ensureOpen())
        {
            return;
        }

        QSqlQuery infoQuery(m_db);
        if (!infoQuery.exec(QStringLiteral("PRAGMA table_info(users)")))
        {
            return;
        }

        bool hasRole = false;
        while (infoQuery.next())
        {
            if (infoQuery.value(1).toString() == QStringLiteral("role"))
            {
                hasRole = true;
                break;
            }
        }

        if (!hasRole)
        {
            QSqlQuery alter(m_db);
            alter.exec(QStringLiteral("ALTER TABLE users ADD COLUMN role TEXT NOT NULL DEFAULT 'user'"));
        }
    }
};

QVariantMap makeVariantItem(const MediaItem &item)
{
    QVariantMap map;
    map.insert(QStringLiteral("id"), item.id);
    map.insert(QStringLiteral("type"), QString::fromStdString(item.type));
    map.insert(QStringLiteral("title"), QString::fromStdString(item.title));
    map.insert(QStringLiteral("genre"), QString::fromStdString(item.genre));
    map.insert(QStringLiteral("duration"), QString::fromStdString(item.duration));
    map.insert(QStringLiteral("rating"), QString::fromStdString(item.rating));
    map.insert(QStringLiteral("description"), QString::fromStdString(item.description));
    map.insert(QStringLiteral("accentColor"), QString::fromStdString(item.accentColor));
    map.insert(QStringLiteral("thumbnailUrl"), QString::fromStdString(item.thumbnailUrl));
    map.insert(QStringLiteral("videoUrl"), QString::fromStdString(item.videoUrl));
    return map;
}
} // namespace

void Backend::loadApiKey()
{
    if (!m_openaiApiKey.isEmpty())
    {
        return;
    }

    QStringList candidates;
    candidates << QCoreApplication::applicationDirPath() + QStringLiteral("/config.json");
    candidates << QDir::currentPath() + QStringLiteral("/config.json");

    for (const QString &path : candidates)
    {
        QFile f(path);
        if (!f.exists())
        {
            continue;
        }
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        {
            continue;
        }
        const auto doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject())
        {
            continue;
        }
        const auto obj = doc.object();
        const auto key = obj.value(QStringLiteral("openaiApiKey")).toString().trimmed();
        if (!key.isEmpty())
        {
            m_openaiApiKey = key;
            break;
        }
    }
}

Backend::Backend(std::unique_ptr<IDataProvider> provider, QObject *parent)
    : QObject(parent)
    , m_service(std::move(provider))
    , m_authRepository(std::make_unique<QtAuthRepository>())
    , m_authService(m_authRepository.get())
    , m_searchService()
    , m_subscriptionService()
    , m_playbackService()
    , m_recoService()
{
    loadApiKey();
}

void Backend::reload()
{
    m_service.reload();
    emit dataChanged();
}

QVariantMap Backend::heroItem() const
{
    return toVariant(m_service.featuredItem());
}

QVariantList Backend::categories() const
{
    return toVariant(m_service.categories());
}

int Backend::activeProfileIdForUser(QSqlDatabase &db, int userId) const
{
    // Try stored active_profile_id
    int activeId = -1;
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("SELECT active_profile_id FROM users WHERE id = ? LIMIT 1"));
        q.addBindValue(userId);
        if (q.exec() && q.next())
        {
            activeId = q.value(0).toInt();
        }
    }

    auto profileExists = [&](int pid, bool requireActive) -> bool {
        if (pid <= 0)
            return false;
        QSqlQuery q(db);
        q.prepare(QStringLiteral("SELECT 1 FROM profiles WHERE id = ? AND user_id = ? %1 LIMIT 1")
                      .arg(requireActive ? QStringLiteral("AND IFNULL(is_active,1)=1") : QString()));
        q.addBindValue(pid);
        q.addBindValue(userId);
        return q.exec() && q.next();
    };

    if (profileExists(activeId, true))
    {
        return activeId;
    }

    // Pick oldest active profile
    {
        QSqlQuery pick(db);
        pick.prepare(QStringLiteral(
            "SELECT id FROM profiles WHERE user_id = ? AND IFNULL(is_active,1)=1 ORDER BY datetime(created_at) ASC LIMIT 1"));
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
    }

    // Fallback: any profile
    {
        QSqlQuery pick(db);
        pick.prepare(QStringLiteral(
            "SELECT id FROM profiles WHERE user_id = ? ORDER BY datetime(created_at) ASC LIMIT 1"));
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
    }

    // Create default profile if none
    QSqlQuery createProfile(db);
    createProfile.prepare(QStringLiteral(
        "INSERT INTO profiles (user_id, name, avatar_url, is_kid, is_active) VALUES (?, ?, '', 0, 1)"));
    createProfile.addBindValue(userId);
    createProfile.addBindValue(QStringLiteral("Profile 1"));
    if (createProfile.exec())
    {
        const int pid = createProfile.lastInsertId().toInt();
        QSqlQuery upd(db);
        upd.prepare(QStringLiteral("UPDATE users SET active_profile_id = ? WHERE id = ?"));
        upd.addBindValue(pid);
        upd.addBindValue(userId);
        upd.exec();
        return pid;
    }

    return -1;
}

QVariantMap Backend::authenticate(const QString &mode,
                                  const QString &role,
                                  const QString &identifier,
                                  const QString &password,
                                  const QString &confirmPassword)
{
    const auto result = m_authService.authenticate(mode.toStdString(),
                                                   role.toStdString(),
                                                   identifier.toStdString(),
                                                   password.toStdString(),
                                                   confirmPassword.toStdString());

    QVariantMap map;
    map.insert(QStringLiteral("success"), result.success);
    map.insert(QStringLiteral("message"), QString::fromStdString(result.message));
    map.insert(QStringLiteral("role"), QString::fromStdString(result.role.empty() ? "user" : result.role));
    return map;
}

QVariantList Backend::listUsers() const
{
    QVariantList users;
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-admin-list"));
    if (!db.isOpen())
    {
        return users;
    }

    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT email, role, created_at FROM users ORDER BY created_at DESC")))
    {
        return users;
    }

    while (query.next())
    {
        QVariantMap user;
        user.insert(QStringLiteral("email"), query.value(0).toString());
        user.insert(QStringLiteral("role"), query.value(1).toString());
        user.insert(QStringLiteral("createdAt"), query.value(2).toString());
        users.append(user);
    }
    return users;
}

QVariantList Backend::listGenres() const
{
    QVariantList genres;
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-admin-genres"));
    if (!db.isOpen())
    {
        return genres;
    }

    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT name FROM genres ORDER BY name")))
    {
        return genres;
    }

    while (query.next())
    {
        genres.append(query.value(0).toString());
    }
    return genres;
}

QVariantMap Backend::addGenre(const QString &name)
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-admin-add-genre"));
    if (!db.isOpen())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Genre name is required"));
        return result;
    }

    QSqlQuery exists(db);
    exists.prepare(QStringLiteral("SELECT id FROM genres WHERE lower(name) = lower(?) LIMIT 1"));
    exists.addBindValue(trimmed);
    if (exists.exec() && exists.next())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Genre already exists"));
        return result;
    }

    QSqlQuery insert(db);
    insert.prepare(QStringLiteral("INSERT INTO genres (name) VALUES (?)"));
    insert.addBindValue(trimmed);
    if (!insert.exec())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Failed to add genre"));
        return result;
    }

    result.insert(QStringLiteral("success"), true);
    result.insert(QStringLiteral("message"), QStringLiteral("Genre added"));
    return result;
}

QVariantMap Backend::addMovie(const QString &name,
                              const QString &description,
                              const QString &genre,
                              int runtimeMinutes,
                              const QString &thumbnailPath,
                              const QString &videoPath)
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-admin-add"));
    if (!db.isOpen())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    const QString trimmedName = name.trimmed();
    if (trimmedName.isEmpty())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Name is required"));
        return result;
    }

    const QString trimmedGenre = genre.trimmed();
    if (trimmedGenre.isEmpty())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Genre is required"));
        return result;
    }

    DatabaseUtils::ensureStorageDirectories();

    QSqlQuery genreQuery(db);
    genreQuery.prepare(QStringLiteral("SELECT id FROM genres WHERE name = ? LIMIT 1"));
    genreQuery.addBindValue(trimmedGenre);

    int genreId = -1;
    if (genreQuery.exec() && genreQuery.next())
    {
        genreId = genreQuery.value(0).toInt();
    }
    else
    {
        QSqlQuery insertGenre(db);
        insertGenre.prepare(QStringLiteral("INSERT INTO genres (name) VALUES (?)"));
        insertGenre.addBindValue(trimmedGenre);
        if (insertGenre.exec())
        {
            genreId = insertGenre.lastInsertId().toInt();
        }
    }

    QSqlQuery titleQuery(db);
    titleQuery.prepare(QStringLiteral(
        "INSERT INTO titles (type, name, description, age_rating, runtime_min, accent_color) "
        "VALUES ('movie', ?, ?, 'PG', ?, ?)"));
    titleQuery.addBindValue(trimmedName);
    titleQuery.addBindValue(description.trimmed());
    titleQuery.addBindValue(runtimeMinutes);
    titleQuery.addBindValue(QStringLiteral("#4F46E5"));

    if (!titleQuery.exec())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Failed to insert title"));
        return result;
    }

    const int titleId = titleQuery.lastInsertId().toInt();

    if (genreId > 0)
    {
        QSqlQuery linkQuery(db);
        linkQuery.prepare(QStringLiteral("INSERT INTO title_genres (title_id, genre_id) VALUES (?, ?)"));
        linkQuery.addBindValue(titleId);
        linkQuery.addBindValue(genreId);
        linkQuery.exec();
    }

    const QString storedVideoPath = copyMediaFile(videoPath, DatabaseUtils::videosDirectory(), QStringLiteral("video"));
    const QString storedThumbnailPath = copyMediaFile(thumbnailPath, DatabaseUtils::imagesDirectory(), QStringLiteral("thumb"));

    QSqlQuery mediaQuery(db);
    mediaQuery.prepare(QStringLiteral(
        "INSERT INTO media_files (title_id, video_url, thumbnail_url) VALUES (?, ?, ?)"));
    mediaQuery.addBindValue(titleId);
    mediaQuery.addBindValue(storedVideoPath);
    mediaQuery.addBindValue(storedThumbnailPath);
    mediaQuery.exec();

    result.insert(QStringLiteral("success"), true);
    result.insert(QStringLiteral("message"), QStringLiteral("Movie added"));

    // refresh cache for UI
    m_service.reload();
    emit dataChanged();
    return result;
}

QVariantMap Backend::setActiveProfile(const QString &identifier, int profileId) const
{
    QVariantMap res;
    res.insert(QStringLiteral("success"), false);

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-active-profile"));
    if (!db.isOpen())
    {
        res.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return res;
    }

    const QString email = identifier.trimmed();
    if (email.isEmpty() || profileId <= 0)
    {
        res.insert(QStringLiteral("message"), QStringLiteral("User and profile are required"));
        return res;
    }

    QSqlQuery userQuery(db);
    userQuery.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
    userQuery.addBindValue(email);
    if (!userQuery.exec() || !userQuery.next())
    {
        res.insert(QStringLiteral("message"), QStringLiteral("User not found"));
        return res;
    }
    const int userId = userQuery.value(0).toInt();

    // Ensure profile belongs to user; revive if inactive
    QSqlQuery profileQuery(db);
    profileQuery.prepare(QStringLiteral("SELECT IFNULL(is_active, 1) FROM profiles WHERE id = ? AND user_id = ? LIMIT 1"));
    profileQuery.addBindValue(profileId);
    profileQuery.addBindValue(userId);
    if (!profileQuery.exec() || !profileQuery.next())
    {
        res.insert(QStringLiteral("message"), QStringLiteral("Profile not found or inactive"));
        return res;
    }
    const bool wasActive = profileQuery.value(0).toInt() != 0;
    if (!wasActive)
    {
        QSqlQuery activate(db);
        activate.prepare(QStringLiteral("UPDATE profiles SET is_active = 1 WHERE id = ? AND user_id = ?"));
        activate.addBindValue(profileId);
        activate.addBindValue(userId);
        if (!activate.exec())
        {
            res.insert(QStringLiteral("message"), QStringLiteral("Profile not found or inactive"));
            return res;
        }
    }

    QSqlQuery update(db);
    update.prepare(QStringLiteral("UPDATE users SET active_profile_id = ? WHERE id = ?"));
    update.addBindValue(profileId);
    update.addBindValue(userId);
    if (!update.exec())
    {
        res.insert(QStringLiteral("message"), QStringLiteral("Failed to set active profile"));
        return res;
    }

    emit const_cast<Backend *>(this)->dataChanged();
    res.insert(QStringLiteral("success"), true);
    return res;
}

QVariantMap Backend::userProfile(const QString &identifier) const
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-user-profile"));
    if (!db.isOpen())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    const QString email = identifier.trimmed();
    if (email.isEmpty())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Identifier is required"));
        return result;
    }

    QSqlQuery userQuery(db);
    userQuery.prepare(QStringLiteral("SELECT id, email, created_at, role FROM users WHERE email = ? LIMIT 1"));
    userQuery.addBindValue(email);
    if (!userQuery.exec() || !userQuery.next())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User not found"));
        return result;
    }

    const int userId = userQuery.value(0).toInt();
    QVariantMap userInfo;
    userInfo.insert(QStringLiteral("email"), userQuery.value(1).toString());
    userInfo.insert(QStringLiteral("createdAt"), userQuery.value(2).toString());
    userInfo.insert(QStringLiteral("role"), userQuery.value(3).toString());
    result.insert(QStringLiteral("user"), userInfo);

    const int activeProfileId = activeProfileIdForUser(db, userId);
    result.insert(QStringLiteral("activeProfileId"), activeProfileId);

    QVariantMap subscription;
    QSqlQuery subQuery(db);
    subQuery.prepare(QStringLiteral(
        "SELECT sp.name, sp.price_month, sp.duration_days, sp.max_quality, sp.max_profiles, "
        "us.start_date, us.end_date, us.is_active "
        "FROM user_subscriptions us "
        "JOIN subscription_plans sp ON sp.id = us.plan_id "
        "WHERE us.user_id = ? AND us.is_active = 1 "
        "ORDER BY us.created_at DESC LIMIT 1"));
    subQuery.addBindValue(userId);
    if (subQuery.exec() && subQuery.next())
    {
        subscription.insert(QStringLiteral("planName"), subQuery.value(0).toString());
        subscription.insert(QStringLiteral("priceMonth"), subQuery.value(1).toDouble());
        subscription.insert(QStringLiteral("durationDays"), subQuery.value(2).toInt());
        subscription.insert(QStringLiteral("maxQuality"), subQuery.value(3).toString());
        subscription.insert(QStringLiteral("maxProfiles"), subQuery.value(4).toInt());
        subscription.insert(QStringLiteral("startDate"), subQuery.value(5).toString());
        subscription.insert(QStringLiteral("endDate"), subQuery.value(6).toString());
        subscription.insert(QStringLiteral("active"), subQuery.value(7).toInt() != 0);
    }
    result.insert(QStringLiteral("subscription"), subscription);

    QVariantList profiles;
    QSqlQuery profilesQuery(db);
    profilesQuery.prepare(QStringLiteral(
        "SELECT id, name, avatar_url, is_kid, created_at, IFNULL(is_active, 1) "
        "FROM profiles "
        "WHERE user_id = ? ORDER BY created_at DESC"));
    profilesQuery.addBindValue(userId);
    if (profilesQuery.exec())
    {
        while (profilesQuery.next())
        {
            QVariantMap p;
            p.insert(QStringLiteral("id"), profilesQuery.value(0).toInt());
            p.insert(QStringLiteral("name"), profilesQuery.value(1).toString());
            p.insert(QStringLiteral("avatarUrl"), DatabaseUtils::toFileUrl(profilesQuery.value(2).toString()));
            p.insert(QStringLiteral("isKid"), profilesQuery.value(3).toInt() != 0);
            p.insert(QStringLiteral("createdAt"), profilesQuery.value(4).toString());
            p.insert(QStringLiteral("isActive"), profilesQuery.value(5).toInt() != 0);
            profiles.append(p);
        }
    }
    result.insert(QStringLiteral("profiles"), profiles);

    QVariantList history;
    QSqlQuery historyQuery(db);
    historyQuery.prepare(QStringLiteral(
        "SELECT t.name, t.runtime_min, IFNULL(m.thumbnail_url, ''), IFNULL(m.video_url, ''), "
        "wh.position_sec, wh.is_finished, wh.updated_at "
        "FROM watch_history wh "
        "JOIN titles t ON t.id = wh.title_id "
        "LEFT JOIN media_files m ON m.title_id = t.id "
        "WHERE wh.profile_id = ? "
        "ORDER BY wh.updated_at DESC LIMIT 15"));
    historyQuery.addBindValue(activeProfileId);
    if (historyQuery.exec())
    {
        while (historyQuery.next())
        {
            QVariantMap h;
            h.insert(QStringLiteral("title"), historyQuery.value(0).toString());
            h.insert(QStringLiteral("runtime"), historyQuery.value(1).toInt());
            h.insert(QStringLiteral("thumbnailUrl"), DatabaseUtils::toFileUrl(historyQuery.value(2).toString()));
            h.insert(QStringLiteral("videoUrl"), DatabaseUtils::toFileUrl(historyQuery.value(3).toString()));
            h.insert(QStringLiteral("positionSec"), historyQuery.value(4).toInt());
            h.insert(QStringLiteral("finished"), historyQuery.value(5).toInt() != 0);
            h.insert(QStringLiteral("updatedAt"), historyQuery.value(6).toString());
            history.append(h);
        }
    }
    result.insert(QStringLiteral("history"), history);

    QVariantList myList;
    QSqlQuery listQuery(db);
    listQuery.prepare(QStringLiteral(
        "SELECT t.name, IFNULL(m.thumbnail_url, ''), IFNULL(m.video_url, ''), "
        "t.runtime_min, t.accent_color, l.added_at "
        "FROM my_list l "
        "JOIN titles t ON t.id = l.title_id "
        "LEFT JOIN media_files m ON m.title_id = t.id "
        "WHERE l.profile_id = ? "
        "ORDER BY l.added_at DESC LIMIT 20"));
    listQuery.addBindValue(activeProfileId);
    if (listQuery.exec())
    {
        while (listQuery.next())
        {
            QVariantMap item;
            item.insert(QStringLiteral("title"), listQuery.value(0).toString());
            item.insert(QStringLiteral("thumbnailUrl"), DatabaseUtils::toFileUrl(listQuery.value(1).toString()));
            item.insert(QStringLiteral("videoUrl"), DatabaseUtils::toFileUrl(listQuery.value(2).toString()));
            item.insert(QStringLiteral("runtime"), listQuery.value(3).toInt());
            item.insert(QStringLiteral("accentColor"), listQuery.value(4).toString());
            item.insert(QStringLiteral("addedAt"), listQuery.value(5).toString());
            myList.append(item);
        }
    }
    result.insert(QStringLiteral("myList"), myList);

    QVariantMap counts;
    int activeProfiles = 0;
    for (const auto &v : std::as_const(profiles))
    {
        if (v.toMap().value(QStringLiteral("isActive")).toBool())
        {
            ++activeProfiles;
        }
    }
    counts.insert(QStringLiteral("profiles"), activeProfiles);
    counts.insert(QStringLiteral("history"), history.size());
    counts.insert(QStringLiteral("myList"), myList.size());
    result.insert(QStringLiteral("counts"), counts);

    result.insert(QStringLiteral("success"), true);
    return result;
}

QVariantMap Backend::addToMyList(const QString &identifier, const QString &title) const
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-mylist-add"));
    if (!db.isOpen())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    const QString email = identifier.trimmed();
    const QString titleName = title.trimmed();
    if (email.isEmpty() || titleName.isEmpty())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User and title are required"));
        return result;
    }

    QSqlQuery userQuery(db);
    userQuery.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
    userQuery.addBindValue(email);
    if (!userQuery.exec() || !userQuery.next())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User not found"));
        return result;
    }
    const int userId = userQuery.value(0).toInt();

    const int profileId = activeProfileIdForUser(db, userId);
    if (profileId <= 0)
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Profile not found"));
        return result;
    }

    QSqlQuery titleQuery(db);
    titleQuery.prepare(QStringLiteral("SELECT id FROM titles WHERE lower(name) = lower(?) ORDER BY created_at DESC LIMIT 1"));
    titleQuery.addBindValue(titleName);
    if (!titleQuery.exec() || !titleQuery.next())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Title not found"));
        return result;
    }
    const int titleId = titleQuery.value(0).toInt();

    QSqlQuery exists(db);
    exists.prepare(QStringLiteral("SELECT 1 FROM my_list WHERE profile_id = ? AND title_id = ? LIMIT 1"));
    exists.addBindValue(profileId);
    exists.addBindValue(titleId);
    if (exists.exec() && exists.next())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Already in My List"));
        return result;
    }

    QSqlQuery insert(db);
    insert.prepare(QStringLiteral("INSERT INTO my_list (profile_id, title_id) VALUES (?, ?)"));
    insert.addBindValue(profileId);
    insert.addBindValue(titleId);
    if (!insert.exec())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Failed to add to My List"));
        return result;
    }

    result.insert(QStringLiteral("success"), true);
    result.insert(QStringLiteral("message"), QStringLiteral("Added to My List"));
    return result;
}

QVariantList Backend::listPlans() const
{
    QVariantList plans;
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-plans"));
    if (!db.isOpen())
    {
        return plans;
    }

    QSqlQuery seed(db);
    if (seed.exec(QStringLiteral("SELECT COUNT(1) FROM subscription_plans")) && seed.next())
    {
        if (seed.value(0).toInt() == 0)
        {
            QSqlQuery insert(db);
            insert.prepare(QStringLiteral(
                "INSERT INTO subscription_plans (name, price_month, duration_days, max_profiles, max_quality) "
                "VALUES "
                "('Basic', 9.99, 30, 1, 'HD'),"
                "('Standard', 14.99, 30, 2, 'Full HD'),"
                "('Premium', 19.99, 30, 4, '4K')"));
            insert.exec();
        }
    }

    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT id, name, price_month, duration_days, max_profiles, max_quality FROM subscription_plans ORDER BY price_month ASC")))
    {
        return plans;
    }

    while (query.next())
    {
        QVariantMap plan;
        plan.insert(QStringLiteral("id"), query.value(0).toInt());
        plan.insert(QStringLiteral("name"), query.value(1).toString());
        plan.insert(QStringLiteral("priceMonth"), query.value(2).toDouble());
        plan.insert(QStringLiteral("durationDays"), query.value(3).toInt());
        plan.insert(QStringLiteral("maxProfiles"), query.value(4).toInt());
        plan.insert(QStringLiteral("maxQuality"), query.value(5).toString());
        plans.append(plan);
    }
    return plans;
}

QVariantMap Backend::subscribePlan(const QString &identifier, int planId) const
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-plans-subscribe"));
    if (!db.isOpen())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    const QString email = identifier.trimmed();
    if (email.isEmpty() || planId <= 0)
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User and plan are required"));
        return result;
    }

    QSqlQuery userQuery(db);
    userQuery.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
    userQuery.addBindValue(email);
    if (!userQuery.exec() || !userQuery.next())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User not found"));
        return result;
    }
    const int userId = userQuery.value(0).toInt();

    QSqlQuery planQuery(db);
    planQuery.prepare(QStringLiteral("SELECT id, duration_days FROM subscription_plans WHERE id = ? LIMIT 1"));
    planQuery.addBindValue(planId);
    if (!planQuery.exec() || !planQuery.next())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Plan not found"));
        return result;
    }
    const int durationDays = planQuery.value(1).toInt();

    // deactivate previous
    QSqlQuery deactivate(db);
    deactivate.prepare(QStringLiteral("UPDATE user_subscriptions SET is_active = 0 WHERE user_id = ?"));
    deactivate.addBindValue(userId);
    deactivate.exec();

    const QDate startDate = QDate::currentDate();
    const QDate endDate = startDate.addDays(durationDays > 0 ? durationDays : 30);

    QSqlQuery insert(db);
    insert.prepare(QStringLiteral(
        "INSERT INTO user_subscriptions (user_id, plan_id, start_date, end_date, is_active) "
        "VALUES (?, ?, ?, ?, 1)"));
    insert.addBindValue(userId);
    insert.addBindValue(planId);
    insert.addBindValue(startDate.toString(Qt::ISODate));
    insert.addBindValue(endDate.toString(Qt::ISODate));
    if (!insert.exec())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Failed to subscribe"));
        return result;
    }

    result.insert(QStringLiteral("success"), true);
    result.insert(QStringLiteral("message"), QStringLiteral("Subscription activated"));
    return result;
}

QVariantMap Backend::unsubscribePlan(const QString &identifier) const
{
    return m_subscriptionService.unsubscribePlan(identifier);
}

QVariantMap Backend::recordPayment(const QString &identifier,
                                   int planId,
                                   const QString &method,
                                   const QString &payerName,
                                   const QString &phone,
                                   const QString &note) const
{
    Q_UNUSED(identifier)
    Q_UNUSED(planId)
    Q_UNUSED(method)
    Q_UNUSED(payerName)
    Q_UNUSED(phone)
    Q_UNUSED(note)
    QVariantMap result;
    result.insert(QStringLiteral("success"), true);
    result.insert(QStringLiteral("message"), QStringLiteral("결제 정보가 저장되었습니다 (demo)."));
    return result;
}

QVariantMap Backend::saveProfile(const QString &identifier,
                                 int profileId,
                                 const QString &name,
                                 const QString &avatarPath,
                                 bool isKid) const
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    DatabaseUtils::ensureDatabase();

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-profiles-save"));
    if (!db.isOpen())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    const QString trimmedEmail = identifier.trimmed();
    const QString trimmedName = name.trimmed();
    if (trimmedEmail.isEmpty() || trimmedName.isEmpty())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User and profile name are required"));
        return result;
    }

    const int userId = resolveUserId(db, trimmedEmail);
    if (userId < 0)
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User not found"));
        return result;
    }

    const int limit = profileLimitForUser(db, userId);

    int activeCount = 0;
    {
        QSqlQuery count(db);
        count.prepare(QStringLiteral("SELECT COUNT(1) FROM profiles WHERE user_id = ? AND IFNULL(is_active,1) = 1"));
        count.addBindValue(userId);
        if (count.exec() && count.next())
        {
            activeCount = count.value(0).toInt();
        }
    }

    QString storedAvatar;
    if (!avatarPath.trimmed().isEmpty())
    {
        storedAvatar = copyMediaFile(avatarPath, DatabaseUtils::imagesDirectory(), QStringLiteral("avatar"));
    }

    if (profileId > 0)
    {
        QSqlQuery update(db);
        update.prepare(QStringLiteral(
            "UPDATE profiles SET name = ?, avatar_url = COALESCE(?, avatar_url), is_kid = ?, is_active = 1 "
            "WHERE id = ? AND user_id = ?"));
        update.addBindValue(trimmedName);
        update.addBindValue(storedAvatar.isEmpty() ? QVariant() : QVariant(storedAvatar));
        update.addBindValue(isKid ? 1 : 0);
        update.addBindValue(profileId);
        update.addBindValue(userId);
        if (!update.exec() || update.numRowsAffected() == 0)
        {
            result.insert(QStringLiteral("message"), QStringLiteral("Failed to update profile"));
            return result;
        }
    }
    else
    {
        if (activeCount >= limit)
        {
            result.insert(QStringLiteral("message"), QStringLiteral("Profile limit reached for current plan"));
            return result;
        }

        QSqlQuery insert(db);
        insert.prepare(QStringLiteral(
            "INSERT INTO profiles (user_id, name, avatar_url, is_kid, is_active) "
            "VALUES (?, ?, ?, ?, 1)"));
        insert.addBindValue(userId);
        insert.addBindValue(trimmedName);
        insert.addBindValue(storedAvatar);
        insert.addBindValue(isKid ? 1 : 0);
        if (!insert.exec())
        {
            result.insert(QStringLiteral("message"), QStringLiteral("Failed to create profile"));
            return result;
        }
    }

    enforceProfileLimit(db, userId, limit);

    result.insert(QStringLiteral("success"), true);
    result.insert(QStringLiteral("message"), QStringLiteral("Profile saved"));
    return result;
}

QVariantMap Backend::recommendMovies(const QString &userText)
{
    QVariantMap res;
    res.insert(QStringLiteral("success"), false);
    res.insert(QStringLiteral("items"), QVariantList());
    res.insert(QStringLiteral("assistantText"), QString());
    res.insert(QStringLiteral("message"), QString());

    const QString queryText = userText.trimmed();
    if (queryText.isEmpty())
    {
        res.insert(QStringLiteral("message"), QStringLiteral("No prompt provided"));
        return res;
    }

    loadApiKey();

    QString assistantText;

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-chat-reco"));
    if (!db.isOpen() && !db.open())
    {
        res.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        res.insert(QStringLiteral("assistantText"), assistantText);
        return res;
    }

    const int limit = 10;
    // Pull candidate movies from DB (limit)
    QSqlQuery candidates(db);
    candidates.prepare(QStringLiteral(
        "SELECT t.id, t.type, t.name, t.description, IFNULL(t.age_rating, ''), "
        "IFNULL(t.runtime_min, 0), IFNULL(t.accent_color, ''), "
        "IFNULL(m.thumbnail_url, ''), IFNULL(m.video_url, ''), IFNULL(m.trailer_url, ''), "
        "strftime('%Y', t.created_at) "
        "FROM titles t LEFT JOIN media_files m ON m.title_id = t.id "
        "WHERE lower(t.type) = 'movie' "
        "ORDER BY t.created_at DESC, t.name ASC LIMIT ?"));
    candidates.addBindValue(limit > 0 ? limit * 3 : 30);
    QVariantList candidateList;
    QJsonArray candidateJson;
    if (candidates.exec())
    {
        while (candidates.next())
        {
            QVariantMap c;
            c.insert(QStringLiteral("id"), candidates.value(0).toInt());
            c.insert(QStringLiteral("type"), candidates.value(1).toString());
            c.insert(QStringLiteral("title"), candidates.value(2).toString());
            c.insert(QStringLiteral("description"), candidates.value(3).toString());
            c.insert(QStringLiteral("rating"), candidates.value(4).toString());
            c.insert(QStringLiteral("duration"), candidates.value(5).toInt() > 0 ? QString::number(candidates.value(5).toInt()) + QStringLiteral("분") : QString());
            c.insert(QStringLiteral("accentColor"), candidates.value(6).toString());
            c.insert(QStringLiteral("thumbnailUrl"), DatabaseUtils::toFileUrl(candidates.value(7).toString()));
            c.insert(QStringLiteral("videoUrl"), DatabaseUtils::toFileUrl(candidates.value(8).toString()));
            c.insert(QStringLiteral("trailerUrl"), DatabaseUtils::toFileUrl(candidates.value(9).toString()));
            c.insert(QStringLiteral("year"), candidates.value(10).toString());
            candidateList.append(c);

            QJsonObject cj;
            cj.insert(QStringLiteral("id"), candidates.value(0).toInt());
            cj.insert(QStringLiteral("title"), candidates.value(2).toString());
            cj.insert(QStringLiteral("year"), candidates.value(10).toString());
            candidateJson.append(cj);
        }
    }

    QHash<int, QString> reasons;
    QList<int> reasonOrder;

    // GPT call (with DB candidates)
    if (!m_openaiApiKey.isEmpty() && !candidateJson.isEmpty())
    {
        QNetworkRequest req(QUrl(QStringLiteral("https://api.openai.com/v1/chat/completions")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_openaiApiKey.toUtf8());

        QString userPrompt = QStringLiteral(
            "User request: \"%1\"\n"
            "You have a list of movies as JSON array, each contains only id, title, and year. "
            "Pick up to 5 that best fit, respond ONLY JSON array like "
            "[{\"id\":123, \"reason\":\"short Korean sentence why\"}, ...]. "
            "Use only ids from the list. Do not invent ids.\nMovies:\n%2")
                                  .arg(queryText, QString::fromUtf8(QJsonDocument(candidateJson).toJson(QJsonDocument::Compact)));

        QJsonArray messages;
        messages.append(QJsonObject{
            {QStringLiteral("role"), QStringLiteral("system")},
            {QStringLiteral("content"), QStringLiteral("너는 영화 추천 보조자다. 사용자가 준 리스트 안에서만 골라 한국어로 아주 짧은 이유를 JSON으로 반환한다.")}});
        messages.append(QJsonObject{
            {QStringLiteral("role"), QStringLiteral("user")},
            {QStringLiteral("content"), userPrompt}});

        QJsonObject payload{
            {QStringLiteral("model"), QStringLiteral("gpt-4o-mini")},
            {QStringLiteral("messages"), messages},
            {QStringLiteral("max_tokens"), 400},
            {QStringLiteral("temperature"), 0.6}};

        QNetworkReply *reply = m_network.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();

        if (reply->error() == QNetworkReply::NoError)
        {
            const auto bytes = reply->readAll();
            const auto doc = QJsonDocument::fromJson(bytes);
            const auto obj = doc.object();
            const auto choices = obj.value(QStringLiteral("choices")).toArray();
            if (!choices.isEmpty())
            {
                const auto msgObj = choices.at(0).toObject().value(QStringLiteral("message")).toObject();
                const auto content = msgObj.value(QStringLiteral("content")).toString().trimmed();
                assistantText = content;

                // Try parse JSON from content
                QJsonParseError perr;
                auto parseArray = [&](const QString &jsonText) {
                    QJsonParseError err;
                    const auto doc = QJsonDocument::fromJson(jsonText.toUtf8(), &err);
                    if (err.error == QJsonParseError::NoError && doc.isArray())
                        return doc.array();
                    return QJsonArray();
                };

                QJsonArray parsedArray = parseArray(content);

                // if content has extra text, try to extract JSON array substring
                if (parsedArray.isEmpty())
                {
                    const int l = content.indexOf('[');
                    const int r = content.lastIndexOf(']');
                    if (l != -1 && r != -1 && r > l)
                    {
                        parsedArray = parseArray(content.mid(l, r - l + 1));
                    }
                }

                if (!parsedArray.isEmpty())
                {
                    for (const auto &v : parsedArray)
                    {
                        const auto o = v.toObject();
                        const int id = o.value(QStringLiteral("id")).toInt();
                        const QString reason = o.value(QStringLiteral("reason")).toString();
                        if (id > 0)
                        {
                            reasons[id] = reason;
                            if (!reasonOrder.contains(id))
                            {
                                reasonOrder.append(id);
                            }
                        }
                    }
                }
            }
        }
        reply->deleteLater();
    }

    QVariantList items;
    // Preserve order from GPT (reasons map)
    if (!reasonOrder.isEmpty())
    {
        for (const int id : reasonOrder)
        {
            for (const auto &cVar : std::as_const(candidateList))
            {
                const auto c = cVar.toMap();
                if (c.value(QStringLiteral("id")).toInt() == id)
                {
                    QVariantMap item = c;
                    item.insert(QStringLiteral("reason"), reasons.value(id).isEmpty() ? tr("선택된 작품입니다.") : reasons.value(id));
                    items.append(item);
                    break;
                }
            }
        }
    }

    // Fallback to latest if GPT failed or empty
    if (items.isEmpty())
    {
        int added = 0;
        for (const auto &cVar : std::as_const(candidateList))
        {
            if (added >= limit)
                break;
            QVariantMap item = cVar.toMap();
            item.insert(QStringLiteral("reason"), QString());
            items.append(item);
            ++added;
        }
        if (assistantText.isEmpty())
        {
            assistantText = items.isEmpty()
                                ? tr("맞춤 추천을 찾지 못했어요. 다른 키워드로 시도해 보세요.")
                                : tr("목록에서 최근 작품을 보여드려요.");
        }
    }

    res.insert(QStringLiteral("success"), true);
    res.insert(QStringLiteral("items"), items);
    res.insert(QStringLiteral("assistantText"), assistantText);
    res.insert(QStringLiteral("message"), QStringLiteral("추천 완료"));
    return res;
}

QVariantList Backend::listEpisodes(int seriesId) const
{
    QVariantList episodes;

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-episodes-list"));
    if (!db.isOpen() || seriesId <= 0)
    {
        qDebug() << "[episodes] invalid series id" << seriesId << "db open:" << db.isOpen();
        return episodes;
    }

    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT season_number, episode_number, name, overview, air_date, runtime_min, still_image "
        "FROM episodes WHERE series_id = ? "
        "ORDER BY season_number ASC, episode_number ASC"));
    q.addBindValue(seriesId);
    if (!q.exec())
    {
        return episodes;
    }

    while (q.next())
    {
        QVariantMap ep;
        ep.insert(QStringLiteral("season"), q.value(0).toInt());
        ep.insert(QStringLiteral("episode"), q.value(1).toInt());
        ep.insert(QStringLiteral("name"), q.value(2).toString());
        ep.insert(QStringLiteral("overview"), q.value(3).toString());
        ep.insert(QStringLiteral("airDate"), q.value(4).toString());
        ep.insert(QStringLiteral("runtime"), q.value(5).toInt());
        ep.insert(QStringLiteral("stillImage"), DatabaseUtils::toFileUrl(q.value(6).toString()));
        episodes.append(ep);
    }

    qDebug() << "[episodes] loaded" << episodes.size() << "rows for series" << seriesId;
    return episodes;
}

QVariantMap Backend::recordSearch(const QString &identifier, const QString &query) const
{
    return m_searchService.recordSearch(identifier, query);
}

QVariantList Backend::listRecommendations(const QString &identifier, int limit) const
{
    return m_recoService.recommendations(identifier, limit);
}

void Backend::logPlayback(const QString &identifier, const QString &title, int positionSec, bool finished) const
{
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-playback"));
    if (!db.isOpen())
    {
        return;
    }

    const QString email = identifier.trimmed();
    const QString titleName = title.trimmed();
    if (email.isEmpty() || titleName.isEmpty())
    {
        return;
    }

    QSqlQuery userQuery(db);
    userQuery.prepare(QStringLiteral("SELECT id FROM users WHERE email = ? LIMIT 1"));
    userQuery.addBindValue(email);
    if (!userQuery.exec() || !userQuery.next())
    {
        return;
    }
    const int userId = userQuery.value(0).toInt();

    const int profileId = activeProfileIdForUser(db, userId);
    if (profileId <= 0)
    {
        return;
    }

    QSqlQuery titleQuery(db);
    titleQuery.prepare(QStringLiteral("SELECT id FROM titles WHERE lower(name) = lower(?) ORDER BY created_at DESC LIMIT 1"));
    titleQuery.addBindValue(titleName);
    if (!titleQuery.exec() || !titleQuery.next())
    {
        return;
    }
    const int titleId = titleQuery.value(0).toInt();

    QSqlQuery insert(db);
    insert.prepare(QStringLiteral(
        "INSERT INTO watch_history (profile_id, title_id, position_sec, is_finished, updated_at) "
        "VALUES (?, ?, ?, ?, datetime('now'))"));
    insert.addBindValue(profileId);
    insert.addBindValue(titleId);
    insert.addBindValue(positionSec);
    insert.addBindValue(finished ? 1 : 0);
    insert.exec();
}

std::unique_ptr<IDataProvider> Backend::createSqlProvider()
{
    return std::make_unique<QtSqlDataProvider>();
}

QVariantMap Backend::toVariant(const MediaItem &item) const
{
    return makeVariantItem(item);
}

QVariantList Backend::toVariant(const std::vector<MediaCategory> &categories) const
{
    QVariantList list;
    list.reserve(static_cast<int>(categories.size()));
    for (const auto &category : categories)
    {
        QVariantMap map;
        map.insert(QStringLiteral("name"), QString::fromStdString(category.name));

        QVariantList items;
        items.reserve(static_cast<int>(category.items.size()));
        for (const auto &item : category.items)
        {
            items.append(makeVariantItem(item));
        }

        map.insert(QStringLiteral("items"), items);
        list.append(map);
    }
    return list;
}
