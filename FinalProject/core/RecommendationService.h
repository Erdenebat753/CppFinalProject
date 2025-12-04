#pragma once

#include <QVariantList>
#include <QString>

class RecommendationService
{
public:
    RecommendationService() = default;

    QVariantList recommendations(const QString &email, int limit = 12) const;

private:
    QVariantList fetchTitlesByKeywords(const QStringList &keywords, int limit) const;
    QVariantList fetchLatestTitles(int limit) const;
    QStringList collectKeywords(const QString &email) const;
};

