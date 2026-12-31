//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_file.cpp
//
//  @brief  Reads and writes the layout file that is kept next to a pattern.
//
//  @copyright
//  Copyright (C) 2026 Seamly, LLC
//  https://github.com/fashionfreedom/seamly2d
//
//  Seamly2D is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.
//
//  Seamly2D is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with Seamly2D. If not, see <http://www.gnu.org/licenses/>.
//---------------------------------------------------------------------------------------------------------------------

#include "layout_file.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <cmath>

namespace
{
const QString formatName = QStringLiteral("seamly2dlayout");

//---------------------------------------------------------------------------------------------------------------------
bool readNumber(const QJsonObject &object, const char *key, qreal &value)
{
    const QJsonValue json = object.value(QLatin1String(key));
    value = json.toDouble();
    return json.isDouble() && std::isfinite(value);
}

//---------------------------------------------------------------------------------------------------------------------
bool readBool(const QJsonObject &object, const char *key, bool &value)
{
    const QJsonValue json = object.value(QLatin1String(key));
    value = json.toBool();
    return json.isBool();
}

//---------------------------------------------------------------------------------------------------------------------
bool readSheet(const QJsonObject &object, LayoutSheet &sheet, QSet<quint32> &ids)
{
    qreal width = 0;
    qreal height = 0;
    if (!readNumber(object, "width", width) || !readNumber(object, "height", height) || width < 1 || height < 1
        || !object.value(QLatin1String("pieces")).isArray())
    {
        return false;
    }
    sheet.size = QSize(qRound(width), qRound(height));

    const QJsonArray pieces = object.value(QLatin1String("pieces")).toArray();
    for (const QJsonValue &value : pieces)
    {
        const QJsonObject piece = value.toObject();
        LayoutPlacement placement;
        qreal id = 0;
        qreal x = 0;
        qreal y = 0;
        if (!readNumber(piece, "id", id) || !readNumber(piece, "x", x) || !readNumber(piece, "y", y)
            || !readNumber(piece, "angle", placement.angle) || !readBool(piece, "mirrored", placement.mirrored)
            || !readBool(piece, "locked", placement.locked) || id < 1 || id > 0xFFFFFFFFu)
        {
            return false;
        }
        placement.pieceId = static_cast<quint32>(id);
        placement.center  = QPointF(x, y);

        if (ids.contains(placement.pieceId))
        {
            return false;
        }
        ids.insert(placement.pieceId);
        sheet.placements.append(placement);
    }
    return true;
}
}

//---------------------------------------------------------------------------------------------------------------------
QString layout_file::pathFor(const QString &patternPath)
{
    if (patternPath.isEmpty())
    {
        return QString();
    }
    const QFileInfo info(patternPath);
    return info.dir().filePath(info.completeBaseName() + QLatin1String(".sm2dlayout"));
}

//---------------------------------------------------------------------------------------------------------------------
bool layout_file::write(const QString &path, const LayoutDocument &document, QString &error)
{
    QJsonArray sheets;
    for (const LayoutSheet &sheet : document.sheets)
    {
        QJsonArray pieces;
        for (const LayoutPlacement &placement : sheet.placements)
        {
            pieces.append(QJsonObject{{"id", static_cast<qreal>(placement.pieceId)},
                                      {"x", placement.center.x()},
                                      {"y", placement.center.y()},
                                      {"angle", placement.angle},
                                      {"mirrored", placement.mirrored},
                                      {"locked", placement.locked}});
        }
        sheets.append(QJsonObject{{"width", sheet.size.width()},
                                  {"height", sheet.size.height()},
                                  {"pieces", pieces}});
    }

    const QJsonObject paper{{"width", document.paperSize.width()},
                            {"height", document.paperSize.height()},
                            {"marginLeft", document.margins.left()},
                            {"marginTop", document.margins.top()},
                            {"marginRight", document.margins.right()},
                            {"marginBottom", document.margins.bottom()},
                            {"ignoreMargins", document.ignoreMargins}};

    const QJsonObject root{{"format", formatName},
                           {"version", version},
                           {"paper", paper},
                           {"gap", document.gap},
                           {"autoCrop", document.autoCrop},
                           {"unitePages", document.unitePages},
                           {"textAsPaths", document.textAsPaths},
                           {"keepGrain", document.keepGrain},
                           {"sheets", sheets}};

    const QByteArray data = QJsonDocument(root).toJson();
    QSaveFile file(path); // Keeps the old file if writing fails.
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
    {
        error = file.errorString();
        return false;
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
layout_file::Status layout_file::read(const QString &path, LayoutDocument &document)
{
    if (!QFileInfo::exists(path))
    {
        return Status::Missing;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return Status::Damaged;
    }

    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    qreal fileVersion = 0;
    if (root.value(QLatin1String("format")).toString() != formatName || !readNumber(root, "version", fileVersion)
        || fileVersion < 1)
    {
        return Status::Damaged;
    }
    if (fileVersion > version)
    {
        return Status::Newer;
    }

    const QJsonObject paper = root.value(QLatin1String("paper")).toObject();
    LayoutDocument result;
    qreal width = 0;
    qreal height = 0;
    qreal left = 0;
    qreal top = 0;
    qreal right = 0;
    qreal bottom = 0;
    if (!readNumber(paper, "width", width) || !readNumber(paper, "height", height)
        || !readNumber(paper, "marginLeft", left) || !readNumber(paper, "marginTop", top)
        || !readNumber(paper, "marginRight", right) || !readNumber(paper, "marginBottom", bottom)
        || !readBool(paper, "ignoreMargins", result.ignoreMargins) || !readNumber(root, "gap", result.gap)
        || !readBool(root, "autoCrop", result.autoCrop) || !readBool(root, "unitePages", result.unitePages)
        || !readBool(root, "textAsPaths", result.textAsPaths)
        || !root.value(QLatin1String("sheets")).isArray())
    {
        return Status::Damaged;
    }
    result.keepGrain = root.value(QLatin1String("keepGrain")).toBool();
    result.paperSize = QSizeF(width, height);
    result.margins   = QMarginsF(left, top, right, bottom);

    QSet<quint32> ids;
    const QJsonArray sheets = root.value(QLatin1String("sheets")).toArray();
    for (const QJsonValue &value : sheets)
    {
        LayoutSheet sheet;
        if (!readSheet(value.toObject(), sheet, ids))
        {
            return Status::Damaged;
        }
        result.sheets.append(sheet);
    }

    document = result;
    return Status::Ok;
}
