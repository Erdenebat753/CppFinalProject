#include "DatabaseUtils.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QTextStream>
#include <QUrl>

namespace
{
static const char *kDefaultConnectionName = "nebula-shared";

QString findProjectRoot()
{
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i)
    {
        if (dir.exists(QStringLiteral("FinalProject.sln")))
        {
            return dir.absolutePath();
        }
        if (!dir.cdUp())
        {
            break;
        }
    }
    return QCoreApplication::applicationDirPath();
}

bool executeSqlScript(const QString &path, QSqlDatabase &db)
{
    QFile file(path);
    if (!file.exists())
    {
        return false;
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    QTextStream stream(&file);
    QString statement;

    auto executeStatement = [&db](QString stmt) -> bool {
        stmt = stmt.trimmed();
        if (stmt.isEmpty())
        {
            return true;
        }

        if (stmt.endsWith(QLatin1Char(';')))
        {
            stmt.chop(1);
        }

        QSqlQuery query(db);
        if (!query.exec(stmt))
        {
            qWarning() << "SQL error:" << query.lastError().text() << "while executing" << stmt;
            return false;
        }
        return true;
    };

    while (!stream.atEnd())
    {
        const QString line = stream.readLine();
        const QString trimmed = line.trimmed();

        if (trimmed.startsWith(QStringLiteral("--")) || trimmed.startsWith(QStringLiteral("//")))
        {
            continue;
        }

        statement += line;
        statement.append(QLatin1Char('\n'));

        if (trimmed.endsWith(QLatin1Char(';')))
        {
            if (!executeStatement(statement))
            {
                return false;
            }
            statement.clear();
        }
    }

    if (!statement.trimmed().isEmpty())
    {
        if (!executeStatement(statement))
        {
            return false;
        }
    }

    return true;
}
} // namespace

namespace DatabaseUtils
{
QString projectRoot()
{
    static const QString root = findProjectRoot();
    return root;
}

QString schemaFilePath()
{
    // No schema bootstrap file; migrations handle structure.
    return QString();
}

QString databaseFilePath()
{
    QDir root(projectRoot());
    return root.filePath(QStringLiteral("FinalProject/data/streaming.db"));
}

QString imagesDirectory()
{
    QDir root(projectRoot());
    return root.filePath(QStringLiteral("FinalProject/data/images"));
}

QString videosDirectory()
{
    QDir root(projectRoot());
    return root.filePath(QStringLiteral("FinalProject/data/videos"));
}

QString toAbsoluteMediaPath(const QString &relativePath)
{
    if (relativePath.isEmpty())
    {
        return QString();
    }

    if (QDir::isAbsolutePath(relativePath))
    {
        return relativePath;
    }

    QDir base(QDir(projectRoot()).filePath(QStringLiteral("FinalProject")));

    // Prefer new data/ path; fallback to legacy location if missing
    const QString dataPath = base.filePath(QStringLiteral("data/") + relativePath);
    if (QFileInfo::exists(dataPath))
    {
        return dataPath;
    }

    const QString legacyPath = base.filePath(relativePath);
    return legacyPath;
}

QString toFileUrl(const QString &relativePath)
{
    const QString absolute = toAbsoluteMediaPath(relativePath);
    if (absolute.isEmpty())
    {
        return QString();
    }
    return QUrl::fromLocalFile(absolute).toString();
}

bool ensureStorageDirectories()
{
    bool ok = true;
    for (const QString &path : {QFileInfo(databaseFilePath()).absolutePath(), imagesDirectory(), videosDirectory()})
    {
        QDir dir(path);
        if (!dir.exists())
        {
            ok &= dir.mkpath(QStringLiteral("."));
        }
    }
    return ok;
}

bool ensureDatabase()
{
    if (!ensureStorageDirectories())
    {
        return false;
    }

    auto db = openDatabase(QStringLiteral("initializer"));
    if (!db.isValid())
    {
        return false;
    }

    if (!db.isOpen() && !db.open())
    {
        qWarning() << "Unable to open SQLite database" << db.lastError().text();
        return false;
    }

    const QString schemaPath = schemaFilePath();
    if (!schemaPath.isEmpty() && !executeSqlScript(schemaPath, db))
    {
        qWarning() << "Failed to execute schema" << schemaPath;
        return false;
    }

    if (!runMigrations())
    {
        qWarning() << "Migrations failed";
        return false;
    }

    return true;
}

QSqlDatabase openDatabase(const QString &connectionName)
{
    const QString name = connectionName.isEmpty() ? QString::fromLatin1(kDefaultConnectionName) : connectionName;

    QSqlDatabase db;
    if (QSqlDatabase::contains(name))
    {
        db = QSqlDatabase::database(name);
    }
    else
    {
        db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    }

    db.setDatabaseName(databaseFilePath());
    if (!db.isOpen())
    {
        if (!db.open())
        {
            qWarning() << "Failed to open database" << db.lastError().text();
        }
    }
    return db;
}

namespace
{
bool hasColumn(QSqlDatabase &db, const QString &table, const QString &column)
{
    QSqlQuery q(db);
    q.prepare(QStringLiteral("PRAGMA table_info(%1)").arg(table));
    if (!q.exec())
    {
        return false;
    }
    while (q.next())
    {
        if (q.value(1).toString() == column)
        {
            return true;
        }
    }
    return false;
}

bool ensureColumn(QSqlDatabase &db, const QString &table, const QString &column, const QString &type)
{
    if (hasColumn(db, table, column))
    {
        return true;
    }
    QSqlQuery q(db);
    const QString sql = QStringLiteral("ALTER TABLE %1 ADD COLUMN %2 %3").arg(table, column, type);
    if (!q.exec(sql))
    {
        qWarning() << "Failed to add column" << column << "to" << table << ":" << q.lastError().text();
        return false;
    }
    return true;
}
} // namespace

bool runMigrations()
{
    auto db = openDatabase(QStringLiteral("migrator"));
    if (!db.isOpen() && !db.open())
    {
        qWarning() << "Failed to open DB for migrations:" << db.lastError().text();
        return false;
    }

    bool ok = true;

    // titles extra metadata for TMDB syncing
    ok &= ensureColumn(db, QStringLiteral("titles"), QStringLiteral("tmdb_id"), QStringLiteral("INTEGER UNIQUE"));
    ok &= ensureColumn(db, QStringLiteral("titles"), QStringLiteral("original_title"), QStringLiteral("TEXT"));
    ok &= ensureColumn(db, QStringLiteral("titles"), QStringLiteral("original_lang"), QStringLiteral("TEXT"));
    ok &= ensureColumn(db, QStringLiteral("titles"), QStringLiteral("release_date"), QStringLiteral("TEXT"));
    ok &= ensureColumn(db, QStringLiteral("titles"), QStringLiteral("vote_average"), QStringLiteral("REAL"));
    ok &= ensureColumn(db, QStringLiteral("titles"), QStringLiteral("vote_count"), QStringLiteral("INTEGER"));
    ok &= ensureColumn(db, QStringLiteral("titles"), QStringLiteral("tagline"), QStringLiteral("TEXT"));
    ok &= ensureColumn(db, QStringLiteral("titles"), QStringLiteral("popularity"), QStringLiteral("REAL"));

    // profiles: active flag for plan-based limits
    ok &= ensureColumn(db, QStringLiteral("profiles"), QStringLiteral("is_active"), QStringLiteral("INTEGER DEFAULT 1"));
    // users: active profile selection
    ok &= ensureColumn(db, QStringLiteral("users"), QStringLiteral("active_profile_id"), QStringLiteral("INTEGER"));

    // media_files extra trailer fields (for TMDB trailers)
    ok &= ensureColumn(db, QStringLiteral("media_files"), QStringLiteral("trailer_key"), QStringLiteral("TEXT"));
    ok &= ensureColumn(db, QStringLiteral("media_files"), QStringLiteral("trailer_site"), QStringLiteral("TEXT"));
    ok &= ensureColumn(db, QStringLiteral("media_files"), QStringLiteral("trailer_url"), QStringLiteral("TEXT"));

    // episodes table for series
    {
        QSqlQuery q(db);
        const QString sql = QStringLiteral(
            "CREATE TABLE IF NOT EXISTS episodes ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "series_id INTEGER,"
            "season_number INTEGER,"
            "episode_number INTEGER,"
            "name TEXT,"
            "overview TEXT,"
            "air_date TEXT,"
            "runtime_min INTEGER,"
            "still_image TEXT,"
            "created_at TEXT DEFAULT (datetime('now')),"
            "FOREIGN KEY(series_id) REFERENCES titles(id) ON DELETE CASCADE"
            ")");
        if (!q.exec(sql))
        {
            qWarning() << "Failed to ensure episodes table:" << q.lastError().text();
            ok = false;
        }
    }

    return ok;
}
}
