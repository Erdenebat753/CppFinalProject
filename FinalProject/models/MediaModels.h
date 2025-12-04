#pragma once

#include <QString>
#include <QVector>

struct MediaItem
{
    int id{};
    QString type;
    QString title;
    QString genre;
    QString duration;
    QString rating;
    QString description;
    QString accentColor;
    QString thumbnailUrl;
    QString videoUrl;
    QString trailerUrl;
};

struct MediaCategory
{
    QString name;
    QVector<MediaItem> items;
};
