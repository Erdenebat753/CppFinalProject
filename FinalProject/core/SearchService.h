#pragma once

#include <QVariantList>
#include <QString>

class SearchService
{
public:
    SearchService() = default;

    QVariantMap recordSearch(const QString &email, const QString &query) const;
    QVariantList recentSearches(const QString &email, int limit = 10) const;
    QVariantList recommendations(const QString &email, int limit = 12) const;

private:
    bool ensureTable() const;
    bool resolveUserId(const QString &email, int &userId, QString &error) const;
    QVariantList fetchTitlesByKeywords(const QStringList &keywords, int limit) const;
    QVariantList fetchLatestTitles(int limit) const;
};

