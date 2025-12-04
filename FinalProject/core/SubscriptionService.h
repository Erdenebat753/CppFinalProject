#pragma once

#include <QVariant>
#include <QVariantList>
#include <QString>

class SubscriptionService
{
public:
    SubscriptionService() = default;

    QVariantList listPlans() const;
    QVariantMap subscribePlan(const QString &email, int planId) const;
    QVariantMap unsubscribePlan(const QString &email) const;

private:
    bool resolveUserId(const QString &email, int &userId, QString &error) const;
};

