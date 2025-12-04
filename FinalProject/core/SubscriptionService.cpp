#include "SubscriptionService.h"

#include "../shared/DatabaseUtils.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QDate>
#include <QVariantMap>
#include <QVariantList>
#include <QDebug>

namespace
{
// Keep oldest profiles active up to the plan limit, deactivate the newest overflow
void enforceProfileLimit(QSqlDatabase &db, int userId, int maxProfiles)
{
    if (!db.isOpen() && !db.open())
    {
        return;
    }

    const int limit = (maxProfiles <= 0) ? 1 : maxProfiles;

    // Deactivate all, then reactivate oldest N to keep deterministic order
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
} // namespace

bool SubscriptionService::resolveUserId(const QString &email, int &userId, QString &error) const
{
    userId = -1;
    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-subscriptions"));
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
    return true;
}

QVariantList SubscriptionService::listPlans() const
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

QVariantMap SubscriptionService::subscribePlan(const QString &email, int planId) const
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-plans-subscribe"));
    if (!db.isOpen())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    if (email.trimmed().isEmpty() || planId <= 0)
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User and plan are required"));
        return result;
    }

    int userId = -1;
    QString error;
    if (!resolveUserId(email, userId, error))
    {
        result.insert(QStringLiteral("message"), error);
        return result;
    }

    QSqlQuery planQuery(db);
    planQuery.prepare(QStringLiteral("SELECT id, duration_days, max_profiles FROM subscription_plans WHERE id = ? LIMIT 1"));
    planQuery.addBindValue(planId);
    if (!planQuery.exec() || !planQuery.next())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Plan not found"));
        return result;
    }
    const int durationDays = planQuery.value(1).toInt();
    const int maxProfiles = planQuery.value(2).toInt();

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

    enforceProfileLimit(db, userId, maxProfiles);

    result.insert(QStringLiteral("success"), true);
    result.insert(QStringLiteral("message"), QStringLiteral("Subscription activated"));
    return result;
}

QVariantMap SubscriptionService::unsubscribePlan(const QString &email) const
{
    QVariantMap result;
    result.insert(QStringLiteral("success"), false);

    auto db = DatabaseUtils::openDatabase(QStringLiteral("finalproject-plans-unsubscribe"));
    if (!db.isOpen())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Database unavailable"));
        return result;
    }

    if (email.trimmed().isEmpty())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("User is required"));
        return result;
    }

    int userId = -1;
    QString error;
    if (!resolveUserId(email, userId, error))
    {
        result.insert(QStringLiteral("message"), error);
        return result;
    }

    QSqlQuery deactivate(db);
    deactivate.prepare(QStringLiteral(
        "UPDATE user_subscriptions "
        "SET is_active = 0, end_date = IFNULL(end_date, date('now')) "
        "WHERE user_id = ? AND is_active = 1"));
    deactivate.addBindValue(userId);
    if (!deactivate.exec())
    {
        result.insert(QStringLiteral("message"), QStringLiteral("Failed to cancel subscription"));
        return result;
    }

    // Deactivate all profiles when subscription is cancelled
    QSqlQuery disableProfiles(db);
    disableProfiles.prepare(QStringLiteral("UPDATE profiles SET is_active = 0 WHERE user_id = ?"));
    disableProfiles.addBindValue(userId);
    disableProfiles.exec();

    result.insert(QStringLiteral("success"), true);
    result.insert(QStringLiteral("message"), QStringLiteral("Subscription cancelled"));
    return result;
}
