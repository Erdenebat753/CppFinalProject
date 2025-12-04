#pragma once

#include <QVariant>
#include <QString>
#include <QVariantList>

class PlaybackService
{
public:
    PlaybackService() = default;

    QVariantMap logPlayback(const QString &email, const QString &title, int positionSec, bool finished) const;
    QVariantList recentWatchHistory(const QString &email, int limit = 10) const;

private:
    bool resolveUserAndProfile(const QString &email, int &userId, int &profileId, QString &error) const;
};

