/***************************************************************************
 **  @file   pattern_editor.cpp
 **
 **  @brief  MCP tools that inspect and draw in the open pattern.
 **  @copyright
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **  Copyright (C) 2017-2026 Seamly2D project
 **  <https://github.com/fashionfreedom/seamly2d> All Rights Reserved.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Seamly2D is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Seamly2D.  If not, see <http://www.gnu.org/licenses/>.
 **
 **************************************************************************/


#include "pattern_editor.h"

#include <algorithm>
#include <functional>

#include <QDomElement>
#include <QDomNamedNodeMap>
#include <QHash>
#include <QJsonArray>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QSharedPointer>
#include <QStringList>
#include <QUndoCommand>
#include <QUndoStack>
#include <QtMath>

#include "../core/application_2d.h"
#include "../xml/vpattern.h"
#include "../../../libs/ifc/exception/vexception.h"
#include "../../../libs/ifc/ifcdef.h"
#include "../../../libs/ifc/xml/vabstractpattern.h"
#include "../../../libs/qmuparser/qmuparsererror.h"
#include "../../../libs/vgeometry/vabstractcurve.h"
#include "../../../libs/vgeometry/varc.h"
#include "../../../libs/vgeometry/vcubicbezier.h"
#include "../../../libs/vgeometry/vpointf.h"
#include "../../../libs/vpatterndb/calculator.h"
#include "../../../libs/vpatterndb/vcontainer.h"
#include "../../../libs/vpatterndb/variables/custom_variable.h"
#include "../../../libs/vpatterndb/variables/vinternalvariable.h"
#include "../../../libs/vpatterndb/variables/vlinelength.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/intersect_arc_line_tool.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/intersect_circles_tool.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/intersect_circletangent_tool.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/point_intersectxy_tool.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toolcut/vtoolcutarc.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toolcut/vtoolcutspline.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toolcut/vtoolcutsplinepath.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoolalongline.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoolbisector.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoolcurveintersectaxis.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoolheight.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoollineintersectaxis.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoolnormal.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoolshoulderpoint.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/vtoollineintersect.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/vtoolpointfromarcandtangent.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/vtoolpointofintersectionarcs.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/vtoolpointofintersectioncurves.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/vtooltriangle.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoolendline.h"
#include "../../../libs/vpatterndb/floatItemData/vgrainlinedata.h"
#include "../../../libs/vpatterndb/floatItemData/vpiecelabeldata.h"
#include "../../../libs/vpatterndb/vpiece.h"
#include "../../../libs/vpatterndb/vpiecenode.h"
#include "../../../libs/vpatterndb/vpiecepath.h"
#include "../../../libs/vtools/tools/nodeDetails/anchorpoint_tool.h"
#include "../../../libs/vtools/tools/nodeDetails/internal_path_tool.h"
#include "../../../libs/vtools/tools/pattern_piece_tool.h"
#include "../../../libs/vtools/tools/vabstracttool.h"
#include "../../../libs/vtools/tools/drawTools/toolcurve/vtoolarc.h"
#include "../../../libs/vtools/tools/drawTools/toolcurve/vtoolcubicbezier.h"
#include "../../../libs/vtools/tools/drawTools/toolcurve/vtoolellipticalarc.h"
#include "../../../libs/vtools/tools/drawTools/toolcurve/vtoolspline.h"
#include "../../../libs/vtools/tools/drawTools/toolcurve/vtoolsplinepath.h"
#include "../../../libs/vtools/tools/drawTools/vtoolline.h"
#include "../../../libs/vtools/undocommands/deletepiece.h"
#include "../../../libs/vtools/undocommands/deltool.h"
#include "../../../libs/vtools/undocommands/savepieceoptions.h"
#include "../../../libs/vtools/undocommands/savetooloptions.h"
#include "../../../libs/vwidgets/vmaingraphicsscene.h"

namespace
{
const int steps_max = 50;
const double rounding_factor = 1000.0;

/// Everything a tool needs from the open pattern.
struct PatternContext
{
    VAbstractPattern   *doc = nullptr;
    VContainer         *data = nullptr;
    VMainGraphicsScene *scene = nullptr;
    QString             error;

    bool isValid() const
    {
        return error.isEmpty();
    }
};

/// Arguments of an `add_point` call, checked by `parsePointRequest`.
struct PointRequest
{
    QString type;
    QString name;
    QString length;
    QString angle;
    quint32 base_id = NULL_ID;
    quint32 second_id = NULL_ID;
    quint32 third_id = NULL_ID;
    quint32 fourth_id = NULL_ID;
    QString radius1;
    QString radius2;
    QString direction = QStringLiteral("forward");   ///< cutCurve: counted from the start
    double  angle_value = 0;
    CrossCirclesPoint crossing = CrossCirclesPoint::FirstPoint;
    VCrossCurvesPoint vertical = VCrossCurvesPoint::HighestPoint;
    HCrossCurvesPoint horizontal = HCrossCurvesPoint::LeftmostPoint;
    QString error;
};

//---------------------------------------------------------------------------------------------------------------------
/// Collects the open pattern; sets `error` when there is none or it has no draft block yet.
PatternContext currentContext(bool need_draft_block)
{
    PatternContext context;
    context.doc = qApp->getCurrentDocument();
    context.data = qApp->getCurrentData();
    context.scene = qobject_cast<VMainGraphicsScene *>(qApp->getCurrentScene());
    if (context.doc == nullptr || context.data == nullptr || context.scene == nullptr)
    {
        context.error = QStringLiteral("No pattern is open in Seamly2D.");
    }
    else if (need_draft_block && context.doc->getActiveDraftBlockName().isEmpty())
    {
        context.error = QStringLiteral("The pattern has no draft block yet. Create one in Seamly2D first (a base "
                                       "point is created with it), then draw the other points.");
    }
    return context;
}

//---------------------------------------------------------------------------------------------------------------------
double round3(double value)
{
    return qRound64(value * rounding_factor) / rounding_factor;
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject pointJson(quint32 id, const VPointF &point)
{
    return QJsonObject{{QStringLiteral("id"), static_cast<qint64>(id)},
                       {QStringLiteral("name"), point.name()},
                       {QStringLiteral("x"), round3(qApp->fromPixel(point.x()))},
                       {QStringLiteral("y"), round3(qApp->fromPixel(point.y()))}};
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject attributesOf(const QDomElement &element)
{
    QJsonObject result;
    const QDomNamedNodeMap attributes = element.attributes();
    for (int i = 0; i < attributes.count(); ++i)
    {
        const QDomAttr attribute = attributes.item(i).toAttr();
        result.insert(attribute.name(), attribute.value());
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QString stringArg(const QJsonObject &arguments, const char *key)
{
    return arguments.value(QLatin1String(key)).toString().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads an id argument and checks that it refers to an existing point of the active draft block.
bool pointArg(const PatternContext &context, const QJsonObject &arguments, const char *key, quint32 &id,
              QString &error)
{
    bool is_valid = false;
    const QJsonValue value = arguments.value(QLatin1String(key));
    if (!value.isDouble() || value.toDouble() < 1 || value.toDouble() != qFloor(value.toDouble()))
    {
        error = QStringLiteral("'%1' is required and must be the id of an existing point (see list_objects).")
                    .arg(QLatin1String(key));
    }
    else
    {
        id = static_cast<quint32>(value.toDouble());
        try
        {
            const QSharedPointer<VGObject> object = context.data->GetGObject(id);
            is_valid = !object.isNull() && object->getType() == GOType::Point;
            if (!is_valid)
            {
                error = QStringLiteral("'%1' = %2 is not a point.").arg(QLatin1String(key)).arg(id);
            }
        }
        catch (const VException &)
        {
            error = QStringLiteral("'%1' = %2 does not exist in the active draft block (see list_objects).")
                        .arg(QLatin1String(key)).arg(id);
        }
    }
    return is_valid;
}

//---------------------------------------------------------------------------------------------------------------------
/// Evaluates a formula without ever opening the "fix formula" dialog. Sets `error` when it is invalid, otherwise
/// `value` to the result.
bool formulaValue(const QHash<QString, QSharedPointer<VInternalVariable>> &variables, const QString &name,
                  const QString &formula, double &value, QString &error)
{
    bool is_valid = false;
    if (formula.isEmpty())
    {
        error = QStringLiteral("'%1' is required (a number or a formula such as \"10\" or \"waist_circ/4\").")
                    .arg(name);
    }
    else
    {
        try
        {
            Calculator calculator;
            value = calculator.EvalFormula(&variables, formula);
            is_valid = !qIsInf(value) && !qIsNaN(value);
            if (!is_valid)
            {
                error = QStringLiteral("Formula for '%1' (\"%2\") has no finite value.").arg(name, formula);
            }
        }
        catch (const qmu::QmuParserError &exception)
        {
            error = QStringLiteral("Invalid formula for '%1' (\"%2\"): %3").arg(name, formula, exception.GetMsg());
        }
    }
    return is_valid;
}

//---------------------------------------------------------------------------------------------------------------------
/// Like formulaValue(), for callers that only need to know whether the formula is valid.
bool checkFormula(const QHash<QString, QSharedPointer<VInternalVariable>> &variables, const QString &name,
                  const QString &formula, QString &error)
{
    double value = 0;
    return formulaValue(variables, name, formula, value, error);
}

//---------------------------------------------------------------------------------------------------------------------
/// True if the element draws a visible line between the points `a` and `b`: either a `line` element, or an endLine
/// or alongLine point that is drawn together with a line from its base point.
bool drawsLineBetween(const QDomElement &element, quint32 a, quint32 b)
{
    quint32 from = NULL_ID;
    quint32 to = NULL_ID;
    if (element.tagName() == QLatin1String("line"))
    {
        from = element.attribute(AttrFirstPoint).toUInt();
        to = element.attribute(AttrSecondPoint).toUInt();
    }
    else if (element.tagName() == QLatin1String("point"))
    {
        const QString type = element.attribute(AttrType);
        to = element.attribute(QStringLiteral("id")).toUInt();
        if (type == VToolEndLine::ToolType)
        {
            from = element.attribute(AttrBasePoint).toUInt();
        }
        else if (type == VToolAlongLine::ToolType)
        {
            from = element.attribute(AttrFirstPoint).toUInt();
        }
    }
    return from != NULL_ID && to != NULL_ID && ((from == a && to == b) || (from == b && to == a));
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject stringProperty(const QString &description)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                       {QStringLiteral("description"), description}};
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject idProperty(const QString &description)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")},
                       {QStringLiteral("minimum"), 1},
                       {QStringLiteral("description"), description}};
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject emptySchema()
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                       {QStringLiteral("properties"), QJsonObject()}};
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads the id of an element of the calculation section and adds name and position when it is a point.
void addPointDetails(const PatternContext &context, quint32 id, QJsonObject &item)
{
    item.insert(QStringLiteral("id"), static_cast<qint64>(id));
    try
    {
        const QSharedPointer<VGObject> object = context.data->GetGObject(id);
        if (!object.isNull() && object->getType() == GOType::Point)
        {
            const QJsonObject position = pointJson(id, *context.data->GeometricObject<VPointF>(id));
            item.insert(QStringLiteral("name"), position.value(QStringLiteral("name")));
            item.insert(QStringLiteral("x"), position.value(QStringLiteral("x")));
            item.insert(QStringLiteral("y"), position.value(QStringLiteral("y")));
        }
    }
    catch (const VException &)
    {
        // Not a geometric object of the container (for example a line); the definition is enough.
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Filters of `list_objects`; an empty member means "no filter".
struct ObjectFilter
{
    QString element;
    QString type;
    QString name_contains;
    QSet<quint32> ids;
    QString error;

    bool accepts(const QDomElement &element_node) const
    {
        const bool element_ok = element.isEmpty() || element_node.tagName() == element;
        const bool type_ok = type.isEmpty() || element_node.attribute(AttrType) == type;
        const bool name_ok = name_contains.isEmpty()
            || element_node.attribute(QStringLiteral("name")).contains(name_contains, Qt::CaseInsensitive);
        const bool id_ok = ids.isEmpty() || ids.contains(element_node.attribute(QStringLiteral("id")).toUInt());
        return element_ok && type_ok && name_ok && id_ok;
    }
};

//---------------------------------------------------------------------------------------------------------------------
ObjectFilter parseObjectFilter(const QJsonObject &arguments)
{
    ObjectFilter filter;
    filter.element = stringArg(arguments, "element");
    filter.type = stringArg(arguments, "type");
    filter.name_contains = stringArg(arguments, "name_contains");
    const QJsonValue ids_value = arguments.value(QStringLiteral("ids"));
    if (ids_value.isArray())
    {
        const QJsonArray ids = ids_value.toArray();
        for (const QJsonValue &id : ids)
        {
            filter.ids.insert(static_cast<quint32>(id.toDouble()));
        }
    }
    else if (!ids_value.isUndefined() && !ids_value.isNull())
    {
        filter.error = QStringLiteral("'ids' must be an array of object ids.");
    }
    return filter;
}

//---------------------------------------------------------------------------------------------------------------------
/// One entry of `list_objects`: element type, stored definition, child elements and, for points, the position.
QJsonObject objectJson(const PatternContext &context, const QDomElement &element)
{
    // Presentation details do not matter for constructing; leave them out.
    static const QStringList noise{QStringLiteral("mx"), QStringLiteral("my"), QStringLiteral("showPointName"),
                                   QStringLiteral("showLabel"), QStringLiteral("lineColor"),
                                   QStringLiteral("lineWeight"), QStringLiteral("penStyle"), QStringLiteral("color")};
    QJsonObject definition = attributesOf(element);
    for (const QString &key : noise)
    {
        definition.remove(key);
    }
    QJsonObject item{{QStringLiteral("element"), element.tagName()}, {QStringLiteral("definition"), definition}};

    QJsonArray children;
    for (QDomNode child = element.firstChild(); !child.isNull(); child = child.nextSibling())
    {
        if (child.isElement() && child.toElement().tagName() != QLatin1String("node"))
        {
            children.append(attributesOf(child.toElement()));
        }
    }
    if (!children.isEmpty())
    {
        item.insert(QStringLiteral("children"), children);
    }

    bool is_id = false;
    const quint32 id = element.attribute(QStringLiteral("id")).toUInt(&is_id);
    if (is_id)
    {
        addPointDetails(context, id, item);
    }
    return item;
}

//---------------------------------------------------------------------------------------------------------------------
/// A number or a formula argument as text.
QString formulaText(const QJsonObject &arguments, const char *key)
{
    const QJsonValue value = arguments.value(QLatin1String(key));
    return value.isDouble() ? QString::number(value.toDouble()) : value.toString().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
QPointF positionOf(const PatternContext &context, quint32 id)
{
    return static_cast<QPointF>(*context.data->GeometricObject<VPointF>(id));
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads an object id argument (not checked for its kind).
bool objectArg(const QJsonObject &arguments, const char *key, quint32 &id, QString &error)
{
    const QJsonValue value = arguments.value(QLatin1String(key));
    const bool is_id = value.isDouble() && value.toDouble() >= 1 && value.toDouble() == qFloor(value.toDouble());
    if (is_id)
    {
        id = static_cast<quint32>(value.toDouble());
    }
    else
    {
        error = QStringLiteral("'%1' is required: an object id (see list_objects).").arg(QLatin1String(key));
    }
    return is_id;
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads several point ids; stops at the first one that is missing or not a point of the draft block.
bool pointArgs(const PatternContext &context, const QJsonObject &arguments,
               const std::initializer_list<std::pair<const char *, quint32 *>> &targets, QString &error)
{
    bool all_found = true;
    for (auto it = targets.begin(); it != targets.end() && all_found; ++it)
    {
        all_found = pointArg(context, arguments, it->first, *it->second, error);
    }
    return all_found;
}

//---------------------------------------------------------------------------------------------------------------------
QSharedPointer<VArc> arcOf(const PatternContext &context, quint32 id)
{
    QSharedPointer<VArc> arc;
    try
    {
        const QSharedPointer<VGObject> object = context.data->GetGObject(id);
        if (!object.isNull() && object->getType() == GOType::Arc)
        {
            arc = context.data->GeometricObject<VArc>(id);
        }
    }
    catch (const VException &)
    {
        // not an object of this draft block
    }
    return arc;
}

//---------------------------------------------------------------------------------------------------------------------
QSharedPointer<VAbstractCurve> curveOf(const PatternContext &context, quint32 id)
{
    QSharedPointer<VAbstractCurve> curve;
    try
    {
        curve = context.data->GeometricObject<VAbstractCurve>(id);
    }
    catch (const VException &)
    {
        // not an object of this draft block
    }
    return curve;
}

//---------------------------------------------------------------------------------------------------------------------
/// "first" / "second" (default first) for the two solutions of circle and tangent types.
void readCrossing(const QJsonObject &arguments, PointRequest &request)
{
    const QString crossing = stringArg(arguments, "crossing").isEmpty() ? QStringLiteral("first")
                                                                        : stringArg(arguments, "crossing").toLower();
    if (crossing != QLatin1String("first") && crossing != QLatin1String("second"))
    {
        request.error = QStringLiteral("'crossing' must be \"first\" or \"second\" (which of the two "
                                       "intersections).");
    }
    request.crossing = crossing == QLatin1String("second") ? CrossCirclesPoint::SecondPoint
                                                           : CrossCirclesPoint::FirstPoint;
}

//---------------------------------------------------------------------------------------------------------------------
using PointVariables = QHash<QString, QSharedPointer<VInternalVariable>>;
using PointParser = void (*)(const PatternContext &, const QJsonObject &, const PointVariables &, PointRequest &);

//---------------------------------------------------------------------------------------------------------------------
void parseNormal(const PatternContext &context, const QJsonObject &arguments, const PointVariables &variables,
                 PointRequest &request)
{
    double ignored = 0;
    if (pointArgs(context, arguments, {{"base_point_id", &request.base_id}, {"second_point_id", &request.second_id}},
                  request.error))
    {
        if (request.base_id == request.second_id)
        {
            request.error = QStringLiteral("'base_point_id' and 'second_point_id' must differ.");
        }
        else if (formulaValue(variables, QStringLiteral("length"), request.length, ignored, request.error))
        {
            formulaValue(variables, QStringLiteral("angle"), request.angle, request.angle_value, request.error);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseBisector(const PatternContext &context, const QJsonObject &arguments, const PointVariables &variables,
                   PointRequest &request)
{
    double ignored = 0;
    if (pointArgs(context, arguments, {{"first_point_id", &request.base_id}, {"vertex_point_id", &request.second_id},
                                       {"third_point_id", &request.third_id}}, request.error))
    {
        if (request.base_id == request.second_id || request.second_id == request.third_id
            || request.base_id == request.third_id)
        {
            request.error = QStringLiteral("'first_point_id', 'vertex_point_id' and 'third_point_id' must be three "
                                           "different points.");
        }
        else
        {
            formulaValue(variables, QStringLiteral("length"), request.length, ignored, request.error);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseLineIntersect(const PatternContext &context, const QJsonObject &arguments, const PointVariables &,
                        PointRequest &request)
{
    if (pointArgs(context, arguments, {{"line1_point1_id", &request.base_id}, {"line1_point2_id", &request.second_id},
                                       {"line2_point1_id", &request.third_id},
                                       {"line2_point2_id", &request.fourth_id}}, request.error))
    {
        QPointF crossing;
        const QLineF line1(positionOf(context, request.base_id), positionOf(context, request.second_id));
        const QLineF line2(positionOf(context, request.third_id), positionOf(context, request.fourth_id));
        const QLineF::IntersectType kind = line1.intersects(line2, &crossing);
        if (request.base_id == request.second_id || request.third_id == request.fourth_id)
        {
            request.error = QStringLiteral("Each line needs two different points.");
        }
        else if (kind != QLineF::BoundedIntersection && kind != QLineF::UnboundedIntersection)
        {
            request.error = QStringLiteral("The two lines are parallel and do not intersect.");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseHeight(const PatternContext &context, const QJsonObject &arguments, const PointVariables &,
                 PointRequest &request)
{
    if (pointArgs(context, arguments, {{"base_point_id", &request.base_id}, {"line_point1_id", &request.second_id},
                                       {"line_point2_id", &request.third_id}}, request.error)
        && request.second_id == request.third_id)
    {
        request.error = QStringLiteral("'line_point1_id' and 'line_point2_id' must differ.");
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseLineIntersectAxis(const PatternContext &context, const QJsonObject &arguments,
                            const PointVariables &variables, PointRequest &request)
{
    if (pointArgs(context, arguments, {{"base_point_id", &request.base_id}, {"first_point_id", &request.second_id},
                                       {"second_point_id", &request.third_id}}, request.error)
        && formulaValue(variables, QStringLiteral("angle"), request.angle, request.angle_value, request.error))
    {
        QLineF axis(positionOf(context, request.base_id), positionOf(context, request.base_id) + QPointF(100, 0));
        axis.setAngle(request.angle_value);
        if (request.second_id == request.third_id)
        {
            request.error = QStringLiteral("'first_point_id' and 'second_point_id' must differ.");
        }
        else if (VToolLineIntersectAxis::FindPoint(axis, QLineF(positionOf(context, request.second_id),
                                                                positionOf(context, request.third_id))).isNull())
        {
            request.error = QStringLiteral("The axis through the base point at this angle does not cross the line "
                                           "(they are parallel).");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseCurveIntersectAxis(const PatternContext &context, const QJsonObject &arguments,
                             const PointVariables &variables, PointRequest &request)
{
    if (pointArg(context, arguments, "base_point_id", request.base_id, request.error)
        && formulaValue(variables, QStringLiteral("angle"), request.angle, request.angle_value, request.error)
        && objectArg(arguments, "curve_id", request.second_id, request.error))
    {
        const QSharedPointer<VAbstractCurve> curve = curveOf(context, request.second_id);
        QPointF crossing;
        if (curve.isNull())
        {
            request.error = QStringLiteral("'curve_id' = %1 is not a curve or arc of the active draft block.")
                                .arg(request.second_id);
        }
        else if (!VToolCurveIntersectAxis::FindPoint(positionOf(context, request.base_id), request.angle_value,
                                                     curve, &crossing))
        {
            request.error = QStringLiteral("The axis through the base point at this angle does not cross the curve.");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// The kind of the object with `id`, or GOType::Unknown when there is none in the draft block.
GOType kindOf(const PatternContext &context, quint32 id)
{
    GOType kind = GOType::Unknown;
    try
    {
        const QSharedPointer<VGObject> object = context.data->GetGObject(id);
        kind = object.isNull() ? GOType::Unknown : object->getType();
    }
    catch (const VException &)
    {
        // not an object of this draft block
    }
    return kind;
}

//---------------------------------------------------------------------------------------------------------------------
void parseCutCurve(const PatternContext &context, const QJsonObject &arguments, const PointVariables &variables,
                   PointRequest &request)
{
    if (objectArg(arguments, "curve_id", request.base_id, request.error))
    {
        const GOType kind = kindOf(context, request.base_id);
        const QString from = stringArg(arguments, "from").isEmpty() ? QStringLiteral("start")
                                                                    : stringArg(arguments, "from").toLower();
        double length = 0;
        if (kind != GOType::Spline && kind != GOType::CubicBezier && kind != GOType::SplinePath
            && kind != GOType::CubicBezierPath && kind != GOType::Arc)
        {
            request.error = QStringLiteral("'curve_id' = %1 is not a spline, path or arc of the active draft block.")
                                .arg(request.base_id);
        }
        else if (formulaValue(variables, QStringLiteral("length"), request.length, length, request.error))
        {
            const double curve_length =
                qApp->fromPixel(context.data->GeometricObject<VAbstractCurve>(request.base_id)->GetLength());
            if (from != QLatin1String("start") && from != QLatin1String("end"))
            {
                request.error = QStringLiteral("'from' must be \"start\" or \"end\".");
            }
            else if (length <= 0.01 || length >= curve_length - 0.01)
            {
                request.error = QStringLiteral("'length' must be between 0 and the length of the curve (%1 %2); it "
                                               "is %3.").arg(curve_length, 0, 'f', 3)
                                    .arg(UnitsToStr(qApp->patternUnit())).arg(length);
            }
            request.direction = from == QLatin1String("start") ? QStringLiteral("forward")
                                                               : QStringLiteral("backward");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseShoulder(const PatternContext &context, const QJsonObject &arguments, const PointVariables &variables,
                   PointRequest &request)
{
    double length = 0;
    if (pointArgs(context, arguments, {{"line_point1_id", &request.base_id}, {"line_point2_id", &request.second_id},
                                       {"shoulder_point_id", &request.third_id}}, request.error)
        && formulaValue(variables, QStringLiteral("length"), request.length, length, request.error))
    {
        // The program falls back to the second line point when no such point exists; report that instead.
        const QPointF found = VToolShoulderPoint::FindPoint(positionOf(context, request.base_id),
                                                            positionOf(context, request.second_id),
                                                            positionOf(context, request.third_id),
                                                            qApp->toPixel(length));
        if (request.base_id == request.second_id)
        {
            request.error = QStringLiteral("'line_point1_id' and 'line_point2_id' must differ.");
        }
        else if (length <= 0 || found == positionOf(context, request.second_id))
        {
            request.error = QStringLiteral("There is no point on the extension of the line beyond 'line_point2_id' "
                                           "at distance %1 from the shoulder point (the distance is too short or the "
                                           "line points away).").arg(request.length);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks that the axis crosses the segment between the two points and that the right angle exists.
void checkTriangle(const PatternContext &context, const PointRequest &request, QString &error)
{
    const QLineF axis(positionOf(context, request.base_id), positionOf(context, request.second_id));
    const QLineF hypotenuse(positionOf(context, request.third_id), positionOf(context, request.fourth_id));
    QPointF crossing;
    const bool parallel = axis.intersects(hypotenuse, &crossing) == QLineF::NoIntersection;
    const QPointF direction = hypotenuse.p2() - hypotenuse.p1();
    const double position = QPointF::dotProduct(crossing - hypotenuse.p1(), direction)
                            / qMax(1e-9, QPointF::dotProduct(direction, direction));
    const QPointF found = VToolTriangle::FindPoint(positionOf(context, request.base_id),
                                                   positionOf(context, request.second_id),
                                                   positionOf(context, request.third_id),
                                                   positionOf(context, request.fourth_id));
    const QLineF to_first(found, hypotenuse.p1());
    const QLineF to_second(found, hypotenuse.p2());
    const double cosine = (to_first.dx() * to_second.dx() + to_first.dy() * to_second.dy())
                          / qMax(1e-9, to_first.length() * to_second.length());
    if (parallel)
    {
        error = QStringLiteral("There is no such triangle: the axis and the line through the two points are "
                               "parallel.");
    }
    else if (position <= 0.0 || position >= 1.0)
    {
        error = QStringLiteral("The axis must cross the segment between 'first_point_id' and 'second_point_id' (it "
                               "crosses the line outside of it).");
    }
    else if (found.isNull() || qAbs(cosine) > 0.01)
    {
        error = QStringLiteral("No point on the axis sees the two points at a right angle.");
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseTriangle(const PatternContext &context, const QJsonObject &arguments, const PointVariables &,
                   PointRequest &request)
{
    if (pointArgs(context, arguments, {{"axis_point1_id", &request.base_id}, {"axis_point2_id", &request.second_id},
                                       {"first_point_id", &request.third_id},
                                       {"second_point_id", &request.fourth_id}}, request.error))
    {
        if (request.base_id == request.second_id || request.third_id == request.fourth_id)
        {
            request.error = QStringLiteral("The axis needs two different points, and so does the hypotenuse.");
        }
        else
        {
            checkTriangle(context, request, request.error);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseIntersectXY(const PatternContext &context, const QJsonObject &arguments, const PointVariables &,
                      PointRequest &request)
{
    pointArgs(context, arguments, {{"x_from_point_id", &request.base_id}, {"y_from_point_id", &request.second_id}},
              request.error);
}

//---------------------------------------------------------------------------------------------------------------------
void parseIntersectCircles(const PatternContext &context, const QJsonObject &arguments,
                           const PointVariables &variables, PointRequest &request)
{
    double radius1 = 0;
    double radius2 = 0;
    if (pointArgs(context, arguments, {{"center1_point_id", &request.base_id},
                                       {"center2_point_id", &request.second_id}}, request.error)
        && formulaValue(variables, QStringLiteral("radius1"), request.radius1, radius1, request.error)
        && formulaValue(variables, QStringLiteral("radius2"), request.radius2, radius2, request.error))
    {
        readCrossing(arguments, request);
        if (!request.error.isEmpty())
        {
            // 'crossing' was not understood
        }
        else if (request.base_id == request.second_id || radius1 <= 0 || radius2 <= 0)
        {
            request.error = QStringLiteral("The two circles need different centers and radii greater than 0.");
        }
        else if (IntersectCirclesTool::FindPoint(positionOf(context, request.base_id),
                                                 positionOf(context, request.second_id), qApp->toPixel(radius1),
                                                 qApp->toPixel(radius2), request.crossing).isNull())
        {
            request.error = QStringLiteral("The two circles do not intersect (they are too far apart, or one lies "
                                           "inside the other).");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseIntersectCircleLine(const PatternContext &context, const QJsonObject &arguments,
                              const PointVariables &variables, PointRequest &request)
{
    double radius = 0;
    if (pointArgs(context, arguments, {{"center_point_id", &request.base_id}, {"line_point1_id", &request.second_id},
                                       {"line_point2_id", &request.third_id}}, request.error)
        && formulaValue(variables, QStringLiteral("radius"), request.radius1, radius, request.error))
    {
        if (request.second_id == request.third_id || radius <= 0)
        {
            request.error = QStringLiteral("The line needs two different points and the radius must be greater "
                                           "than 0.");
        }
        else if (IntersectArcLineTool::FindPoint(qApp->toPixel(radius), positionOf(context, request.base_id),
                                                 positionOf(context, request.second_id),
                                                 positionOf(context, request.third_id)).isNull())
        {
            request.error = QStringLiteral("The circle and the line do not meet.");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseTangentToCircle(const PatternContext &context, const QJsonObject &arguments,
                          const PointVariables &variables, PointRequest &request)
{
    double radius = 0;
    if (pointArgs(context, arguments, {{"center_point_id", &request.base_id},
                                       {"tangent_point_id", &request.second_id}}, request.error)
        && formulaValue(variables, QStringLiteral("radius"), request.radius1, radius, request.error))
    {
        readCrossing(arguments, request);
        if (!request.error.isEmpty())
        {
            // 'crossing' was not understood
        }
        else if (request.base_id == request.second_id || radius <= 0)
        {
            request.error = QStringLiteral("The point must differ from the center and the radius must be greater "
                                           "than 0.");
        }
        else if (IntersectCircleTangentTool::FindPoint(positionOf(context, request.second_id),
                                                       positionOf(context, request.base_id), qApp->toPixel(radius),
                                                       request.crossing).isNull())
        {
            request.error = QStringLiteral("There is no tangent from this point to the circle: the point lies "
                                           "inside the circle.");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseIntersectArcs(const PatternContext &context, const QJsonObject &arguments, const PointVariables &,
                        PointRequest &request)
{
    if (objectArg(arguments, "first_arc_id", request.base_id, request.error)
        && objectArg(arguments, "second_arc_id", request.second_id, request.error))
    {
        readCrossing(arguments, request);
        const QSharedPointer<VArc> arc1 = arcOf(context, request.base_id);
        const QSharedPointer<VArc> arc2 = arcOf(context, request.second_id);
        if (!request.error.isEmpty())
        {
            // 'crossing' was not understood
        }
        else if (arc1.isNull() || arc2.isNull() || request.base_id == request.second_id)
        {
            request.error = QStringLiteral("'first_arc_id' and 'second_arc_id' must be two different arcs of the "
                                           "active draft block.");
        }
        else if (VToolPointOfIntersectionArcs::FindPoint(arc1.data(), arc2.data(), request.crossing).isNull())
        {
            request.error = QStringLiteral("The two arcs do not intersect (the circles do not meet, or they meet "
                                           "outside of the arcs).");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseTangentToArc(const PatternContext &context, const QJsonObject &arguments, const PointVariables &,
                       PointRequest &request)
{
    if (objectArg(arguments, "arc_id", request.base_id, request.error)
        && pointArg(context, arguments, "tangent_point_id", request.second_id, request.error))
    {
        readCrossing(arguments, request);
        const QSharedPointer<VArc> arc = arcOf(context, request.base_id);
        if (!request.error.isEmpty())
        {
            // 'crossing' was not understood
        }
        else if (arc.isNull())
        {
            request.error = QStringLiteral("'arc_id' = %1 is not an arc of the active draft block.")
                                .arg(request.base_id);
        }
        else if (IntersectCircleTangentTool::FindPoint(positionOf(context, request.second_id),
                                                       static_cast<QPointF>(arc->GetCenter()), arc->GetRadius(),
                                                       request.crossing).isNull())
        {
            request.error = QStringLiteral("There is no tangent from this point to the arc: the point lies inside "
                                           "its circle.");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void parseIntersectCurves(const PatternContext &context, const QJsonObject &arguments, const PointVariables &,
                          PointRequest &request)
{
    if (objectArg(arguments, "first_curve_id", request.base_id, request.error)
        && objectArg(arguments, "second_curve_id", request.second_id, request.error))
    {
        const QSharedPointer<VAbstractCurve> first = curveOf(context, request.base_id);
        const QSharedPointer<VAbstractCurve> second = curveOf(context, request.second_id);
        const QString vertical = stringArg(arguments, "vertical").isEmpty()
                                     ? QStringLiteral("highest") : stringArg(arguments, "vertical").toLower();
        const QString horizontal = stringArg(arguments, "horizontal").isEmpty()
                                       ? QStringLiteral("leftmost") : stringArg(arguments, "horizontal").toLower();
        request.vertical = vertical == QLatin1String("highest") ? VCrossCurvesPoint::HighestPoint
                                                                : VCrossCurvesPoint::LowestPoint;
        request.horizontal = horizontal == QLatin1String("leftmost") ? HCrossCurvesPoint::LeftmostPoint
                                                                     : HCrossCurvesPoint::RightmostPoint;
        if (first.isNull() || second.isNull() || request.base_id == request.second_id)
        {
            request.error = QStringLiteral("'first_curve_id' and 'second_curve_id' must be two different curves or "
                                           "arcs of the active draft block.");
        }
        else if ((vertical != QLatin1String("highest") && vertical != QLatin1String("lowest"))
                 || (horizontal != QLatin1String("leftmost") && horizontal != QLatin1String("rightmost")))
        {
            request.error = QStringLiteral("'vertical' must be \"highest\" or \"lowest\" and 'horizontal' "
                                           "\"leftmost\" or \"rightmost\" (which crossing to take when the curves "
                                           "cross more than once).");
        }
        else if (VToolPointOfIntersectionCurves::FindPoint(first->getPoints(), second->getPoints(), request.vertical,
                                                           request.horizontal).isNull())
        {
            request.error = QStringLiteral("The two curves do not cross.");
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// The point types besides endLine and alongLine, with the function that checks their arguments.
const QMap<QString, PointParser> &otherPointParsers()
{
    static const QMap<QString, PointParser> parsers{
        {VToolNormal::ToolType, parseNormal},
        {VToolBisector::ToolType, parseBisector},
        {VToolLineIntersect::ToolType, parseLineIntersect},
        {QStringLiteral("height"), parseHeight},
        {QStringLiteral("lineIntersectAxis"), parseLineIntersectAxis},
        {QStringLiteral("curveIntersectAxis"), parseCurveIntersectAxis},
        {QStringLiteral("cutCurve"), parseCutCurve},
        {QStringLiteral("shoulder"), parseShoulder},
        {QStringLiteral("triangle"), parseTriangle},
        {QStringLiteral("intersectXY"), parseIntersectXY},
        {QStringLiteral("intersectCircles"), parseIntersectCircles},
        {QStringLiteral("intersectCircleLine"), parseIntersectCircleLine},
        {QStringLiteral("tangentToCircle"), parseTangentToCircle},
        {QStringLiteral("intersectArcs"), parseIntersectArcs},
        {QStringLiteral("tangentToArc"), parseTangentToArc},
        {QStringLiteral("intersectCurves"), parseIntersectCurves}};
    return parsers;
}

//---------------------------------------------------------------------------------------------------------------------
/// Creates a cutCurve point with the tool that fits the kind of the curve.
quint32 createCutPoint(const PatternContext &context, PointRequest &request, QString &name)
{
    const GOType kind = context.data->GetGObject(request.base_id)->getType();
    quint32 new_id = NULL_ID;
    if (kind == GOType::Arc)
    {
        VToolCutArc *tool = VToolCutArc::Create(0, name, request.direction, request.length, ColorBlack,
                                                request.base_id, 5, 10, true, context.scene, context.doc,
                                                context.data, Document::FullParse, Source::FromGui);
        new_id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (kind == GOType::SplinePath || kind == GOType::CubicBezierPath)
    {
        VToolCutSplinePath *tool = VToolCutSplinePath::Create(0, name, request.direction, request.length,
                                                              ColorBlack, request.base_id, 5, 10, true,
                                                              context.scene, context.doc, context.data,
                                                              Document::FullParse, Source::FromGui);
        new_id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else
    {
        VToolCutSpline *tool = VToolCutSpline::Create(0, name, request.direction, request.length, ColorBlack,
                                                      request.base_id, 5, 10, true, context.scene, context.doc,
                                                      context.data, Document::FullParse, Source::FromGui);
        new_id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    return new_id;
}

//---------------------------------------------------------------------------------------------------------------------
/// Creates the point types that are based on lines and axes.
quint32 createLinePoint(const PatternContext &context, PointRequest &request, QString &name)
{
    const Document parse = Document::FullParse;
    const Source from = Source::FromGui;
    quint32 id = NULL_ID;
    if (request.type == VToolNormal::ToolType)
    {
        VToolNormal *tool = VToolNormal::Create(0, request.length, request.base_id, request.second_id,
                                                LineTypeSolidLine, DefaultLineWeight, ColorBlack, name,
                                                request.angle_value, 5, 10, true, context.scene, context.doc,
                                                context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == VToolBisector::ToolType)
    {
        VToolBisector *tool = VToolBisector::Create(0, request.length, request.base_id, request.second_id,
                                                    request.third_id, LineTypeSolidLine, DefaultLineWeight,
                                                    ColorBlack, name, 5, 10, true, context.scene, context.doc,
                                                    context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == VToolLineIntersect::ToolType)
    {
        VToolLineIntersect *tool = VToolLineIntersect::Create(0, request.base_id, request.second_id,
                                                              request.third_id, request.fourth_id, name, 5, 10, true,
                                                              context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == QLatin1String("height"))
    {
        VToolHeight *tool = VToolHeight::Create(0, name, LineTypeSolidLine, DefaultLineWeight, ColorBlack,
                                                request.base_id, request.second_id, request.third_id, 5, 10, true,
                                                context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == QLatin1String("lineIntersectAxis"))
    {
        VToolLineIntersectAxis *tool = VToolLineIntersectAxis::Create(
            0, name, LineTypeSolidLine, DefaultLineWeight, ColorBlack, request.angle, request.base_id,
            request.second_id, request.third_id, 5, 10, true, context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == QLatin1String("curveIntersectAxis"))
    {
        VToolCurveIntersectAxis *tool = VToolCurveIntersectAxis::Create(
            0, name, LineTypeSolidLine, DefaultLineWeight, ColorBlack, request.angle, request.base_id,
            request.second_id, 5, 10, true, context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else
    {
        VToolShoulderPoint *tool = VToolShoulderPoint::Create(
            0, request.length, request.base_id, request.second_id, request.third_id, LineTypeSolidLine,
            DefaultLineWeight, ColorBlack, name, 5, 10, true, context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    return id;
}

//---------------------------------------------------------------------------------------------------------------------
/// Creates the point types that are based on circles, arcs, curves and coordinates.
quint32 createRoundPoint(const PatternContext &context, PointRequest &request, QString &name)
{
    const Document parse = Document::FullParse;
    const Source from = Source::FromGui;
    quint32 id = NULL_ID;
    if (request.type == QLatin1String("triangle"))
    {
        VToolTriangle *tool = VToolTriangle::Create(0, name, request.base_id, request.second_id, request.third_id,
                                                    request.fourth_id, 5, 10, true, context.scene, context.doc,
                                                    context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == QLatin1String("intersectCircles"))
    {
        IntersectCirclesTool *tool = IntersectCirclesTool::Create(
            0, name, request.base_id, request.second_id, request.radius1, request.radius2, request.crossing, 5, 10,
            true, context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == QLatin1String("intersectCircleLine"))
    {
        IntersectArcLineTool *tool = IntersectArcLineTool::Create(
            0, request.radius1, request.base_id, request.second_id, request.third_id, name, 5, 10, true,
            context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == QLatin1String("tangentToCircle"))
    {
        IntersectCircleTangentTool *tool = IntersectCircleTangentTool::Create(
            0, name, request.base_id, request.radius1, request.second_id, request.crossing, 5, 10, true,
            context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == QLatin1String("intersectArcs"))
    {
        VToolPointOfIntersectionArcs *tool = VToolPointOfIntersectionArcs::Create(
            0, name, request.base_id, request.second_id, request.crossing, 5, 10, context.scene, context.doc,
            context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == QLatin1String("tangentToArc"))
    {
        VToolPointFromArcAndTangent *tool = VToolPointFromArcAndTangent::Create(
            0, name, request.base_id, request.second_id, request.crossing, 5, 10, true, context.scene, context.doc,
            context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else if (request.type == QLatin1String("intersectCurves"))
    {
        VToolPointOfIntersectionCurves *tool = VToolPointOfIntersectionCurves::Create(
            0, name, request.base_id, request.second_id, request.vertical, request.horizontal, 5, 10, true,
            context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    else
    {
        PointIntersectXYTool *tool = PointIntersectXYTool::Create(
            0, name, LineTypeSolidLine, DefaultLineWeight, ColorBlack, request.base_id, request.second_id, 5, 10,
            true, context.scene, context.doc, context.data, parse, from);
        id = tool != nullptr ? tool->getId() : NULL_ID;
    }
    return id;
}

//---------------------------------------------------------------------------------------------------------------------
/// Creates one of the point types besides endLine and alongLine.
quint32 createOtherPoint(const PatternContext &context, PointRequest &request, QString &name)
{
    static const QStringList line_types{VToolNormal::ToolType, VToolBisector::ToolType,
                                        VToolLineIntersect::ToolType, QStringLiteral("height"),
                                        QStringLiteral("lineIntersectAxis"), QStringLiteral("curveIntersectAxis"),
                                        QStringLiteral("shoulder")};
    quint32 id = NULL_ID;
    if (request.type == QLatin1String("cutCurve"))
    {
        id = createCutPoint(context, request, name);
    }
    else if (line_types.contains(request.type))
    {
        id = createLinePoint(context, request, name);
    }
    else
    {
        id = createRoundPoint(context, request, name);
    }
    return id;
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks the arguments of `add_point` and fills `request`; `request.error` is empty when they are fine.
PointRequest parsePointRequest(const PatternContext &context, const QJsonObject &arguments)
{
    PointRequest request;
    request.type = stringArg(arguments, "type");
    request.name = stringArg(arguments, "name");
    request.length = formulaText(arguments, "length");
    request.angle = formulaText(arguments, "angle");
    request.radius1 = formulaText(arguments, "radius1").isEmpty() ? formulaText(arguments, "radius")
                                                                  : formulaText(arguments, "radius1");
    request.radius2 = formulaText(arguments, "radius2");

    QHash<QString, QSharedPointer<VInternalVariable>> variables = *context.data->DataVariables();
    const bool is_end_line = request.type == VToolEndLine::ToolType;
    const bool is_along_line = request.type == VToolAlongLine::ToolType;
    const bool is_other = otherPointParsers().contains(request.type);
    if (!is_end_line && !is_along_line && !is_other)
    {
        const QString problem = request.type.isEmpty()
                                    ? QStringLiteral("'type' is missing.")
                                    : QStringLiteral("Unsupported point type \"%1\".").arg(request.type);
        request.error = QStringLiteral("%1 Supported: %2, %3, %4.")
                            .arg(problem, VToolEndLine::ToolType, VToolAlongLine::ToolType,
                                 otherPointParsers().keys().join(QStringLiteral(", ")));
    }
    else if (request.name.isEmpty())
    {
        request.name = context.doc->GenerateLabel(LabelType::NewLabel);
    }
    else if (!VContainer::IsUnique(request.name))
    {
        request.error = QStringLiteral("The name \"%1\" is already used. Choose another or omit 'name'.")
                            .arg(request.name);
    }

    if (request.error.isEmpty() && is_other)
    {
        if (request.type == VToolNormal::ToolType && request.angle.isEmpty())
        {
            request.angle = QStringLiteral("0");
        }
        otherPointParsers().value(request.type)(context, arguments, variables, request);
    }
    else if (request.error.isEmpty()
             && pointArg(context, arguments, "base_point_id", request.base_id, request.error))
    {
        if (is_end_line)
        {
            if (checkFormula(variables, QStringLiteral("length"), request.length, request.error))
            {
                checkFormula(variables, QStringLiteral("angle"), request.angle, request.error);
            }
        }
        else if (pointArg(context, arguments, "second_point_id", request.second_id, request.error))
        {
            if (request.base_id == request.second_id)
            {
                request.error = QStringLiteral("'base_point_id' and 'second_point_id' must differ.");
            }
            else
            {
                // "CurrentLength" (the length of the line between both points) may be used in the formula.
                const QSharedPointer<VPointF> first = context.data->GeometricObject<VPointF>(request.base_id);
                const QSharedPointer<VPointF> second = context.data->GeometricObject<VPointF>(request.second_id);
                variables.insert(currentLength,
                                 QSharedPointer<VInternalVariable>(
                                     new VLengthLine(first.data(), request.base_id, second.data(),
                                                     request.second_id, *context.data->GetPatternUnit())));
                checkFormula(variables, QStringLiteral("length"), request.length, request.error);
            }
        }
    }
    return request;
}

//---------------------------------------------------------------------------------------------------------------------
/// Creates the point like the tool dialog does. Returns the new id, or NULL_ID with `error` set.
quint32 createPoint(const PatternContext &context, const PointRequest &request, QString &error)
{
    quint32 new_id = NULL_ID;
    // The tool functions take non-const strings.
    QString name = request.name;
    QString length = request.length;
    QString angle = request.angle;
    QUndoStack *stack = qApp->getUndoStack();
    stack->beginMacro(QObject::tr("MCP: add point %1").arg(name));
    try
    {
        PointRequest mutable_request = request;
        if (otherPointParsers().contains(request.type))
        {
            new_id = createOtherPoint(context, mutable_request, name);
        }
        else if (request.type == VToolEndLine::ToolType)
        {
            VToolEndLine *tool = VToolEndLine::Create(0, name, LineTypeSolidLine, DefaultLineWeight,
                                                      ColorBlack, length, angle, request.base_id, 5,
                                                      10, true, context.scene, context.doc, context.data,
                                                      Document::FullParse, Source::FromGui);
            new_id = tool != nullptr ? tool->getId() : NULL_ID;
        }
        else
        {
            VToolAlongLine *tool = VToolAlongLine::Create(0, name, LineTypeSolidLine, DefaultLineWeight,
                                                          ColorBlack, length, request.base_id,
                                                          request.second_id, 5, 10, true, context.scene,
                                                          context.doc, context.data, Document::FullParse,
                                                          Source::FromGui);
            new_id = tool != nullptr ? tool->getId() : NULL_ID;
        }
    }
    catch (const VException &exception)
    {
        error = QStringLiteral("Could not create the point: %1").arg(exception.ErrorMessage());
    }
    stack->endMacro();
    if (new_id == NULL_ID && error.isEmpty())
    {
        error = QStringLiteral("The point could not be created.");
    }
    return new_id;
}

//---------------------------------------------------------------------------------------------------------------------
/// True when a line between the two points is already drawn, either as a `line` or by a point tool.
bool lineExists(const PatternContext &context, quint32 first, quint32 second)
{
    bool exists = false;
    QDomElement calculation;
    if (context.doc->getActiveNodeElement(VAbstractPattern::TagCalculation, calculation))
    {
        for (QDomNode node = calculation.firstChild(); !node.isNull() && !exists; node = node.nextSibling())
        {
            exists = drawsLineBetween(node.toElement(), first, second);
        }
    }
    return exists;
}

//---------------------------------------------------------------------------------------------------------------------
QMap<quint32, QString> variableNamesByIndex(const QMap<QString, QSharedPointer<CustomVariable>> &all)
{
    QMap<quint32, QString> by_index;
    for (auto it = all.constBegin(); it != all.constEnd(); ++it)
    {
        by_index.insert(it.value()->getIndex(), it.key());
    }
    return by_index;
}

//---------------------------------------------------------------------------------------------------------------------
McpTool readOnlyTool(const QString &name, const QString &description, const QJsonObject &schema,
                     const McpToolHandler &handler)
{
    McpTool tool;
    tool.name = name;
    tool.description = description;
    tool.input_schema = schema;
    tool.read_only = true;
    tool.handler = handler;
    return tool;
}

//---------------------------------------------------------------------------------------------------------------------
McpTool editingTool(const QString &name, const QString &description, const QJsonObject &schema,
                    const McpToolHandler &handler)
{
    McpTool tool = readOnlyTool(name, description, schema, handler);
    tool.read_only = false;
    return tool;
}

//---------------------------------------------------------------------------------------------------------------------
McpTool deleteTool(const QString &name, const QString &description, const QJsonObject &schema,
                   const McpToolHandler &handler)
{
    McpTool tool = editingTool(name, description, schema, handler);
    tool.destructive = true;
    return tool;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::getPatternInfo(const QJsonObject &arguments)
{
    Q_UNUSED(arguments)
    McpToolResult result;
    const PatternContext context = currentContext(false);
    if (!context.isValid())
    {
        result = McpToolResult::error(context.error);
    }
    else
    {
        QJsonArray blocks;
        const QDomNodeList draft_blocks = context.doc->elementsByTagName(VAbstractPattern::TagDraftBlock);
        for (int i = 0; i < draft_blocks.count(); ++i)
        {
            blocks.append(draft_blocks.at(i).toElement().attribute(AttrName));
        }
        const QJsonObject info{
            {QStringLiteral("unit"), UnitsToStr(qApp->patternUnit())},
            {QStringLiteral("file"), qApp->getFilePath()},
            {QStringLiteral("modified"), context.doc->IsModified() || !qApp->getUndoStack()->isClean()},
            {QStringLiteral("activeDraftBlock"), context.doc->getActiveDraftBlockName()},
            {QStringLiteral("draftBlocks"), blocks},
            {QStringLiteral("measurementFile"), context.doc->MPath()},
            {QStringLiteral("geometricObjects"), context.data->DataGObjects()->size()}};
        result = McpToolResult::ok(QStringLiteral("Pattern info:"), info);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::listObjects(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    const ObjectFilter filter = parseObjectFilter(arguments);
    QDomElement calculation;
    if (!context.isValid())
    {
        result = McpToolResult::error(context.error);
    }
    else if (!filter.error.isEmpty())
    {
        result = McpToolResult::error(filter.error);
    }
    else if (!context.doc->getActiveNodeElement(VAbstractPattern::TagCalculation, calculation))
    {
        result = McpToolResult::error(QStringLiteral("The active draft block has no calculation section."));
    }
    else
    {
        int total = 0;
        QJsonArray objects;
        for (QDomNode node = calculation.firstChild(); !node.isNull(); node = node.nextSibling())
        {
            const QDomElement element = node.toElement();
            if (!element.isNull())
            {
                ++total;
                if (filter.accepts(element))
                {
                    objects.append(objectJson(context, element));
                }
            }
        }
        const QString unit = UnitsToStr(qApp->patternUnit());
        const QString block = context.doc->getActiveDraftBlockName();
        result = McpToolResult::ok(
            QStringLiteral("%1 of %2 object(s) in draft block \"%3\" (unit: %4; y grows downwards). Use the ids as "
                           "references.").arg(objects.size()).arg(total).arg(block, unit),
            QJsonObject{{QStringLiteral("draftBlock"), block},
                        {QStringLiteral("total"), total},
                        {QStringLiteral("unit"), unit},
                        {QStringLiteral("objects"), objects}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::listVariables(const QJsonObject &arguments)
{
    Q_UNUSED(arguments)
    McpToolResult result;
    const PatternContext context = currentContext(false);
    if (!context.isValid())
    {
        result = McpToolResult::error(context.error);
    }
    else
    {
        QJsonArray variables;
        const QMap<QString, QSharedPointer<CustomVariable>> all = context.data->variablesData();
        const QMap<quint32, QString> by_index = variableNamesByIndex(all);
        for (auto it = by_index.constBegin(); it != by_index.constEnd(); ++it)
        {
            const QSharedPointer<CustomVariable> variable = all.value(it.value());
            variables.append(QJsonObject{{QStringLiteral("name"), variable->GetName().mid(CustomIncrSign.size())},
                                         {QStringLiteral("reference"), variable->GetName()},
                                         {QStringLiteral("formula"), variable->GetFormula()},
                                         {QStringLiteral("value"), round3(*variable->GetValue())},
                                         {QStringLiteral("valid"), variable->IsFormulaOk()},
                                         {QStringLiteral("description"), variable->GetDescription()}});
        }

        QStringList names;
        const QHash<QString, QSharedPointer<VInternalVariable>> *internal = context.data->DataVariables();
        for (auto it = internal->constBegin(); it != internal->constEnd(); ++it)
        {
            if (it.value()->GetType() == VarType::Measurement)
            {
                names << it.key();
            }
        }
        names.sort();
        QJsonArray measurements;
        for (const QString &name : names)
        {
            const VInternalVariable *variable = internal->value(name).data();
            measurements.append(QJsonObject{{QStringLiteral("name"), name},
                                            {QStringLiteral("value"), round3(variable->GetValue())}});
        }
        const QString unit = UnitsToStr(qApp->patternUnit());
        result = McpToolResult::ok(
            QStringLiteral("%1 variable(s), %2 measurement(s) (unit: %3). In formulas write a variable as its "
                           "'reference' (#name) and a measurement by its name.")
                .arg(variables.size()).arg(measurements.size()).arg(unit),
            QJsonObject{{QStringLiteral("unit"), unit},
                        {QStringLiteral("variables"), variables},
                        {QStringLiteral("measurements"), measurements}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addPoint(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    if (!context.isValid())
    {
        result = McpToolResult::error(context.error);
    }
    else
    {
        const PointRequest request = parsePointRequest(context, arguments);
        QString error = request.error;
        const quint32 new_id = error.isEmpty() ? createPoint(context, request, error) : NULL_ID;
        if (new_id == NULL_ID)
        {
            result = McpToolResult::error(error);
        }
        else
        {
            const QSharedPointer<VPointF> point = context.data->GeometricObject<VPointF>(new_id);
            result = McpToolResult::ok(QStringLiteral("Added point %1 (id %2). Undo removes it.")
                                           .arg(point->name()).arg(new_id),
                                       pointJson(new_id, *point));
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addLine(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    QString error = context.error;
    quint32 first = NULL_ID;
    quint32 second = NULL_ID;
    if (error.isEmpty() && pointArg(context, arguments, "first_point_id", first, error)
        && pointArg(context, arguments, "second_point_id", second, error))
    {
        if (first == second)
        {
            error = QStringLiteral("'first_point_id' and 'second_point_id' must differ.");
        }
        else if (lineExists(context, first, second))
        {
            error = QStringLiteral("There is already a line between points %1 and %2.").arg(first).arg(second);
        }
    }

    quint32 new_id = NULL_ID;
    if (error.isEmpty())
    {
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: add line"));
        try
        {
            VToolLine *tool = VToolLine::Create(0, first, second, LineTypeSolidLine, DefaultLineWeight, ColorBlack,
                                                context.scene, context.doc, context.data, Document::FullParse,
                                                Source::FromGui);
            new_id = tool != nullptr ? tool->getId() : NULL_ID;
        }
        catch (const VException &exception)
        {
            error = QStringLiteral("Could not create the line: %1").arg(exception.ErrorMessage());
        }
        stack->endMacro();
        if (new_id == NULL_ID && error.isEmpty())
        {
            error = QStringLiteral("The line could not be created.");
        }
    }

    if (error.isEmpty())
    {
        result = McpToolResult::ok(QStringLiteral("Added line between points %1 and %2 (id %3). Undo removes it.")
                                       .arg(first).arg(second).arg(new_id),
                                   QJsonObject{{QStringLiteral("id"), static_cast<qint64>(new_id)},
                                               {QStringLiteral("firstPointId"), static_cast<qint64>(first)},
                                               {QStringLiteral("secondPointId"), static_cast<qint64>(second)}});
    }
    else
    {
        result = McpToolResult::error(error);
    }
    return result;
}

namespace
{
//---------------------------------------------------------------------------------------------------------------------
/// Reads an argument that may be given as a number or as a formula string.
QString formulaArg(const QJsonObject &arguments, const char *key)
{
    const QJsonValue value = arguments.value(QLatin1String(key));
    return value.isDouble() ? QString::number(value.toDouble()) : value.toString().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
/// Reports a freshly created curve or arc: id, kind, name and length in the pattern unit.
QJsonObject curveJson(VContainer *data, quint32 id, const QString &kind)
{
    QJsonObject result{{QStringLiteral("id"), static_cast<qint64>(id)}, {QStringLiteral("kind"), kind}};
    const QSharedPointer<VGObject> object = data->GetGObject(id);
    if (!object.isNull())
    {
        result.insert(QStringLiteral("name"), object->name());
    }
    const QSharedPointer<VAbstractCurve> curve = data->GeometricObject<VAbstractCurve>(id);
    if (!curve.isNull())
    {
        result.insert(QStringLiteral("length"), round3(qApp->fromPixel(curve->GetLength())));
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
/// Runs `create` as one undo step. Returns the id of the new object, or NULL_ID with `error` set.
quint32 createInOneStep(const QString &label, const QString &what, const std::function<quint32()> &create,
                        QString &error)
{
    quint32 new_id = NULL_ID;
    QUndoStack *stack = qApp->getUndoStack();
    stack->beginMacro(label);
    try
    {
        new_id = create();
    }
    catch (const VException &exception)
    {
        error = QStringLiteral("Could not create the %1: %2").arg(what, exception.ErrorMessage());
    }
    stack->endMacro();
    if (new_id == NULL_ID && error.isEmpty())
    {
        error = QStringLiteral("The %1 could not be created.").arg(what);
    }
    return new_id;
}

//---------------------------------------------------------------------------------------------------------------------
/// The answer of a tool that added a curve or an arc.
McpToolResult curveResult(const PatternContext &context, quint32 new_id, const QString &kind, const QString &what,
                          const QString &error, const QJsonObject &extra = QJsonObject())
{
    McpToolResult result;
    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        QJsonObject details = curveJson(context.data, new_id, kind);
        for (auto it = extra.constBegin(); it != extra.constEnd(); ++it)
        {
            details.insert(it.key(), it.value());
        }
        result = McpToolResult::ok(QStringLiteral("Added %1 %2 (id %3, length %4 %5). Undo removes it.")
                                       .arg(what, details.value(QStringLiteral("name")).toString())
                                       .arg(new_id).arg(details.value(QStringLiteral("length")).toDouble())
                                       .arg(UnitsToStr(qApp->patternUnit())),
                                   details);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
/// Handle length of a path curve: the given formula (checked, not negative) or a third of the distance to the
/// neighbour.
QString handleFormula(const QHash<QString, QSharedPointer<VInternalVariable>> &variables, const QString &name,
                      const QString &given, double fallback, QString &error)
{
    QString formula = given;
    double value = 0;
    if (formula.isEmpty())
    {
        formula = QString::number(fallback, 'f', 3);
    }
    else if (formulaValue(variables, name, formula, value, error) && value < 0)
    {
        error = QStringLiteral("%1 must not be negative.").arg(name);
    }
    return formula;
}

//---------------------------------------------------------------------------------------------------------------------
/// Arguments of an `add_curve` call of type "path", checked by `parsePathRequest`.
struct PathRequest
{
    QVector<quint32> ids;
    QVector<QString> angle1;
    QVector<QString> angle2;
    QVector<QString> length1;
    QVector<QString> length2;
    QString error;
};

//---------------------------------------------------------------------------------------------------------------------
/// Reads the points of a path curve and fills in smooth tangent directions and handle lengths where the caller gave
/// none. angle1/angle2 are the directions of the incoming/outgoing handle seen from the point; length1/length2 the
/// handle lengths.
PathRequest parsePathRequest(const PatternContext &context, const QJsonObject &arguments)
{
    PathRequest request;
    const QJsonArray entries = arguments.value(QStringLiteral("points")).toArray();
    const int count = entries.size();
    if (!arguments.value(QStringLiteral("points")).isArray() || count < 3)
    {
        request.error = QStringLiteral("'points' must be an array with at least 3 entries, in the order the curve "
                                       "runs: point ids, or {\"point_id\":..., \"angle\":..., \"length_in\":..., "
                                       "\"length_out\":...} (use type spline for two points).");
    }

    QVector<QPointF> positions;
    QSet<quint32> seen;
    for (int i = 0; i < count && request.error.isEmpty(); ++i)
    {
        const QJsonValue entry = entries.at(i);
        const QJsonObject item = entry.isObject() ? entry.toObject()
                                                  : QJsonObject{{QStringLiteral("point_id"), entry}};
        quint32 id = NULL_ID;
        QString error;
        if (!pointArg(context, item, "point_id", id, error))
        {
            request.error = QStringLiteral("points[%1]: %2").arg(i).arg(error);
        }
        else if (seen.contains(id))
        {
            request.error = QStringLiteral("points[%1]: point %2 appears twice.").arg(i).arg(id);
        }
        else
        {
            seen.insert(id);
            request.ids << id;
            positions << static_cast<QPointF>(*context.data->GeometricObject<VPointF>(id));
        }
    }

    const QHash<QString, QSharedPointer<VInternalVariable>> variables = *context.data->DataVariables();
    for (int i = 0; i < count && request.error.isEmpty(); ++i)
    {
        const QJsonObject item = entries.at(i).isObject() ? entries.at(i).toObject() : QJsonObject();
        const QPointF previous = positions.at(qMax(0, i - 1));
        const QPointF next = positions.at(qMin(count - 1, i + 1));
        const double to_previous = qApp->fromPixel(QLineF(positions.at(i), previous).length());
        const double to_next = qApp->fromPixel(QLineF(positions.at(i), next).length());

        QString direction = formulaArg(item, "angle");
        const bool has_angle = !direction.isEmpty();
        double direction_value = QLineF(previous, next).angle();   // along the chord, previous to next point
        if (!has_angle)
        {
            direction = QString::number(direction_value, 'f', 3);
        }
        else
        {
            formulaValue(variables, QStringLiteral("points[%1].angle").arg(i), direction, direction_value,
                         request.error);
        }
        const QString length_in = handleFormula(variables, QStringLiteral("points[%1].length_in").arg(i),
                                                formulaArg(item, "length_in"), to_previous / 3.0, request.error);
        const QString length_out = handleFormula(variables, QStringLiteral("points[%1].length_out").arg(i),
                                                 formulaArg(item, "length_out"), to_next / 3.0, request.error);
        request.angle2 << direction;   // outgoing handle: along the direction of travel
        request.angle1 << (has_angle ? QStringLiteral("(%1)+180").arg(direction)   // incoming: the opposite way
                                     : QString::number(std::fmod(direction_value + 180.0, 360.0), 'f', 3));
        request.length1 << length_in;
        request.length2 << length_out;
    }
    return request;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult addPathCurve(const PatternContext &context, const QJsonObject &arguments)
{
    const PathRequest request = parsePathRequest(context, arguments);
    QString error = request.error;
    quint32 new_id = NULL_ID;
    if (error.isEmpty())
    {
        new_id = createInOneStep(QObject::tr("MCP: add curve"), QStringLiteral("curve"),
                                 [&]()
                                 {
                                     QVector<QString> angle1 = request.angle1;   // taken by non-const reference
                                     QVector<QString> angle2 = request.angle2;
                                     QVector<QString> length1 = request.length1;
                                     QVector<QString> length2 = request.length2;
                                     VToolSplinePath *tool = VToolSplinePath::Create(
                                         0, request.ids, angle1, angle2, length1, length2, ColorBlack,
                                         LineTypeSolidLine, DefaultLineWeight, 0, context.scene, context.doc,
                                         context.data, Document::FullParse, Source::FromGui);
                                     return tool != nullptr ? tool->getId() : NULL_ID;
                                 },
                                 error);
    }
    return curveResult(context, new_id, QStringLiteral("path"), QStringLiteral("curve"), error,
                       QJsonObject{{QStringLiteral("points"), static_cast<int>(request.ids.size())}});
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult addSplineCurve(const PatternContext &context, const QJsonObject &arguments)
{
    QString error;
    quint32 start = NULL_ID;
    quint32 end = NULL_ID;
    QString angle1 = stringArg(arguments, "angle1");   // the tool takes the formulas by non-const reference
    QString angle2 = stringArg(arguments, "angle2");
    QString length1 = stringArg(arguments, "length1");
    QString length2 = stringArg(arguments, "length2");
    const QHash<QString, QSharedPointer<VInternalVariable>> variables = *context.data->DataVariables();
    if (pointArg(context, arguments, "start_point_id", start, error)
        && pointArg(context, arguments, "end_point_id", end, error)
        && checkFormula(variables, QStringLiteral("angle1"), angle1, error)
        && checkFormula(variables, QStringLiteral("angle2"), angle2, error)
        && checkFormula(variables, QStringLiteral("length1"), length1, error)
        && checkFormula(variables, QStringLiteral("length2"), length2, error) && start == end)
    {
        error = QStringLiteral("'start_point_id' and 'end_point_id' must differ.");
    }

    quint32 new_id = NULL_ID;
    if (error.isEmpty())
    {
        new_id = createInOneStep(QObject::tr("MCP: add curve"), QStringLiteral("curve"),
                                 [&]()
                                 {
                                     VToolSpline *tool = VToolSpline::Create(
                                         0, start, end, angle1, angle2, length1, length2, 0, ColorBlack,
                                         LineTypeSolidLine, DefaultLineWeight, context.scene, context.doc,
                                         context.data, Document::FullParse, Source::FromGui);
                                     return tool != nullptr ? tool->getId() : NULL_ID;
                                 },
                                 error);
    }
    return curveResult(context, new_id, QStringLiteral("spline"), QStringLiteral("curve"), error);
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult addBezierCurve(const PatternContext &context, const QJsonObject &arguments)
{
    QString error;
    quint32 start = NULL_ID;
    quint32 control1 = NULL_ID;
    quint32 control2 = NULL_ID;
    quint32 end = NULL_ID;
    if (pointArg(context, arguments, "start_point_id", start, error)
        && pointArg(context, arguments, "control1_point_id", control1, error)
        && pointArg(context, arguments, "control2_point_id", control2, error)
        && pointArg(context, arguments, "end_point_id", end, error) && start == end)
    {
        error = QStringLiteral("'start_point_id' and 'end_point_id' must differ.");
    }

    quint32 new_id = NULL_ID;
    if (error.isEmpty())
    {
        new_id = createInOneStep(QObject::tr("MCP: add curve"), QStringLiteral("curve"),
                                 [&]()
                                 {
                                     VCubicBezier *bezier = new VCubicBezier(
                                         *context.data->GeometricObject<VPointF>(start),
                                         *context.data->GeometricObject<VPointF>(control1),
                                         *context.data->GeometricObject<VPointF>(control2),
                                         *context.data->GeometricObject<VPointF>(end));
                                     bezier->setLineColor(ColorBlack);
                                     bezier->SetPenStyle(LineTypeSolidLine);
                                     bezier->setLineWeight(DefaultLineWeight);
                                     VToolCubicBezier *tool = VToolCubicBezier::Create(
                                         0, bezier, false, 0, QString(), context.scene, context.doc, context.data,
                                         Document::FullParse, Source::FromGui);
                                     return tool != nullptr ? tool->getId() : NULL_ID;
                                 },
                                 error);
    }
    return curveResult(context, new_id, VToolCubicBezier::ToolType, QStringLiteral("curve"), error);
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addCurve(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    // "spline" is the name used in the tool description; Seamly2D stores it as "simpleInteractive".
    QString type = stringArg(arguments, "type");
    if (type == VToolSpline::ToolType)
    {
        type = QStringLiteral("spline");
    }
    if (!context.isValid())
    {
        result = McpToolResult::error(context.error);
    }
    else if (type == QLatin1String("spline"))
    {
        result = addSplineCurve(context, arguments);
    }
    else if (type == VToolCubicBezier::ToolType)
    {
        result = addBezierCurve(context, arguments);
    }
    else if (type == QLatin1String("path"))
    {
        result = addPathCurve(context, arguments);
    }
    else
    {
        result = McpToolResult::error(QStringLiteral("Unsupported curve type \"%1\". Supported: spline, %2, path.")
                                          .arg(type, VToolCubicBezier::ToolType));
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addArc(const QJsonObject &arguments)
{
    const PatternContext context = currentContext(true);
    QString error = context.error;
    quint32 center = NULL_ID;
    QString radius = stringArg(arguments, "radius");
    QString start_angle = stringArg(arguments, "start_angle");
    QString end_angle = stringArg(arguments, "end_angle");
    double radius_value = 0;
    double ignored = 0;
    if (error.isEmpty() && pointArg(context, arguments, "center_point_id", center, error))
    {
        const QHash<QString, QSharedPointer<VInternalVariable>> variables = *context.data->DataVariables();
        if (formulaValue(variables, QStringLiteral("radius"), radius, radius_value, error)
            && formulaValue(variables, QStringLiteral("start_angle"), start_angle, ignored, error)
            && formulaValue(variables, QStringLiteral("end_angle"), end_angle, ignored, error)
            && radius_value <= 0)
        {
            error = QStringLiteral("'radius' must be greater than 0 (it is %1).").arg(radius_value);
        }
    }

    quint32 new_id = NULL_ID;
    if (error.isEmpty())
    {
        new_id = createInOneStep(QObject::tr("MCP: add arc"), QStringLiteral("arc"),
                                 [&]()
                                 {
                                     VToolArc *tool = VToolArc::Create(
                                         0, center, radius, start_angle, end_angle, ColorBlack, LineTypeSolidLine,
                                         DefaultLineWeight, context.scene, context.doc, context.data,
                                         Document::FullParse, Source::FromGui);
                                     return tool != nullptr ? tool->getId() : NULL_ID;
                                 },
                                 error);
    }
    return curveResult(context, new_id, QStringLiteral("arc"), QStringLiteral("arc"), error);
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addEllipticalArc(const QJsonObject &arguments)
{
    const PatternContext context = currentContext(true);
    QString error = context.error;
    quint32 center = NULL_ID;
    QString radius1 = stringArg(arguments, "radius1");
    QString radius2 = stringArg(arguments, "radius2");
    QString start_angle = stringArg(arguments, "start_angle");
    QString end_angle = stringArg(arguments, "end_angle");
    QString rotation = stringArg(arguments, "rotation_angle");
    if (rotation.isEmpty())
    {
        rotation = QStringLiteral("0");
    }
    double value1 = 0;
    double value2 = 0;
    double ignored = 0;
    if (error.isEmpty() && pointArg(context, arguments, "center_point_id", center, error))
    {
        const QHash<QString, QSharedPointer<VInternalVariable>> variables = *context.data->DataVariables();
        if (formulaValue(variables, QStringLiteral("radius1"), radius1, value1, error)
            && formulaValue(variables, QStringLiteral("radius2"), radius2, value2, error)
            && formulaValue(variables, QStringLiteral("start_angle"), start_angle, ignored, error)
            && formulaValue(variables, QStringLiteral("end_angle"), end_angle, ignored, error)
            && formulaValue(variables, QStringLiteral("rotation_angle"), rotation, ignored, error)
            && (value1 <= 0 || value2 <= 0))
        {
            error = QStringLiteral("'radius1' and 'radius2' must be greater than 0 (they are %1 and %2).")
                        .arg(value1).arg(value2);
        }
    }

    quint32 new_id = NULL_ID;
    if (error.isEmpty())
    {
        new_id = createInOneStep(QObject::tr("MCP: add elliptical arc"), QStringLiteral("elliptical arc"),
                                 [&]()
                                 {
                                     VToolEllipticalArc *tool = VToolEllipticalArc::Create(
                                         0, center, radius1, radius2, start_angle, end_angle, rotation, ColorBlack,
                                         LineTypeSolidLine, DefaultLineWeight, context.scene, context.doc,
                                         context.data, Document::FullParse, Source::FromGui);
                                     return tool != nullptr ? tool->getId() : NULL_ID;
                                 },
                                 error);
    }
    return curveResult(context, new_id, QStringLiteral("ellipticalArc"), QStringLiteral("elliptical arc"), error);
}

namespace
{
//---------------------------------------------------------------------------------------------------------------------
/// Finds the element with `id` in the calculation section of the active draft block.
QDomElement findElement(const QDomElement &calculation, quint32 id)
{
    QDomElement found;
    for (QDomNode node = calculation.firstChild(); !node.isNull() && found.isNull(); node = node.nextSibling())
    {
        const QDomElement element = node.toElement();
        if (!element.isNull() && element.attribute(QStringLiteral("id")).toUInt() == id)
        {
            found = element;
        }
    }
    return found;
}

//---------------------------------------------------------------------------------------------------------------------
/// Names of the objects that refer to `id`; used to explain why an object cannot be deleted.
QStringList dependentsOf(const QDomElement &calculation, quint32 id)
{
    static const QRegularExpression reference_attribute(
        QStringLiteral("point|line[12]|arc|curve|center|spline|path|object|axis"),
        QRegularExpression::CaseInsensitiveOption);
    QStringList result;
    for (QDomNode node = calculation.firstChild(); !node.isNull(); node = node.nextSibling())
    {
        const QDomElement element = node.toElement();
        if (!element.isNull() && element.attribute(QStringLiteral("id")).toUInt() != id)
        {
            const QDomNamedNodeMap attributes = element.attributes();
            bool refers = false;
            for (int i = 0; i < attributes.count() && !refers; ++i)
            {
                const QDomAttr attribute = attributes.item(i).toAttr();
                refers = attribute.value() == QString::number(id) && attribute.name().contains(reference_attribute);
            }
            if (refers)
            {
                const QString label = element.attribute(QStringLiteral("name")).isEmpty()
                                          ? element.tagName() : element.attribute(QStringLiteral("name"));
                result << QStringLiteral("%1 (id %2)").arg(label, element.attribute(QStringLiteral("id")));
            }
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads the `id` argument of an object tool; sets `error` when it is missing or not a positive integer.
quint32 objectIdArg(const QJsonObject &arguments, const QString &purpose, QString &error)
{
    quint32 id = NULL_ID;
    const QJsonValue value = arguments.value(QStringLiteral("id"));
    if (!value.isDouble() || value.toDouble() < 1 || value.toDouble() != qFloor(value.toDouble()))
    {
        error = QStringLiteral("'id' is required: the id of the object to %1 (see list_objects).").arg(purpose);
    }
    else
    {
        id = static_cast<quint32>(value.toDouble());
    }
    return id;
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks that the object can be deleted and returns its element; sets `error` when it cannot.
QDomElement checkDeletable(const PatternContext &context, quint32 id, QString &error)
{
    QDomElement element;
    QDomElement calculation;
    if (!context.doc->getActiveNodeElement(VAbstractPattern::TagCalculation, calculation))
    {
        error = QStringLiteral("The active draft block has no calculation section.");
    }
    else
    {
        element = findElement(calculation, id);
        const QStringList dependents = dependentsOf(calculation, id);
        VAbstractTool *tool = qobject_cast<VAbstractTool *>(VAbstractPattern::getTool(id));
        if (element.isNull())
        {
            error = QStringLiteral("No object with id %1 in the active draft block (see list_objects).").arg(id);
        }
        else if (element.tagName() == QLatin1String("point") && element.attribute(AttrType) == QLatin1String("single"))
        {
            error = QStringLiteral("Object %1 is the base point of the draft block and cannot be deleted.").arg(id);
        }
        else if (tool == nullptr)
        {
            error = QStringLiteral("Object %1 cannot be deleted with this tool.").arg(id);
        }
        else if (tool->isUsed() || !dependents.isEmpty())
        {
            error = QStringLiteral("Object %1 is still used by: %2. Delete or change those first.")
                        .arg(id).arg(dependents.isEmpty() ? QStringLiteral("other objects")
                                                          : dependents.join(QStringLiteral(", ")));
        }
    }
    return element;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::deleteObject(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    QString error = context.error;
    const quint32 id = error.isEmpty() ? objectIdArg(arguments, QStringLiteral("delete"), error) : NULL_ID;
    const QDomElement element = error.isEmpty() ? checkDeletable(context, id, error) : QDomElement();
    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        const QString label = element.attribute(QStringLiteral("name")).isEmpty()
                                  ? element.tagName() : element.attribute(QStringLiteral("name"));
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: delete %1").arg(label));
        // The same steps as VAbstractTool::deleteTool(), which is protected and would ask for confirmation: clear the
        // selection, then push the undo command that removes the element and triggers a full parse.
        emit qApp->getSceneView()->itemClicked(nullptr);
        DelTool *command = new DelTool(context.doc, id);
        QObject::connect(command, &DelTool::NeedFullParsing, context.doc, &VAbstractPattern::NeedFullParsing);
        stack->push(command);
        stack->endMacro();

        QDomElement calculation;
        context.doc->getActiveNodeElement(VAbstractPattern::TagCalculation, calculation);
        if (!findElement(calculation, id).isNull())
        {
            result = McpToolResult::error(QStringLiteral("The object %1 could not be deleted.").arg(id));
        }
        else
        {
            result = McpToolResult::ok(QStringLiteral("Deleted %1 (id %2). Undo restores it.").arg(label).arg(id),
                                       QJsonObject{{QStringLiteral("id"), static_cast<qint64>(id)}});
        }
    }
    return result;
}

namespace
{
/// What kind of value an editable attribute holds.
enum class AttrKind { Text, Formula, Number, Reference, CurveReference, Direction };

/// One argument of `update_object`: the tool argument, the attribute it sets in the pattern file and its kind.
struct EditableAttr
{
    const char *argument;
    const char *attribute;
    AttrKind    kind;
};

//---------------------------------------------------------------------------------------------------------------------
/// The attributes that `update_object` may change, per element type (point type or "line").
QVector<EditableAttr> editableAttributes(const QDomElement &element)
{
    using Attrs = QVector<EditableAttr>;
    static const AttrKind text = AttrKind::Text;
    static const AttrKind formula = AttrKind::Formula;
    static const AttrKind number = AttrKind::Number;
    static const AttrKind point = AttrKind::Reference;
    static const AttrKind curve = AttrKind::CurveReference;
    const EditableAttr name{"name", "name", text};
    static const QMap<QString, Attrs> point_attributes{
        {VToolEndLine::ToolType, {{"length", "length", formula}, {"angle", "angle", formula},
                                  {"base_point_id", "basePoint", point}}},
        {VToolAlongLine::ToolType, {{"length", "length", formula}, {"base_point_id", "firstPoint", point},
                                    {"second_point_id", "secondPoint", point}}},
        {VToolNormal::ToolType, {{"length", "length", formula}, {"angle", "angle", number},
                                 {"base_point_id", "firstPoint", point}, {"second_point_id", "secondPoint", point}}},
        {VToolBisector::ToolType, {{"length", "length", formula}, {"first_point_id", "firstPoint", point},
                                   {"vertex_point_id", "secondPoint", point},
                                   {"third_point_id", "thirdPoint", point}}},
        {VToolLineIntersect::ToolType, {{"line1_point1_id", "p1Line1", point}, {"line1_point2_id", "p2Line1", point},
                                        {"line2_point1_id", "p1Line2", point},
                                        {"line2_point2_id", "p2Line2", point}}},
        {QStringLiteral("height"), {{"base_point_id", "basePoint", point}, {"line_point1_id", "p1Line", point},
                                    {"line_point2_id", "p2Line", point}}},
        {QStringLiteral("lineIntersectAxis"), {{"angle", "angle", formula}, {"base_point_id", "basePoint", point},
                                               {"first_point_id", "p1Line", point},
                                               {"second_point_id", "p2Line", point}}},
        {QStringLiteral("curveIntersectAxis"), {{"angle", "angle", formula}, {"base_point_id", "basePoint", point},
                                                {"curve_id", "curve", curve}}},
        {QStringLiteral("cutSpline"), {{"length", "length", formula}, {"from", "direction", AttrKind::Direction},
                                       {"curve_id", "spline", curve}}},
        {QStringLiteral("cutSplinePath"), {{"length", "length", formula}, {"from", "direction", AttrKind::Direction},
                                           {"curve_id", "splinePath", curve}}},
        {QStringLiteral("cutArc"), {{"length", "length", formula}, {"from", "direction", AttrKind::Direction},
                                    {"curve_id", "arc", curve}}},
        {QStringLiteral("shoulder"), {{"length", "length", formula}, {"line_point1_id", "p1Line", point},
                                      {"line_point2_id", "p2Line", point}, {"shoulder_point_id", "pShoulder", point}}},
        {QStringLiteral("triangle"), {{"axis_point1_id", "axisP1", point}, {"axis_point2_id", "axisP2", point},
                                      {"first_point_id", "firstPoint", point},
                                      {"second_point_id", "secondPoint", point}}},
        {QStringLiteral("intersectXY"), {{"x_from_point_id", "firstPoint", point},
                                         {"y_from_point_id", "secondPoint", point}}},
        {QStringLiteral("pointOfIntersectionCircles"), {{"center1_point_id", "c1Center", point},
                                                        {"center2_point_id", "c2Center", point},
                                                        {"radius1", "c1Radius", formula},
                                                        {"radius2", "c2Radius", formula}}},
        {QStringLiteral("pointOfContact"), {{"center_point_id", "center", point}, {"radius", "radius", formula},
                                            {"line_point1_id", "firstPoint", point},
                                            {"line_point2_id", "secondPoint", point}}},
        {QStringLiteral("pointFromCircleAndTangent"), {{"center_point_id", "cCenter", point},
                                                       {"tangent_point_id", "tangent", point},
                                                       {"radius", "cRadius", formula}}},
        {QStringLiteral("pointOfIntersectionArcs"), {{"first_arc_id", "firstArc", curve},
                                                     {"second_arc_id", "secondArc", curve}}},
        {QStringLiteral("pointFromArcAndTangent"), {{"arc_id", "arc", curve}, {"tangent_point_id", "tangent", point}}},
        {QStringLiteral("pointOfIntersectionCurves"), {{"first_curve_id", "curve1", curve},
                                                       {"second_curve_id", "curve2", curve}}},
        {QStringLiteral("single"), {{"x", "x", number}, {"y", "y", number}}}};
    const QString type = element.attribute(AttrType);
    Attrs attributes;
    if (element.tagName() == QLatin1String("line"))
    {
        attributes = {{"first_point_id", "firstPoint", point}, {"second_point_id", "secondPoint", point}};
    }
    else if (element.tagName() == QLatin1String("point") && point_attributes.contains(type))
    {
        attributes = point_attributes.value(type);
        attributes.prepend(name);
    }
    return attributes;
}

//---------------------------------------------------------------------------------------------------------------------
/// Position of the element with `id` in the calculation section, or -1.
int elementIndex(const QDomElement &calculation, quint32 id)
{
    int index = 0;
    int found = -1;
    for (QDomNode node = calculation.firstChild(); !node.isNull() && found < 0; node = node.nextSibling(), ++index)
    {
        const QDomElement element = node.toElement();
        if (!element.isNull() && element.attribute(QStringLiteral("id")).toUInt() == id)
        {
            found = index;
        }
    }
    return found;
}

//---------------------------------------------------------------------------------------------------------------------
/// The first attribute (other than the name) of an object in the section whose formula mentions the point name
/// `name` as part of a derived variable (Line_A_B, AngleLine_A_B, ...); empty if there is none.
QString formulaUsingName(const QDomElement &calculation, const QString &name)
{
    const QString escaped = QRegularExpression::escape(name);
    const QRegularExpression used_in_formula(
        QStringLiteral("(_%1(?![A-Za-z0-9]))|((?<![A-Za-z0-9])%1_)").arg(escaped));
    QString found;
    for (QDomNode node = calculation.firstChild(); !node.isNull() && found.isEmpty(); node = node.nextSibling())
    {
        const QDomElement other = node.toElement();
        const QDomNamedNodeMap attributes = other.attributes();
        for (int i = 0; !other.isNull() && i < attributes.count() && found.isEmpty(); ++i)
        {
            const QDomAttr attribute = attributes.item(i).toAttr();
            if (attribute.name() != QLatin1String("name") && attribute.value().contains(used_in_formula))
            {
                found = QStringLiteral("%1=\"%2\"").arg(attribute.name(), attribute.value());
            }
        }
    }
    return found;
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks a new name and stores it in `changes`; sets `error` when it is empty, taken or used by a formula.
void checkNewName(const QDomElement &calculation, const QDomElement &old_element, const QString &argument,
                  const QJsonValue &raw, QMap<QString, QString> &changes, QString &error)
{
    const QString text = raw.toString().trimmed();
    const QString old_name = old_element.attribute(QStringLiteral("name"));
    if (text.isEmpty())
    {
        error = QStringLiteral("'%1' must not be empty.").arg(argument);
    }
    else if (text != old_name && !VContainer::IsUnique(text))
    {
        error = QStringLiteral("The name \"%1\" is already used.").arg(text);
    }
    else
    {
        // Formulas refer to derived variables by point name (e.g. Line_A_B); renaming would break them.
        const QString user = text != old_name ? formulaUsingName(calculation, old_name) : QString();
        if (!user.isEmpty())
        {
            error = QStringLiteral("Renaming would break a formula that refers to \"%1\" (%2).").arg(old_name, user);
        }
        else
        {
            changes.insert(QStringLiteral("name"), text);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks a reference to another point and stores it in `changes`. An object may only use objects that come before
/// it; a later one would be a circular dependency.
void checkNewReference(const PatternContext &context, const QDomElement &calculation, quint32 id,
                       const EditableAttr &attribute, const QJsonObject &arguments,
                       QMap<QString, QString> &changes, QString &error)
{
    quint32 reference = NULL_ID;
    if (pointArg(context, arguments, attribute.argument, reference, error))
    {
        if (reference == id)
        {
            error = QStringLiteral("'%1' cannot refer to the object itself.").arg(QLatin1String(attribute.argument));
        }
        else if (elementIndex(calculation, reference) < 0 || elementIndex(calculation, reference)
                                                                  >= elementIndex(calculation, id))
        {
            error = QStringLiteral("'%1' = %2 comes after object %3; an object can only refer to earlier objects.")
                        .arg(QLatin1String(attribute.argument)).arg(reference).arg(id);
        }
        else
        {
            changes.insert(QLatin1String(attribute.attribute), QString::number(reference));
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks a new formula and stores it in `changes`. In the length of an alongLine point "CurrentLength" is valid, for
/// the points the point will have after the change. A number attribute (x, y, the extra angle of a normal) is stored
/// as a plain number.
void checkNewFormula(const PatternContext &context, const QDomElement &old_element, const EditableAttr &attribute,
                     const QJsonObject &arguments, QMap<QString, QString> &changes, QString &error)
{
    const QString formula = formulaArg(arguments, attribute.argument);
    QHash<QString, QSharedPointer<VInternalVariable>> scope = *context.data->DataVariables();
    double value = 0;
    if (old_element.attribute(AttrType) == VToolAlongLine::ToolType)
    {
        const quint32 first = arguments.contains(QStringLiteral("base_point_id"))
                                  ? static_cast<quint32>(arguments.value(QStringLiteral("base_point_id")).toDouble())
                                  : old_element.attribute(AttrFirstPoint).toUInt();
        const quint32 second = arguments.contains(QStringLiteral("second_point_id"))
                                   ? static_cast<quint32>(arguments.value(QStringLiteral("second_point_id")).toDouble())
                                   : old_element.attribute(AttrSecondPoint).toUInt();
        try
        {
            const QSharedPointer<VPointF> first_point = context.data->GeometricObject<VPointF>(first);
            const QSharedPointer<VPointF> second_point = context.data->GeometricObject<VPointF>(second);
            scope.insert(currentLength,
                         QSharedPointer<VInternalVariable>(new VLengthLine(first_point.data(), first,
                                                                           second_point.data(), second,
                                                                           *context.data->GetPatternUnit())));
        }
        catch (const VException &)
        {
            // Reported by the reference checks of the same call.
        }
    }
    if (formulaValue(scope, QLatin1String(attribute.argument), formula, value, error))
    {
        changes.insert(QLatin1String(attribute.attribute),
                       attribute.kind == AttrKind::Number ? QString::number(value, 'g', 12) : formula);
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks a reference to a curve or arc and stores it in `changes`; like points, it must come before the object.
void checkNewCurveReference(const PatternContext &context, const QDomElement &calculation, quint32 id,
                            const EditableAttr &attribute, const QJsonObject &arguments,
                            QMap<QString, QString> &changes, QString &error)
{
    const QJsonValue value = arguments.value(QLatin1String(attribute.argument));
    const quint32 reference = value.isDouble() ? static_cast<quint32>(value.toDouble()) : NULL_ID;
    const int position = elementIndex(calculation, reference);
    if (curveOf(context, reference).isNull() || position < 0)
    {
        error = QStringLiteral("'%1' must be the id of a curve or arc of the active draft block.")
                    .arg(QLatin1String(attribute.argument));
    }
    else if (position >= elementIndex(calculation, id))
    {
        error = QStringLiteral("'%1' = %2 comes after object %3; an object can only refer to earlier objects.")
                    .arg(QLatin1String(attribute.argument)).arg(reference).arg(id);
    }
    else
    {
        changes.insert(QLatin1String(attribute.attribute), QString::number(reference));
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks "from" of a cutCurve point ("start" or "end") and stores the direction in `changes`.
void checkNewDirection(const EditableAttr &attribute, const QJsonObject &arguments, QMap<QString, QString> &changes,
                       QString &error)
{
    const QString from = arguments.value(QLatin1String(attribute.argument)).toString().trimmed().toLower();
    if (from != QLatin1String("start") && from != QLatin1String("end"))
    {
        error = QStringLiteral("'from' must be \"start\" or \"end\".");
    }
    else
    {
        changes.insert(QLatin1String(attribute.attribute),
                       from == QLatin1String("start") ? QStringLiteral("forward") : QStringLiteral("backward"));
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// The object as it will be after a change: the old attributes with the changed ones on top.
struct ChangedObject
{
    const PatternContext                                 &context;
    const QDomElement                                    &element;
    const QMap<QString, QString>                         &changes;
    QHash<QString, QSharedPointer<VInternalVariable>>     variables;

    QString merged(const char *attribute) const
    {
        return changes.value(QLatin1String(attribute), element.attribute(QLatin1String(attribute)));
    }
    quint32 id(const char *attribute) const { return merged(attribute).toUInt(); }
    QPointF position(const char *attribute) const { return positionOf(context, id(attribute)); }
    /// The value of the formula in `attribute`; sets `problem` when it is wrong.
    double value(const char *attribute, QString &problem) const
    {
        double result = 0;
        formulaValue(variables, QLatin1String(attribute), merged(attribute), result, problem);
        return result;
    }
    CrossCirclesPoint crossing() const
    {
        return static_cast<CrossCirclesPoint>(element.attribute(QStringLiteral("crossPoint")).toInt());
    }
};

//---------------------------------------------------------------------------------------------------------------------
QString checkLineIntersect(const ChangedObject &object)
{
    QPointF ignored;
    const bool parallel = QLineF(object.position("p1Line1"), object.position("p2Line1"))
                              .intersects(QLineF(object.position("p1Line2"), object.position("p2Line2")), &ignored)
                          == QLineF::NoIntersection;
    return parallel ? QStringLiteral("The two lines would be parallel (or a line would have no length).")
                    : QString();
}

//---------------------------------------------------------------------------------------------------------------------
QString checkLineIntersectAxis(const ChangedObject &object)
{
    QString problem;
    const double angle = object.value("angle", problem);
    QLineF axis(object.position("basePoint"), object.position("basePoint") + QPointF(100, 0));
    axis.setAngle(angle);
    if (problem.isEmpty()
        && VToolLineIntersectAxis::FindPoint(axis, QLineF(object.position("p1Line"),
                                                          object.position("p2Line"))).isNull())
    {
        problem = QStringLiteral("The axis would not cross the line (they are parallel).");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkCurveIntersectAxis(const ChangedObject &object)
{
    QString problem;
    const double angle = object.value("angle", problem);
    const QSharedPointer<VAbstractCurve> curve = curveOf(object.context, object.id("curve"));
    QPointF crossing;
    if (problem.isEmpty()
        && (curve.isNull() || !VToolCurveIntersectAxis::FindPoint(object.position("basePoint"), angle, curve,
                                                                  &crossing)))
    {
        problem = QStringLiteral("The axis would not cross the curve.");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkCut(const ChangedObject &object)
{
    static const char *curve_attributes[] = {"arc", "splinePath", "spline"};
    quint32 curve_id = NULL_ID;
    for (const char *attribute : curve_attributes)
    {
        curve_id = object.element.hasAttribute(QLatin1String(attribute)) ? object.id(attribute) : curve_id;
    }
    QString problem;
    const QSharedPointer<VAbstractCurve> curve = curveOf(object.context, curve_id);
    const double length = object.value("length", problem);
    const double curve_length = curve.isNull() ? 0 : qApp->fromPixel(curve->GetLength());
    if (problem.isEmpty() && (curve.isNull() || length <= 0.01 || length >= curve_length - 0.01))
    {
        problem = QStringLiteral("The cut length would not lie between 0 and the length of the curve (%1 %2).")
                      .arg(curve_length, 0, 'f', 3).arg(UnitsToStr(qApp->patternUnit()));
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkTriangleObject(const ChangedObject &object)
{
    PointRequest request;
    request.base_id = object.id("axisP1");
    request.second_id = object.id("axisP2");
    request.third_id = object.id("firstPoint");
    request.fourth_id = object.id("secondPoint");
    QString problem;
    if (request.base_id == request.second_id || request.third_id == request.fourth_id)
    {
        problem = QStringLiteral("There would be no such triangle (a line has no length).");
    }
    else
    {
        checkTriangle(object.context, request, problem);
        problem = problem.isEmpty() ? problem
                                    : QStringLiteral("There would be no point on the axis that sees the two points "
                                                     "at a right angle.");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkShoulder(const ChangedObject &object)
{
    QString problem;
    const double length = object.value("length", problem);
    if (problem.isEmpty()
        && (length <= 0 || VToolShoulderPoint::FindPoint(object.position("p1Line"), object.position("p2Line"),
                                                         object.position("pShoulder"), qApp->toPixel(length))
                               == object.position("p2Line")))
    {
        problem = QStringLiteral("There would be no point at this distance from the shoulder point.");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkCircles(const ChangedObject &object)
{
    QString problem;
    const double radius1 = object.value("c1Radius", problem);
    const double radius2 = object.value("c2Radius", problem);
    if (problem.isEmpty() && (radius1 <= 0 || radius2 <= 0 || object.id("c1Center") == object.id("c2Center")))
    {
        problem = QStringLiteral("The two circles need different centers and radii greater than 0.");
    }
    else if (problem.isEmpty()
             && IntersectCirclesTool::FindPoint(object.position("c1Center"), object.position("c2Center"),
                                                qApp->toPixel(radius1), qApp->toPixel(radius2),
                                                object.crossing()).isNull())
    {
        problem = QStringLiteral("The two circles would not intersect.");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkCircleLine(const ChangedObject &object)
{
    QString problem;
    const double radius = object.value("radius", problem);
    if (problem.isEmpty() && (radius <= 0 || object.id("firstPoint") == object.id("secondPoint")))
    {
        problem = QStringLiteral("The line needs two different points and the radius must be greater than 0.");
    }
    else if (problem.isEmpty()
             && IntersectArcLineTool::FindPoint(qApp->toPixel(radius), object.position("center"),
                                                object.position("firstPoint"),
                                                object.position("secondPoint")).isNull())
    {
        problem = QStringLiteral("The circle and the line would not meet.");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkCircleTangent(const ChangedObject &object)
{
    QString problem;
    const double radius = object.value("cRadius", problem);
    if (problem.isEmpty() && (radius <= 0 || object.id("cCenter") == object.id("tangent")))
    {
        problem = QStringLiteral("The point must differ from the center and the radius must be greater than 0.");
    }
    else if (problem.isEmpty()
             && IntersectCircleTangentTool::FindPoint(object.position("tangent"), object.position("cCenter"),
                                                      qApp->toPixel(radius), object.crossing()).isNull())
    {
        problem = QStringLiteral("There would be no tangent: the point lies inside the circle.");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkArcs(const ChangedObject &object)
{
    QString problem;
    const QSharedPointer<VArc> arc1 = arcOf(object.context, object.id("firstArc"));
    const QSharedPointer<VArc> arc2 = arcOf(object.context, object.id("secondArc"));
    if (arc1.isNull() || arc2.isNull() || object.id("firstArc") == object.id("secondArc"))
    {
        problem = QStringLiteral("'first_arc_id' and 'second_arc_id' must be two different arcs.");
    }
    else if (VToolPointOfIntersectionArcs::FindPoint(arc1.data(), arc2.data(), object.crossing()).isNull())
    {
        problem = QStringLiteral("The two arcs would not intersect.");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkArcTangent(const ChangedObject &object)
{
    QString problem;
    const QSharedPointer<VArc> arc = arcOf(object.context, object.id("arc"));
    if (arc.isNull())
    {
        problem = QStringLiteral("'arc_id' must be an arc of the active draft block.");
    }
    else if (IntersectCircleTangentTool::FindPoint(object.position("tangent"),
                                                   static_cast<QPointF>(arc->GetCenter()), arc->GetRadius(),
                                                   object.crossing()).isNull())
    {
        problem = QStringLiteral("There would be no tangent: the point lies inside the arc's circle.");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
QString checkCurves(const ChangedObject &object)
{
    QString problem;
    const QSharedPointer<VAbstractCurve> first = curveOf(object.context, object.id("curve1"));
    const QSharedPointer<VAbstractCurve> second = curveOf(object.context, object.id("curve2"));
    const VCrossCurvesPoint vertical =
        static_cast<VCrossCurvesPoint>(object.element.attribute(QStringLiteral("vCrossPoint")).toInt());
    const HCrossCurvesPoint horizontal =
        static_cast<HCrossCurvesPoint>(object.element.attribute(QStringLiteral("hCrossPoint")).toInt());
    if (first.isNull() || second.isNull() || object.id("curve1") == object.id("curve2"))
    {
        problem = QStringLiteral("'first_curve_id' and 'second_curve_id' must be two different curves.");
    }
    else if (VToolPointOfIntersectionCurves::FindPoint(first->getPoints(), second->getPoints(), vertical,
                                                       horizontal).isNull())
    {
        problem = QStringLiteral("The two curves would not cross.");
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
/// Circle, arc and curve intersections, cuts, axes and the like must still exist after the change; the program would
/// otherwise stop on an error dialog while re-computing the pattern. Returns the problem, or an empty text.
QString checkGeometryAfterChange(const PatternContext &context, const QDomElement &element,
                                 const QMap<QString, QString> &changes)
{
    using Checker = QString (*)(const ChangedObject &);
    static const QMap<QString, Checker> checkers{
        {VToolLineIntersect::ToolType, checkLineIntersect},
        {QStringLiteral("lineIntersectAxis"), checkLineIntersectAxis},
        {QStringLiteral("curveIntersectAxis"), checkCurveIntersectAxis},
        {QStringLiteral("cutSpline"), checkCut},
        {QStringLiteral("cutSplinePath"), checkCut},
        {QStringLiteral("cutArc"), checkCut},
        {QStringLiteral("triangle"), checkTriangleObject},
        {QStringLiteral("shoulder"), checkShoulder},
        {QStringLiteral("pointOfIntersectionCircles"), checkCircles},
        {QStringLiteral("pointOfContact"), checkCircleLine},
        {QStringLiteral("pointFromCircleAndTangent"), checkCircleTangent},
        {QStringLiteral("pointOfIntersectionArcs"), checkArcs},
        {QStringLiteral("pointFromArcAndTangent"), checkArcTangent},
        {QStringLiteral("pointOfIntersectionCurves"), checkCurves}};
    QString problem;
    const Checker checker = checkers.value(element.attribute(AttrType), nullptr);
    if (checker != nullptr)
    {
        try
        {
            const ChangedObject object{context, element, changes, *context.data->DataVariables()};
            problem = checker(object);
        }
        catch (const VException &)
        {
            problem = QStringLiteral("The new references are not valid for this object.");
        }
    }
    return problem;
}

//---------------------------------------------------------------------------------------------------------------------
/// Validates all arguments of an `update_object` call against the editable attributes. Fills `changes` (attribute ->
/// new value); sets `error` and leaves the pattern untouched when anything is wrong.
void collectChanges(const PatternContext &context, const QDomElement &calculation, const QDomElement &old_element,
                    quint32 id, const QJsonObject &arguments, QMap<QString, QString> &changes, QString &error)
{
    const QVector<EditableAttr> editable = editableAttributes(old_element);
    QStringList known;
    for (const EditableAttr &attribute : editable)
    {
        known << QLatin1String(attribute.argument);
    }
    if (editable.isEmpty())
    {
        error = QStringLiteral("Objects of this kind cannot be changed with this tool.");
    }
    // Unknown arguments are an error: a typo must not be silently ignored.
    for (auto it = arguments.constBegin(); it != arguments.constEnd() && error.isEmpty(); ++it)
    {
        if (it.key() != QLatin1String("id") && !known.contains(it.key()))
        {
            error = QStringLiteral("'%1' cannot be changed on this object. Changeable: %2.")
                        .arg(it.key(), known.join(QStringLiteral(", ")));
        }
    }
    for (int i = 0; i < editable.size() && error.isEmpty(); ++i)
    {
        const EditableAttr &attribute = editable.at(i);
        if (arguments.contains(QLatin1String(attribute.argument)))
        {
            switch (attribute.kind)
            {
                case AttrKind::Text:
                    checkNewName(calculation, old_element, QLatin1String(attribute.argument),
                                 arguments.value(QLatin1String(attribute.argument)), changes, error);
                    break;
                case AttrKind::Formula:
                case AttrKind::Number:
                    checkNewFormula(context, old_element, attribute, arguments, changes, error);
                    break;
                case AttrKind::Reference:
                    checkNewReference(context, calculation, id, attribute, arguments, changes, error);
                    break;
                case AttrKind::CurveReference:
                    checkNewCurveReference(context, calculation, id, attribute, arguments, changes, error);
                    break;
                case AttrKind::Direction:
                    checkNewDirection(attribute, arguments, changes, error);
                    break;
            }
        }
    }
    if (error.isEmpty() && changes.isEmpty())
    {
        error = QStringLiteral("Nothing to change: give at least one of: %1.").arg(known.join(QStringLiteral(", ")));
    }
    if (error.isEmpty())
    {
        const QString problem = checkGeometryAfterChange(context, old_element, changes);
        error = problem.isEmpty() ? QString() : problem + QStringLiteral(" Nothing was changed.");
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::updateObject(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    QString error = context.error;
    const quint32 id = error.isEmpty() ? objectIdArg(arguments, QStringLiteral("change"), error) : NULL_ID;
    QDomElement calculation;
    QDomElement old_element;
    if (error.isEmpty() && !context.doc->getActiveNodeElement(VAbstractPattern::TagCalculation, calculation))
    {
        error = QStringLiteral("The active draft block has no calculation section.");
    }
    else if (error.isEmpty())
    {
        old_element = findElement(calculation, id);
        if (old_element.isNull())
        {
            error = QStringLiteral("No object with id %1 in the active draft block (see list_objects).").arg(id);
        }
    }

    QMap<QString, QString> changes;   // attribute -> new value
    if (error.isEmpty())
    {
        collectChanges(context, calculation, old_element, id, arguments, changes, error);
    }
    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        // Same undo command as the tool dialogs use.
        QDomElement new_element = old_element.cloneNode().toElement();
        for (auto it = changes.constBegin(); it != changes.constEnd(); ++it)
        {
            context.doc->SetAttribute(new_element, it.key(), it.value());
        }
        const QString label = old_element.attribute(QStringLiteral("name")).isEmpty()
                                  ? old_element.tagName() : old_element.attribute(QStringLiteral("name"));
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: change %1").arg(label));
        SaveToolOptions *save = new SaveToolOptions(old_element, new_element, context.doc, id);
        QObject::connect(save, &SaveToolOptions::NeedLiteParsing, context.doc, &VAbstractPattern::LiteParseTree);
        stack->push(save);
        stack->endMacro();

        QJsonObject details{{QStringLiteral("id"), static_cast<qint64>(id)}};
        try
        {
            if (context.data->GetGObject(id)->getType() == GOType::Point)
            {
                details = pointJson(id, *context.data->GeometricObject<VPointF>(id));
            }
        }
        catch (const VException &)
        {
            // Objects without a position (lines) are reported by id only.
        }
        result = McpToolResult::ok(QStringLiteral("Changed %1 (id %2). Undo restores the old values.")
                                       .arg(label).arg(id),
                                   details);
    }
    return result;
}

namespace
{
/// State of one custom variable, for undo.
struct VariableState
{
    bool    exists = false;
    QString formula;
    QString description;
    int     index = 0;      ///< position among the variables
};

//---------------------------------------------------------------------------------------------------------------------
/// Creates, changes or deletes a custom variable as one undo step. The variables dialog edits the pattern directly
/// without the undo stack, so this command does the same edits through VPattern and re-parses like the dialog does.
class VariableCommand : public QUndoCommand
{
public:
    VariableCommand(VPattern *doc, const QString &name, const VariableState &before, const VariableState &after,
                    const QString &text)
        : QUndoCommand(text)
        , m_doc(doc)
        , m_name(name)
        , m_before(before)
        , m_after(after)
    {}

    void redo() override
    {
        apply(m_after, m_before);
    }

    void undo() override
    {
        apply(m_before, m_after);
    }

private:
    void apply(const VariableState &target, const VariableState &current)
    {
        if (!target.exists)
        {
            if (current.exists)
            {
                m_doc->removeCustomVariable(m_name);
            }
        }
        else
        {
            if (!current.exists)
            {
                m_doc->addEmptyCustomVariable(m_name);   // appended; move it back to its old position
                const int count = m_doc->elementsByTagName(VAbstractPattern::TagVariables).at(0).childNodes().count();
                for (int i = count - 1; i > target.index; --i)
                {
                    m_doc->moveVariableUp(m_name);
                }
            }
            m_doc->setVariableFormula(m_name, target.formula);
            m_doc->setVariableDescription(m_name, target.description);
        }
        m_doc->LiteParseVariables();
        m_doc->LiteParseTree(Document::LiteParse);
    }

    VPattern      *m_doc;
    QString        m_name;
    VariableState  m_before;
    VariableState  m_after;
};

//---------------------------------------------------------------------------------------------------------------------
/// Variables are referenced in formulas as #name.
const QRegularExpression &variableReference()
{
    static const QRegularExpression expression(QStringLiteral("#[\\p{L}_][\\p{L}\\p{N}_]*"));
    return expression;
}

//---------------------------------------------------------------------------------------------------------------------
QStringList referencesIn(const QString &formula)
{
    QStringList result;
    QRegularExpressionMatchIterator it = variableReference().globalMatch(formula);
    while (it.hasNext())
    {
        result << it.next().captured();
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
/// True if giving `name` the formula `formula` would make the variables depend on each other in a circle.
bool createsCycle(const VContainer *data, const QString &name, const QString &formula)
{
    QMap<QString, QStringList> graph;
    const QMap<QString, QSharedPointer<CustomVariable>> all = data->variablesData();
    for (auto it = all.constBegin(); it != all.constEnd(); ++it)
    {
        graph.insert(it.key(), referencesIn(it.value()->GetFormula()));
    }
    graph.insert(name, referencesIn(formula));

    bool cycle = false;
    QStringList pending = graph.value(name);
    QSet<QString> seen;
    while (!pending.isEmpty() && !cycle)
    {
        const QString current = pending.takeLast();
        cycle = current == name;
        if (!cycle && !seen.contains(current))
        {
            seen.insert(current);
            pending << graph.value(current);
        }
    }
    return cycle;
}

//---------------------------------------------------------------------------------------------------------------------
/// The variable's state as stored now (exists == false if there is none).
VariableState currentState(const VContainer *data, const QString &internal_name)
{
    VariableState state;
    const QMap<QString, QSharedPointer<CustomVariable>> all = data->variablesData();
    // Variables are kept in file order by their index.
    const QMap<quint32, QString> by_index = variableNamesByIndex(all);
    int index = 0;
    for (auto it = by_index.constBegin(); it != by_index.constEnd() && !state.exists; ++it, ++index)
    {
        if (it.value() == internal_name)
        {
            const QSharedPointer<CustomVariable> variable = all.value(internal_name);
            state.exists = true;
            state.formula = variable->GetFormula();
            state.description = variable->GetDescription();
            state.index = index;
        }
    }
    if (!state.exists)
    {
        state.index = all.size();
    }
    return state;
}

//---------------------------------------------------------------------------------------------------------------------
/// Validates a variable name given without the leading "#". Returns an empty string if it is fine.
QString checkVariableName(const QString &name)
{
    static const QRegularExpression valid(QStringLiteral("^[\\p{L}_][\\p{L}\\p{N}_]*$"));
    QString error;
    if (!name.contains(valid))
    {
        error = QStringLiteral("The variable name \"%1\" is not valid: use letters, digits and underscores, starting "
                               "with a letter or underscore, and do not type the leading #.").arg(name);
    }
    return error;
}

//---------------------------------------------------------------------------------------------------------------------
/// The places (objects and other variables) whose formulas still use the variable.
QStringList variableUsers(VPattern *doc, const VContainer *data, const QString &internal_name)
{
    const QRegularExpression used(QRegularExpression::escape(internal_name) + QStringLiteral("(?![\\p{L}\\p{N}_])"));
    QStringList places;
    const QVector<VFormulaField> expressions = doc->ListExpressions();
    for (const VFormulaField &field : expressions)
    {
        // Variables are checked separately below.
        if (field.element.tagName() != QLatin1String("variable") && field.expression.contains(used))
        {
            const QString label = field.element.attribute(QStringLiteral("name")).isEmpty()
                                      ? field.element.tagName() : field.element.attribute(QStringLiteral("name"));
            places << QStringLiteral("%1 (id %2, %3)").arg(label, field.element.attribute(QStringLiteral("id")),
                                                          field.attribute);
        }
    }
    const QMap<QString, QSharedPointer<CustomVariable>> all = data->variablesData();
    for (auto it = all.constBegin(); it != all.constEnd(); ++it)
    {
        if (it.key() != internal_name && it.value()->GetFormula().contains(used))
        {
            places << QStringLiteral("variable %1").arg(it.value()->GetName());
        }
    }
    places.removeDuplicates();
    return places;
}

//---------------------------------------------------------------------------------------------------------------------
/// The variable tools need the pattern as VPattern, not only as VAbstractPattern.
VPattern *currentPattern()
{
    return qobject_cast<VPattern *>(qApp->getCurrentDocument());
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks the formula of `set_variable`; sets `error` when it is invalid or would make the variable depend on itself.
void checkVariableFormula(const VContainer *data, const QString &name, const QString &internal_name,
                          const QString &formula, QString &error)
{
    // Evaluate against the existing variables, but never against the variable's own current value.
    QHash<QString, QSharedPointer<VInternalVariable>> variables = *data->DataVariables();
    variables.remove(internal_name);
    if (checkFormula(variables, QStringLiteral("formula"), formula, error)
        && createsCycle(data, internal_name, formula))
    {
        error = QStringLiteral("The formula would make \"%1\" depend on itself (directly or through other "
                               "variables).").arg(name);
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::setVariable(const QJsonObject &arguments)
{
    McpToolResult result;
    VPattern *doc = currentPattern();
    VContainer *data = qApp->getCurrentData();
    const QString name = stringArg(arguments, "name");
    const QString internal_name = CustomIncrSign + name;
    QString error = doc == nullptr || data == nullptr ? QStringLiteral("No pattern is open in Seamly2D.")
                                                      : checkVariableName(name);

    VariableState before;
    QString formula = formulaArg(arguments, "formula");
    QString description;
    if (error.isEmpty())
    {
        before = currentState(data, internal_name);
        description = arguments.contains(QStringLiteral("description"))
                          ? arguments.value(QStringLiteral("description")).toString() : before.description;
        // A new variable needs a formula; an existing one keeps what is not given.
        if (formula.isEmpty() && !before.exists)
        {
            error = QStringLiteral("'formula' is required for a new variable (a number or a formula such as "
                                   "\"waist/4\").");
        }
        else if (formula.isEmpty())
        {
            formula = before.formula;
        }
        if (error.isEmpty() && !before.exists && !VContainer::IsUnique(internal_name))
        {
            error = QStringLiteral("The name \"%1\" is already used.").arg(name);
        }
    }
    if (error.isEmpty())
    {
        checkVariableFormula(data, name, internal_name, formula, error);
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        VariableState after;
        after.exists = true;
        after.formula = formula;
        after.description = description;
        after.index = before.index;
        qApp->getUndoStack()->push(
            new VariableCommand(doc, internal_name, before, after,
                                QObject::tr("MCP: %1 variable %2").arg(before.exists ? QObject::tr("change")
                                                                                     : QObject::tr("add"), name)));

        // Read the result back from the freshly parsed data.
        const QSharedPointer<CustomVariable> variable =
            qApp->getCurrentData()->getVariable<CustomVariable>(internal_name);
        result = McpToolResult::ok(
            QStringLiteral("%1 variable %2 = %3 (formula \"%4\"). Use it in formulas as %5. Undo restores the "
                           "previous state.")
                .arg(before.exists ? QStringLiteral("Changed") : QStringLiteral("Added"), name)
                .arg(round3(*variable->GetValue())).arg(formula, internal_name),
            QJsonObject{{QStringLiteral("name"), name},
                        {QStringLiteral("reference"), internal_name},
                        {QStringLiteral("formula"), formula},
                        {QStringLiteral("value"), round3(*variable->GetValue())},
                        {QStringLiteral("description"), description}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::deleteVariable(const QJsonObject &arguments)
{
    McpToolResult result;
    VPattern *doc = currentPattern();
    VContainer *data = qApp->getCurrentData();
    const QString name = stringArg(arguments, "name");
    const QString internal_name = CustomIncrSign + name;
    QString error;
    VariableState before;
    QStringList users;
    if (doc == nullptr || data == nullptr)
    {
        error = QStringLiteral("No pattern is open in Seamly2D.");
    }
    else
    {
        before = currentState(data, internal_name);
        if (!before.exists)
        {
            error = QStringLiteral("There is no variable named \"%1\" (see list_variables).").arg(name);
        }
        else
        {
            // Refuse while any formula still uses it: tools and other variables.
            users = variableUsers(doc, data, internal_name);
            if (!users.isEmpty())
            {
                error = QStringLiteral("The variable \"%1\" is still used by: %2. Change those first.")
                            .arg(name, users.join(QStringLiteral(", ")));
            }
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        VariableState after;   // exists == false
        after.index = before.index;
        qApp->getUndoStack()->push(new VariableCommand(doc, internal_name, before, after,
                                                       QObject::tr("MCP: delete variable %1").arg(name)));
        result = McpToolResult::ok(QStringLiteral("Deleted variable %1. Undo restores it.").arg(name),
                                   QJsonObject{{QStringLiteral("name"), name}});
    }
    return result;
}

namespace
{
/// VAbstractTool::PrepareNodes() is protected static; a derived struct that is never instantiated may expose it.
struct ToolAccess : VAbstractTool
{
    using VAbstractTool::PrepareNodes;
};

//---------------------------------------------------------------------------------------------------------------------
/// Piece node type for a draft object, or Tool::LAST_ONE_DO_NOT_USE if the object cannot be part of a piece outline.
Tool nodeTypeFor(GOType type)
{
    Tool node_type = Tool::LAST_ONE_DO_NOT_USE;
    switch (type)
    {
        case GOType::Point:
            node_type = Tool::NodePoint;
            break;
        case GOType::Arc:
            node_type = Tool::NodeArc;
            break;
        case GOType::EllipticalArc:
            node_type = Tool::NodeElArc;
            break;
        case GOType::Spline:
        case GOType::CubicBezier:
            node_type = Tool::NodeSpline;
            break;
        case GOType::SplinePath:
        case GOType::CubicBezierPath:
            node_type = Tool::NodeSplinePath;
            break;
        default:
            break;
    }
    return node_type;
}

//---------------------------------------------------------------------------------------------------------------------
double polygonArea(const QVector<QPointF> &points)
{
    double twice = 0;
    for (int i = 0; i < points.size(); ++i)
    {
        const QPointF &a = points.at(i);
        const QPointF &b = points.at((i + 1) % points.size());
        twice += a.x() * b.y() - b.x() * a.y();
    }
    return qAbs(twice) / 2.0;
}

//---------------------------------------------------------------------------------------------------------------------
double polygonPerimeter(const QVector<QPointF> &points)
{
    double length = 0;
    for (int i = 0; i < points.size(); ++i)
    {
        length += QLineF(points.at(i), points.at((i + 1) % points.size())).length();
    }
    return length;
}

//---------------------------------------------------------------------------------------------------------------------
/// Names used for the notch types in the tools; the index is the NotchType value.
const QStringList notch_types{QStringLiteral("slit"), QStringLiteral("t"), QStringLiteral("v_internal"),
                              QStringLiteral("v_external"), QStringLiteral("u"), QStringLiteral("castle"),
                              QStringLiteral("diamond")};
const QStringList notch_sub_types{QStringLiteral("straightforward"), QStringLiteral("bisector"),
                                  QStringLiteral("intersection")};
const QStringList corner_types{QStringLiteral("by_length"), QStringLiteral("intersection"),
                               QStringLiteral("first_edge_symmetry"), QStringLiteral("second_edge_symmetry"),
                               QStringLiteral("first_edge_right_angle"), QStringLiteral("second_edge_right_angle")};

//---------------------------------------------------------------------------------------------------------------------
/// The notches of a piece: the point, type, count and where they are shown.
QJsonArray notchesJson(const VPiece &piece, const VContainer *data)
{
    QJsonArray notches;
    for (int i = 0; i < piece.GetPath().nodeCount(); ++i)
    {
        const VPieceNode node = piece.GetPath().at(i);
        if (node.GetTypeTool() == Tool::NodePoint && node.isNotch())
        {
            try
            {
                const QSharedPointer<VPointF> point = data->GeometricObject<VPointF>(node.GetId());
                notches.append(QJsonObject{
                    {QStringLiteral("pointId"), static_cast<qint64>(point->getIdObject())},
                    {QStringLiteral("name"), point->name()},
                    {QStringLiteral("type"), notch_types.value(static_cast<int>(node.getNotchType()))},
                    {QStringLiteral("count"), node.getNotchCount()},
                    {QStringLiteral("onCutline"), node.showNotch()},
                    {QStringLiteral("onSeamline"), node.showSeamlineNotch()}});
            }
            catch (const VException &)
            {
                // A node that cannot be resolved is left out.
            }
        }
    }
    return notches;
}

//---------------------------------------------------------------------------------------------------------------------
/// The seam allowance corners of a piece that differ from the default (by length, width of the piece).
QJsonArray cornersJson(const VPiece &piece, const VContainer *data)
{
    QJsonArray corners;
    for (int i = 0; i < piece.GetPath().nodeCount(); ++i)
    {
        const VPieceNode node = piece.GetPath().at(i);
        const bool is_default = node.GetAngleType() == PieceNodeAngle::ByLength
                                && node.GetFormulaSABefore() == currentSeamAllowance
                                && node.GetFormulaSAAfter() == currentSeamAllowance;
        if (node.GetTypeTool() == Tool::NodePoint && !is_default)
        {
            try
            {
                const QSharedPointer<VPointF> point = data->GeometricObject<VPointF>(node.GetId());
                corners.append(QJsonObject{
                    {QStringLiteral("pointId"), static_cast<qint64>(point->getIdObject())},
                    {QStringLiteral("name"), point->name()},
                    {QStringLiteral("corner"), corner_types.value(static_cast<int>(node.GetAngleType()))},
                    {QStringLiteral("widthBefore"), node.GetFormulaSABefore() == currentSeamAllowance
                                                        ? QStringLiteral("default") : node.GetFormulaSABefore()},
                    {QStringLiteral("widthAfter"), node.GetFormulaSAAfter() == currentSeamAllowance
                                                       ? QStringLiteral("default") : node.GetFormulaSAAfter()}});
            }
            catch (const VException &)
            {
                // A node that cannot be resolved is left out.
            }
        }
    }
    return corners;
}

//---------------------------------------------------------------------------------------------------------------------
/// The two labels of a piece: visibility, size, font, angle and position measured from the top left of the piece.
QJsonObject labelsJson(const VPiece &piece, const VContainer *data)
{
    QRectF box;
    try
    {
        box = QPolygonF(piece.mainPathPoints(data)).boundingRect();
    }
    catch (const VException &)
    {
        // Without an outline the positions are measured from the origin.
    }
    const auto describe = [&box](const VPatternLabelData &label)
    {
        return QJsonObject{{QStringLiteral("visible"), label.IsVisible()},
                           {QStringLiteral("width"), label.GetLabelWidth()},
                           {QStringLiteral("height"), label.GetLabelHeight()},
                           {QStringLiteral("fontSize"), label.getFontSize()},
                           {QStringLiteral("angle"), label.getRotation()},
                           {QStringLiteral("x"), round3(qApp->fromPixel(label.GetPos().x() - box.left()))},
                           {QStringLiteral("y"), round3(qApp->fromPixel(label.GetPos().y() - box.top()))}};
    };
    return QJsonObject{{QStringLiteral("piece"), describe(piece.GetPatternPieceData())},
                       {QStringLiteral("pattern"), describe(piece.GetPatternInfo())}};
}

//---------------------------------------------------------------------------------------------------------------------
/// Describes a piece: name, size of the outline, seam allowance, cutting instructions, area and perimeter.
QJsonObject pieceJson(const VContainer *data, quint32 id, const VPiece &piece)
{
    QJsonObject result{{QStringLiteral("id"), static_cast<qint64>(id)},
                       {QStringLiteral("name"), piece.GetName()},
                       {QStringLiteral("nodes"), piece.GetPath().nodeCount()},
                       {QStringLiteral("seamAllowance"), piece.hasSeamAllowance()},
                       {QStringLiteral("seamAllowanceWidth"), round3(piece.GetSAWidth())}};
    // A piece can belong to another draft block than the active one; its tool keeps the data it needs (this is also
    // what the layout code uses).
    VAbstractTool *tool = qobject_cast<VAbstractTool *>(VAbstractPattern::getTool(id));
    const VContainer *piece_data = tool != nullptr ? tool->getData() : data;

    const VPieceLabelData &label = piece.GetPatternPieceData();
    result.insert(QStringLiteral("quantity"), label.GetQuantity());
    result.insert(QStringLiteral("onFold"), label.IsOnFold());
    result.insert(QStringLiteral("inLayout"), piece.isInLayout());
    if (!label.GetLetter().isEmpty())
    {
        result.insert(QStringLiteral("letter"), label.GetLetter());
    }
    if (!label.GetAnnotation().isEmpty())
    {
        result.insert(QStringLiteral("annotation"), label.GetAnnotation());
    }
    const VGrainlineData &grainline = piece.GetGrainlineGeometry();
    result.insert(QStringLiteral("grainline"),
                  grainline.IsVisible()
                      ? QJsonObject{{QStringLiteral("visible"), true},
                                    {QStringLiteral("angle"), grainline.getRotation()},
                                    {QStringLiteral("length"), grainline.getLength()}}
                      : QJsonObject{{QStringLiteral("visible"), false}});
    QJsonArray anchors;
    for (const quint32 anchor : piece.getAnchors())
    {
        try
        {
            anchors.append(QJsonObject{{QStringLiteral("name"), piece_data->GeometricObject<VPointF>(anchor)->name()}});
        }
        catch (const VException &)
        {
            // An anchor point that cannot be resolved is left out.
        }
    }
    result.insert(QStringLiteral("anchorPoints"), anchors);
    result.insert(QStringLiteral("internalPaths"), piece.getInternalPaths().size());
    result.insert(QStringLiteral("notches"), notchesJson(piece, piece_data));
    result.insert(QStringLiteral("corners"), cornersJson(piece, piece_data));
    result.insert(QStringLiteral("labels"), labelsJson(piece, piece_data));
    try
    {
        const QVector<QPointF> outline = piece.mainPathPoints(piece_data);
        const double unit_factor = qApp->fromPixel(1.0);
        result.insert(QStringLiteral("area"), round3(polygonArea(outline) * unit_factor * unit_factor));
        result.insert(QStringLiteral("perimeter"), round3(polygonPerimeter(outline) * unit_factor));
    }
    catch (const VException &exception)
    {
        result.insert(QStringLiteral("measureError"), exception.ErrorMessage());
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
/// The scene that shows the pattern pieces. The main window owns two scenes, the draft scene (created first) and the
/// piece scene; both are its children, in creation order. Returns nullptr when that does not hold.
VMainGraphicsScene *pieceScene()
{
    VMainGraphicsScene *scene = nullptr;
    const QWidget *window = qApp->getMainWindow();
    if (window != nullptr)
    {
        const QList<VMainGraphicsScene *> scenes =
            window->findChildren<VMainGraphicsScene *>(QString(), Qt::FindDirectChildrenOnly);
        if (scenes.size() == 2)
        {
            scene = scenes.at(1);
        }
    }
    return scene;
}

//---------------------------------------------------------------------------------------------------------------------
/// True if another piece than `except_id` already has this name.
bool pieceNameTaken(const VContainer *data, const QString &name, quint32 except_id)
{
    bool taken = false;
    const QHash<quint32, VPiece> *pieces = data->DataPieces();
    for (auto it = pieces->constBegin(); it != pieces->constEnd() && !taken; ++it)
    {
        taken = it.key() != except_id && it.value().GetName() == name;
    }
    return taken;
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks `seam_allowance_width` (a number or formula, not negative). Without it the default seam allowance of the
/// preferences is used, like the Piece tool dialog does. Sets `error` when it is invalid.
QString seamAllowanceWidth(const PatternContext &context, const QJsonObject &arguments, double &value, QString &error)
{
    QString width = formulaArg(arguments, "seam_allowance_width");
    if (width.isEmpty())
    {
        value = UnitConvertor(qApp->Settings()->GetDefaultSeamAllowance(), StrToUnits(qApp->Settings()->getUnit()),
                              qApp->patternUnit());
        width = QString::number(value);
    }
    else if (formulaValue(*context.data->DataVariables(), QStringLiteral("seam_allowance_width"), width, value, error)
             && value < 0)
    {
        error = QStringLiteral("'seam_allowance_width' must not be negative.");
    }
    return width;
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads the nodes of an outline or an internal path (`what`) in order. Sets `error` and leaves `nodes` incomplete when
/// an entry is not usable.
void readOutline(const PatternContext &context, const QJsonArray &entries, const QString &what,
                 QVector<VPieceNode> &nodes, QString &error)
{
    QSet<quint32> used;
    int point_nodes = 0;
    for (int i = 0; i < entries.size() && error.isEmpty(); ++i)
    {
        const QJsonValue entry = entries.at(i);
        const QJsonValue id_value = entry.isObject() ? entry.toObject().value(QStringLiteral("id")) : entry;
        quint32 id = NULL_ID;
        Tool type = Tool::LAST_ONE_DO_NOT_USE;
        if (!id_value.isDouble() || id_value.toDouble() < 1 || id_value.toDouble() != qFloor(id_value.toDouble()))
        {
            error = QStringLiteral("nodes[%1] must be an object id (see list_objects).").arg(i);
        }
        else if (used.contains(id = static_cast<quint32>(id_value.toDouble())))
        {
            error = QStringLiteral("Object %1 appears twice in 'nodes'.").arg(id);
        }
        else
        {
            used.insert(id);
            try
            {
                const QSharedPointer<VGObject> object = context.data->GetGObject(id);
                type = object.isNull() ? Tool::LAST_ONE_DO_NOT_USE : nodeTypeFor(object->getType());
                if (type == Tool::LAST_ONE_DO_NOT_USE)
                {
                    error = QStringLiteral("nodes[%1] = %2 cannot be part of a %3 (use points, curves and arcs; "
                                           "straight edges between consecutive points need no entry).")
                                .arg(i).arg(id).arg(what);
                }
            }
            catch (const VException &)
            {
                error = QStringLiteral("nodes[%1] = %2 does not exist in the active draft block (see list_objects).")
                            .arg(i).arg(id);
            }
        }
        if (error.isEmpty())
        {
            point_nodes += type == Tool::NodePoint ? 1 : 0;
            nodes.append(VPieceNode(id, type, entry.isObject()
                                                  && entry.toObject().value(QStringLiteral("reverse")).toBool(false)));
        }
    }
    if (error.isEmpty() && point_nodes < 2)
    {
        error = QStringLiteral("The %1 needs at least 2 points.").arg(what);
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Curves and arcs are drawn from one end to the other: flips them when they run against the direction of the outline
/// (`closed`) or path, unless the caller said how to run them.
void orientCurves(const PatternContext &context, const QJsonArray &entries, bool closed, QVector<VPieceNode> &nodes)
{
    for (int i = closed ? 0 : 1; i < nodes.size(); ++i)
    {
        const bool explicit_reverse = entries.at(i).isObject()
                                      && entries.at(i).toObject().contains(QStringLiteral("reverse"));
        const VPieceNode &previous = nodes.at((i + nodes.size() - 1) % nodes.size());
        if (nodes.at(i).GetTypeTool() != Tool::NodePoint && !explicit_reverse
            && previous.GetTypeTool() == Tool::NodePoint)
        {
            const QSharedPointer<VAbstractCurve> curve =
                context.data->GeometricObject<VAbstractCurve>(nodes.at(i).GetId());
            const QPointF from = static_cast<QPointF>(*context.data->GeometricObject<VPointF>(previous.GetId()));
            nodes[i].SetReverse(QLineF(from, curve->getLastPoint()).length()
                                < QLineF(from, curve->getFirstPoint()).length());
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Creates the piece like the Piece tool dialog does. Returns its id, or NULL_ID with `error` set.
quint32 createPiece(const PatternContext &context, VPiece piece, const QString &width, QString &error)
{
    quint32 new_id = NULL_ID;
    VMainGraphicsScene *scene = pieceScene();
    if (scene == nullptr)
    {
        error = QStringLiteral("The Seamly2D main window is not available.");
    }
    else
    {
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: add piece %1").arg(piece.GetName()));   // the tool ends this macro itself
        PatternPieceTool *tool = nullptr;
        try
        {
            piece.GetPath().setNodes(ToolAccess::PrepareNodes(piece.GetPath(), scene, context.doc, context.data));
            QString width_formula = width;
            tool = PatternPieceTool::Create(0, piece, width_formula, scene, context.doc, context.data,
                                            Document::FullParse, Source::FromGui);
            if (tool != nullptr)
            {
                tool->RefreshGeometry();
                new_id = tool->getId();
            }
            else
            {
                stack->endMacro();
                error = QStringLiteral("The piece could not be created.");
            }
        }
        catch (const VException &exception)
        {
            stack->endMacro();
            error = QStringLiteral("Could not create the piece: %1").arg(exception.ErrorMessage());
        }
    }
    return new_id;
}

//---------------------------------------------------------------------------------------------------------------------
/// A piece together with the data container that can resolve its nodes (a piece may belong to another draft block than
/// the active one, so the container of its own tool is used, like the layout code does).
struct PieceRef
{
    quint32           id = NULL_ID;
    PatternPieceTool *tool = nullptr;
    const VContainer *data = nullptr;
    VPiece            piece;
    QString           error;
};

//---------------------------------------------------------------------------------------------------------------------
/// Finds the piece named by `piece_id`; `error` is set when it does not exist or cannot be changed.
PieceRef findPiece(const QJsonObject &arguments)
{
    PieceRef ref;
    VContainer *current = qApp->getCurrentData();
    const QJsonValue id_value = arguments.value(QStringLiteral("piece_id"));
    if (current == nullptr || qApp->getCurrentDocument() == nullptr)
    {
        ref.error = QStringLiteral("No pattern is open in Seamly2D.");
    }
    else if (!id_value.isDouble() || id_value.toDouble() < 1 || id_value.toDouble() != qFloor(id_value.toDouble()))
    {
        ref.error = QStringLiteral("'piece_id' is required: the id of a piece (see list_pieces).");
    }
    else
    {
        ref.id = static_cast<quint32>(id_value.toDouble());
        if (!current->DataPieces()->contains(ref.id))
        {
            ref.error = QStringLiteral("There is no piece with id %1 (see list_pieces).").arg(ref.id);
        }
        else if ((ref.tool = qobject_cast<PatternPieceTool *>(VAbstractPattern::getTool(ref.id))) == nullptr)
        {
            ref.error = QStringLiteral("The piece %1 cannot be changed with this tool.").arg(ref.id);
        }
        else
        {
            ref.data = ref.tool->getData();
            ref.piece = ref.data->GetPiece(ref.id);
            if (ref.piece.isLocked())
            {
                ref.error = QStringLiteral("The piece \"%1\" is locked; unlock it in Seamly2D first.")
                                .arg(ref.piece.GetName());
            }
        }
    }
    return ref;
}

//---------------------------------------------------------------------------------------------------------------------
/// Pushes the change like the piece dialog does (SavePieceOptions) and reports the new state of the piece.
McpToolResult applyPieceChange(const PieceRef &ref, const VPiece &new_piece, const QString &undo_text,
                               const QString &message)
{
    VAbstractPattern *doc = qApp->getCurrentDocument();
    QUndoStack *stack = qApp->getUndoStack();
    stack->beginMacro(undo_text);
    SavePieceOptions *command = new SavePieceOptions(ref.piece, new_piece, doc, ref.id);
    QObject::connect(command, &SavePieceOptions::NeedLiteParsing, doc, &VAbstractPattern::LiteParseTree);
    stack->push(command);
    stack->endMacro();
    // Re-read: the lite parse rebuilds the piece data.
    const VContainer *data = ref.tool != nullptr ? ref.tool->getData() : qApp->getCurrentData();
    return McpToolResult::ok(message, pieceJson(data, ref.id, data->GetPiece(ref.id)));
}

//---------------------------------------------------------------------------------------------------------------------
/// Applies the properties of `update_piece` that were given to `piece`; sets `error` when one is invalid.
void applyPieceProperties(const PieceRef &ref, const QJsonObject &arguments, VPiece &piece, QString &error)
{
    if (arguments.contains(QStringLiteral("name")))
    {
        const QString name = stringArg(arguments, "name");
        if (name.isEmpty())
        {
            error = QStringLiteral("'name' must not be empty.");
        }
        else if (pieceNameTaken(qApp->getCurrentData(), name, ref.id))
        {
            error = QStringLiteral("A piece named \"%1\" already exists.").arg(name);
        }
        else
        {
            piece.SetName(name);
        }
    }
    const QJsonValue quantity = arguments.value(QStringLiteral("quantity"));
    if (error.isEmpty() && arguments.contains(QStringLiteral("quantity")))
    {
        if (!quantity.isDouble() || quantity.toDouble() != qFloor(quantity.toDouble()) || quantity.toDouble() < 1
            || quantity.toDouble() > 999)
        {
            error = QStringLiteral("'quantity' must be a whole number from 1 to 999: how many pieces to cut.");
        }
        else
        {
            piece.GetPatternPieceData().SetQuantity(static_cast<int>(quantity.toDouble()));
        }
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("letter")))
    {
        piece.GetPatternPieceData().SetLetter(arguments.value(QStringLiteral("letter")).toString());
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("annotation")))
    {
        piece.GetPatternPieceData().SetAnnotation(arguments.value(QStringLiteral("annotation")).toString());
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("on_fold")))
    {
        piece.GetPatternPieceData().SetOnFold(arguments.value(QStringLiteral("on_fold")).toBool(false));
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("in_layout")))
    {
        piece.setInLayout(arguments.value(QStringLiteral("in_layout")).toBool(true));
    }
    if (error.isEmpty() && (arguments.contains(QStringLiteral("seam_allowance"))
                            || arguments.contains(QStringLiteral("seam_allowance_width"))))
    {
        const bool seam_allowance = arguments.contains(QStringLiteral("seam_allowance"))
                                        ? arguments.value(QStringLiteral("seam_allowance")).toBool(false)
                                        : piece.hasSeamAllowance();
        QString width = formulaArg(arguments, "seam_allowance_width");
        double value = piece.GetSAWidth();
        if (width.isEmpty())
        {
            width = piece.getSeamAllowanceWidthFormula();
        }
        else if (formulaValue(*ref.data->DataVariables(), QStringLiteral("seam_allowance_width"), width, value,
                              error) && value < 0)
        {
            error = QStringLiteral("'seam_allowance_width' must not be negative.");
        }
        if (error.isEmpty())
        {
            piece.SetSeamAllowance(seam_allowance);
            piece.setSeamAllowanceWidthFormula(width, value);
        }
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addPiece(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    QString error = context.error;
    const QString name = stringArg(arguments, "name");
    const QJsonArray entries = arguments.value(QStringLiteral("nodes")).toArray();
    QVector<VPieceNode> nodes;
    QString width;
    double width_value = 0;
    VPiece piece;
    if (error.isEmpty() && name.isEmpty())
    {
        error = QStringLiteral("'name' is required (e.g. \"Front\").");
    }
    else if (error.isEmpty() && pieceNameTaken(context.data, name, NULL_ID))
    {
        error = QStringLiteral("A piece named \"%1\" already exists.").arg(name);
    }
    else if (error.isEmpty() && (!arguments.value(QStringLiteral("nodes")).isArray() || entries.size() < 3))
    {
        error = QStringLiteral("'nodes' must be an array with at least 3 entries: the ids of the points (and "
                               "curves/arcs between them) along the outline, in order, e.g. [1,2,5,3]. Each entry is "
                               "an id or {\"id\":..., \"reverse\":true|false}.");
    }
    if (error.isEmpty())
    {
        readOutline(context, entries, QStringLiteral("outline"), nodes, error);
    }
    if (error.isEmpty())
    {
        orientCurves(context, entries, true, nodes);
        width = seamAllowanceWidth(context, arguments, width_value, error);
    }
    if (error.isEmpty())
    {
        piece.GetPath().setNodes(nodes);
        piece.SetName(name);
        piece.SetSeamAllowance(arguments.value(QStringLiteral("seam_allowance")).toBool(false));
        piece.setColor(ColorBlack);
        piece.setFill(FillNone);
        piece.setInLayout(true);
        piece.setSeamAllowanceWidthFormula(width, width_value);
        // The outline must enclose an area; reject collinear or degenerate input before anything is created.
        const QVector<QPointF> outline = piece.mainPathPoints(context.data);
        if (outline.size() < 3 || polygonArea(outline) < 1e-6)
        {
            error = QStringLiteral("The outline does not enclose an area (points on one line or in the wrong order? "
                                   "Check the node order with list_objects).");
        }
    }
    const quint32 new_id = error.isEmpty() ? createPiece(context, piece, width, error) : NULL_ID;

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        const QJsonObject details = pieceJson(context.data, new_id, context.data->GetPiece(new_id));
        result = McpToolResult::ok(
            QStringLiteral("Added piece \"%1\" (id %2): area %3 %4^2, perimeter %5 %4. Undo removes it.")
                .arg(name).arg(new_id).arg(details.value(QStringLiteral("area")).toDouble())
                .arg(UnitsToStr(qApp->patternUnit())).arg(details.value(QStringLiteral("perimeter")).toDouble()),
            details);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::listPieces(const QJsonObject &arguments)
{
    Q_UNUSED(arguments)
    McpToolResult result;
    VContainer *data = qApp->getCurrentData();
    if (data == nullptr)
    {
        result = McpToolResult::error(QStringLiteral("No pattern is open in Seamly2D."));
    }
    else
    {
        QJsonArray list;
        const QHash<quint32, VPiece> *pieces = data->DataPieces();
        QList<quint32> ids = pieces->keys();
        std::sort(ids.begin(), ids.end());
        for (const quint32 id : ids)
        {
            list.append(pieceJson(data, id, pieces->value(id)));
        }
        result = McpToolResult::ok(QStringLiteral("%1 piece(s) (unit: %2).")
                                       .arg(list.size()).arg(UnitsToStr(qApp->patternUnit())),
                                   QJsonObject{{QStringLiteral("unit"), UnitsToStr(qApp->patternUnit())},
                                               {QStringLiteral("pieces"), list}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::updatePiece(const QJsonObject &arguments)
{
    McpToolResult result;
    static const QStringList known{QStringLiteral("name"), QStringLiteral("quantity"), QStringLiteral("letter"),
                                   QStringLiteral("annotation"), QStringLiteral("on_fold"),
                                   QStringLiteral("in_layout"), QStringLiteral("seam_allowance"),
                                   QStringLiteral("seam_allowance_width")};
    const PieceRef ref = findPiece(arguments);
    QString error = ref.error;
    for (auto it = arguments.constBegin(); it != arguments.constEnd() && error.isEmpty(); ++it)
    {
        if (it.key() != QLatin1String("piece_id") && !known.contains(it.key()))
        {
            error = QStringLiteral("'%1' cannot be changed here. Changeable: %2.")
                        .arg(it.key(), known.join(QStringLiteral(", ")));
        }
    }
    if (error.isEmpty() && arguments.size() < 2)
    {
        error = QStringLiteral("Nothing to change: give at least one of: %1.").arg(known.join(QStringLiteral(", ")));
    }
    VPiece piece = ref.piece;
    if (error.isEmpty())
    {
        applyPieceProperties(ref, arguments, piece, error);
    }
    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        result = applyPieceChange(ref, piece, QObject::tr("MCP: change piece %1").arg(ref.piece.GetName()),
                                  QStringLiteral("Changed piece \"%1\". Undo restores the old values.")
                                      .arg(piece.GetName()));
    }
    return result;
}

namespace
{
const QStringList arrow_types{QStringLiteral("both"), QStringLiteral("top"), QStringLiteral("bottom")};

//---------------------------------------------------------------------------------------------------------------------
/// Arguments of a `set_grainline` call that shows the grainline, checked by `parseGrainlineRequest`.
struct GrainlineRequest
{
    QString angle;
    QString length;
    QString arrow_length;
    QString arrows;
    double  length_value = 0;
    QString error;
};

//---------------------------------------------------------------------------------------------------------------------
/// Reads angle, length and arrows of a grainline; what is missing gets a default: vertical, 60 % of the piece height,
/// an arrow of 5 mm at both ends.
GrainlineRequest parseGrainlineRequest(const PieceRef &ref, const QJsonObject &arguments)
{
    GrainlineRequest request;
    const QRectF box = QPolygonF(ref.piece.mainPathPoints(ref.data)).boundingRect();
    request.angle = formulaArg(arguments, "angle");
    request.length = formulaArg(arguments, "length");
    request.arrow_length = formulaArg(arguments, "arrow_length");
    request.arrows = stringArg(arguments, "arrows").isEmpty() ? QStringLiteral("both")
                                                              : stringArg(arguments, "arrows").toLower();
    if (request.angle.isEmpty())
    {
        request.angle = QStringLiteral("90");
    }
    if (request.length.isEmpty())
    {
        request.length = QString::number(qRound(qApp->fromPixel(box.height()) * 0.6 * 10) / 10.0);
    }
    if (request.arrow_length.isEmpty())
    {
        request.arrow_length = QString::number(UnitConvertor(5.0, Unit::Mm, qApp->patternUnit()));
    }

    double ignored = 0;
    const QHash<QString, QSharedPointer<VInternalVariable>> variables = *ref.data->DataVariables();
    if (!arrow_types.contains(request.arrows))
    {
        request.error = QStringLiteral("'arrows' must be one of: %1.").arg(arrow_types.join(QStringLiteral(", ")));
    }
    else if (formulaValue(variables, QStringLiteral("angle"), request.angle, ignored, request.error)
             && formulaValue(variables, QStringLiteral("length"), request.length, request.length_value, request.error)
             && request.length_value <= 0)
    {
        request.error = QStringLiteral("'length' must be greater than 0.");
    }
    if (request.error.isEmpty())
    {
        formulaValue(variables, QStringLiteral("arrow_length"), request.arrow_length, ignored, request.error);
    }
    return request;
}

//---------------------------------------------------------------------------------------------------------------------
/// The pen style named by an `add_internal_path` call; `ok` is false for an unknown name.
Qt::PenStyle penStyleNamed(const QString &name, bool &ok)
{
    static const QMap<QString, Qt::PenStyle> styles{{QStringLiteral("solid"), Qt::SolidLine},
                                                    {QStringLiteral("dash"), Qt::DashLine},
                                                    {QStringLiteral("dot"), Qt::DotLine},
                                                    {QStringLiteral("dash_dot"), Qt::DashDotLine}};
    ok = styles.contains(name);
    return styles.value(name, Qt::DashLine);
}

//---------------------------------------------------------------------------------------------------------------------
/// Creates the internal path like the Internal path tool dialog does. Returns true, or sets `error`.
bool createInternalPath(const PatternContext &context, const PieceRef &ref, VPiecePath path, QString &error)
{
    bool created = false;
    VMainGraphicsScene *scene = pieceScene();
    if (scene == nullptr)
    {
        error = QStringLiteral("The Seamly2D main window is not available.");
    }
    else
    {
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: add internal path to %1").arg(ref.piece.GetName()));   // ended by the tool
        try
        {
            path.setNodes(ToolAccess::PrepareNodes(path, scene, context.doc, context.data));
            created = InternalPathTool::Create(NULL_ID, path, ref.id, scene, context.doc, context.data,
                                               Document::FullParse, Source::FromGui) != nullptr;
            if (!created)
            {
                stack->endMacro();
                error = QStringLiteral("The internal path could not be added.");
            }
        }
        catch (const VException &exception)
        {
            stack->endMacro();
            error = QStringLiteral("Could not add the internal path: %1").arg(exception.ErrorMessage());
        }
    }
    return created;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::setGrainline(const QJsonObject &arguments)
{
    McpToolResult result;
    const PieceRef ref = findPiece(arguments);
    VPiece piece = ref.piece;
    if (!ref.error.isEmpty())
    {
        result = McpToolResult::error(ref.error);
    }
    else if (arguments.contains(QStringLiteral("visible")) && !arguments.value(QStringLiteral("visible")).toBool(true))
    {
        piece.GetGrainlineGeometry().SetVisible(false);
        result = applyPieceChange(ref, piece, QObject::tr("MCP: hide grainline of %1").arg(piece.GetName()),
                                  QStringLiteral("Hid the grainline of piece \"%1\".").arg(piece.GetName()));
    }
    else
    {
        const GrainlineRequest request = parseGrainlineRequest(ref, arguments);
        if (!request.error.isEmpty())
        {
            result = McpToolResult::error(request.error);
        }
        else
        {
            VGrainlineData &grainline = piece.GetGrainlineGeometry();
            const QRectF box = QPolygonF(piece.mainPathPoints(ref.data)).boundingRect();
            grainline.SetVisible(true);
            grainline.setRotation(request.angle);
            grainline.setLength(request.length);
            grainline.setArrowLength(request.arrow_length);
            grainline.setArrowType(static_cast<ArrowType>(arrow_types.indexOf(request.arrows)));
            // A grainline without anchor points sits at a position; put it in the middle of the piece, like the piece
            // dialog.
            grainline.setCenterAnchorPoint(NULL_ID);
            grainline.setTopAnchorPoint(NULL_ID);
            grainline.setBottomAnchorPoint(NULL_ID);
            grainline.SetPos(QPointF(box.center().x(), box.center().y() + qApp->toPixel(request.length_value) / 2.0));
            result = applyPieceChange(ref, piece, QObject::tr("MCP: set grainline of %1").arg(piece.GetName()),
                                      QStringLiteral("Set the grainline of piece \"%1\" (angle %2, length %3). Undo "
                                                     "removes it.").arg(piece.GetName(), request.angle,
                                                                        request.length));
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addAnchorPoint(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    const PieceRef ref = context.isValid() ? findPiece(arguments) : PieceRef();
    QString error = context.isValid() ? ref.error : context.error;
    quint32 point_id = NULL_ID;
    QString point_name;
    if (error.isEmpty() && pointArg(context, arguments, "point_id", point_id, error))
    {
        point_name = context.data->GetGObject(point_id)->name();
        for (const quint32 anchor : ref.piece.getAnchors())
        {
            try
            {
                if (context.data->GetGObject(anchor)->name() == point_name)
                {
                    error = QStringLiteral("Point %1 is already an anchor point of piece \"%2\".")
                                .arg(point_name, ref.piece.GetName());
                }
            }
            catch (const VException &)
            {
                // An anchor point that cannot be resolved cannot be the same point.
            }
        }
    }

    AnchorPointTool *created = nullptr;
    if (error.isEmpty())
    {
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: add anchor point %1").arg(point_name));
        try
        {
            created = AnchorPointTool::Create(0, point_id, ref.id, context.doc, context.data, Document::FullParse,
                                              Source::FromGui);
        }
        catch (const VException &exception)
        {
            error = QStringLiteral("Could not add the anchor point: %1").arg(exception.ErrorMessage());
        }
        stack->endMacro();
        if (error.isEmpty() && created == nullptr)
        {
            error = QStringLiteral("The anchor point could not be added.");
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        context.doc->LiteParseTree(Document::LiteParse);   // the anchor point tool does not refresh the piece itself
        const int count = context.data->GetPiece(ref.id).getAnchors().size();
        result = McpToolResult::ok(QStringLiteral("Added anchor point %1 to piece \"%2\" (now %3 anchor point(s)). "
                                                  "Undo removes it.").arg(point_name, ref.piece.GetName()).arg(count),
                                   QJsonObject{{QStringLiteral("piece_id"), static_cast<qint64>(ref.id)},
                                               {QStringLiteral("point"), point_name},
                                               {QStringLiteral("anchorPoints"), count}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addInternalPath(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    const PieceRef ref = context.isValid() ? findPiece(arguments) : PieceRef();
    QString error = context.isValid() ? ref.error : context.error;
    const QJsonArray entries = arguments.value(QStringLiteral("nodes")).toArray();
    const QString line_type = stringArg(arguments, "line_type").isEmpty() ? QStringLiteral("dash")
                                                                          : stringArg(arguments, "line_type").toLower();
    bool style_known = false;
    const Qt::PenStyle style = penStyleNamed(line_type, style_known);
    QVector<VPieceNode> nodes;
    if (error.isEmpty() && (!arguments.value(QStringLiteral("nodes")).isArray() || entries.size() < 2))
    {
        error = QStringLiteral("'nodes' is required: at least 2 ids of points (and curves between them) in the order "
                               "the path runs.");
    }
    else if (error.isEmpty() && !style_known)
    {
        error = QStringLiteral("'line_type' must be one of: solid, dash, dot, dash_dot.");
    }
    if (error.isEmpty())
    {
        readOutline(context, entries, QStringLiteral("path"), nodes, error);
    }

    VPiecePath path;
    if (error.isEmpty())
    {
        orientCurves(context, entries, false, nodes);
        path.setType(PiecePathType::InternalPath);
        path.setNodes(nodes);
        path.setName(stringArg(arguments, "name").isEmpty() ? QStringLiteral("Internal path")
                                                            : stringArg(arguments, "name"));
        path.setLineType(style);
        path.setLineColor(ColorBlack);
        path.setLineWeight(DefaultLineWeight);
        path.setCutPath(arguments.value(QStringLiteral("cut")).toBool(false));
        createInternalPath(context, ref, path, error);
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        const int count = context.data->GetPiece(ref.id).getInternalPaths().size();
        result = McpToolResult::ok(QStringLiteral("Added internal path \"%1\" to piece \"%2\" (now %3 internal "
                                                  "path(s)). Undo removes it.")
                                       .arg(path.getName(), ref.piece.GetName()).arg(count),
                                   QJsonObject{{QStringLiteral("piece_id"), static_cast<qint64>(ref.id)},
                                               {QStringLiteral("name"), path.getName()},
                                               {QStringLiteral("internalPaths"), count}});
    }
    return result;
}

namespace
{
//---------------------------------------------------------------------------------------------------------------------
/// The index of the outline node of the piece that belongs to the drawing's point `point_id`; -1 if there is none.
int outlineIndexOf(const PieceRef &ref, quint32 point_id)
{
    int index = -1;
    for (int i = 0; i < ref.piece.GetPath().nodeCount() && index < 0; ++i)
    {
        const VPieceNode node = ref.piece.GetPath().at(i);
        if (node.GetTypeTool() == Tool::NodePoint)
        {
            try
            {
                if (ref.data->GeometricObject<VPointF>(node.GetId())->getIdObject() == point_id)
                {
                    index = i;
                }
            }
            catch (const VException &)
            {
                // Not a point of this container.
            }
        }
    }
    return index;
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads `point_id` of a notch or corner tool and finds its node in the outline. Sets `error` when the argument is
/// missing or the point is not on the outline.
int outlineNodeArg(const PieceRef &ref, const QJsonObject &arguments, quint32 &point_id, QString &error)
{
    int index = -1;
    const QJsonValue value = arguments.value(QStringLiteral("point_id"));
    if (!value.isDouble() || value.toDouble() < 1)
    {
        error = QStringLiteral("'point_id' is required: the id of a point of the piece's outline (the id used in "
                               "add_piece).");
    }
    else
    {
        point_id = static_cast<quint32>(value.toDouble());
        index = outlineIndexOf(ref, point_id);
        if (index < 0)
        {
            error = QStringLiteral("Point %1 is not a point of the outline of piece \"%2\".")
                        .arg(point_id).arg(ref.piece.GetName());
        }
    }
    return index;
}

//---------------------------------------------------------------------------------------------------------------------
/// Sets an error when an argument is not one of `known`: a typo must not be silently ignored.
void checkKnownArguments(const QJsonObject &arguments, const QStringList &known, QString &error)
{
    for (auto it = arguments.constBegin(); it != arguments.constEnd() && error.isEmpty(); ++it)
    {
        if (!known.contains(it.key()))
        {
            error = QStringLiteral("Unknown argument '%1'. Known: %2.").arg(it.key(), known.join(QStringLiteral(", ")));
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// The values of a notch while `set_notch` works on it.
struct NotchSettings
{
    NotchType    type = NotchType::Slit;
    NotchSubType sub_type = NotchSubType::Straightforward;
    int          count = 1;
    double       length = 0;
    double       width = 0;
    bool         on_cutline = false;
    bool         on_seamline = true;
};

//---------------------------------------------------------------------------------------------------------------------
/// The notch of the node, or the program's defaults (given in the program's unit) for a point without a notch. A new
/// notch is shown on the seam line, and on the cut line when the piece has a seam allowance: the settings can have
/// both switched off, which would make the notch invisible.
NotchSettings currentNotch(const VPieceNode &node, const VPiece &piece)
{
    NotchSettings notch;
    VSettings *settings = qApp->Seamly2DSettings();
    const Unit settings_unit = StrToUnits(settings->getUnit());
    notch.type = stringToNotchType(settings->getDefaultNotchType());
    notch.length = UnitConvertor(settings->getDefaultNotchLength(), settings_unit, qApp->patternUnit());
    notch.width = UnitConvertor(settings->getDefaultNotchWidth(), settings_unit, qApp->patternUnit());
    notch.on_cutline = piece.hasSeamAllowance();
    if (node.isNotch())
    {
        notch.type = node.getNotchType();
        notch.sub_type = node.getNotchSubType();
        notch.count = node.getNotchCount();
        notch.length = node.getNotchLength();
        notch.width = node.getNotchWidth();
        notch.on_cutline = node.showNotch();
        notch.on_seamline = node.showSeamlineNotch();
    }
    return notch;
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads a positive number argument of `set_notch`; sets `error` when it is not one.
void notchNumber(const QJsonObject &arguments, const char *key, double &value, QString &error)
{
    if (arguments.contains(QLatin1String(key)))
    {
        value = arguments.value(QLatin1String(key)).toDouble(-1);
        if (value <= 0)
        {
            error = QStringLiteral("'%1' must be a number greater than 0.").arg(QLatin1String(key));
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Applies the arguments of `set_notch` to `notch`; sets `error` when one is invalid.
void readNotchArguments(const QJsonObject &arguments, NotchSettings &notch, QString &error)
{
    static const NotchType types[] = {NotchType::Slit,       NotchType::TNotch,  NotchType::VInternal,
                                      NotchType::VExternal,  NotchType::UNotch,  NotchType::Castle,
                                      NotchType::Diamond};
    static const NotchSubType sub_types[] = {NotchSubType::Straightforward, NotchSubType::Bisector,
                                             NotchSubType::Intersection};
    if (arguments.contains(QStringLiteral("type")))
    {
        const int i = notch_types.indexOf(stringArg(arguments, "type").toLower());
        if (i < 0)
        {
            error = QStringLiteral("'type' must be one of: %1.").arg(notch_types.join(QStringLiteral(", ")));
        }
        else
        {
            notch.type = types[i];
        }
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("sub_type")))
    {
        const int i = notch_sub_types.indexOf(stringArg(arguments, "sub_type").toLower());
        if (i < 0)
        {
            error = QStringLiteral("'sub_type' must be one of: %1.").arg(notch_sub_types.join(QStringLiteral(", ")));
        }
        else
        {
            notch.sub_type = sub_types[i];
        }
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("count")))
    {
        const double count = arguments.value(QStringLiteral("count")).toDouble(-1);
        if (count != 1 && count != 2 && count != 3)
        {
            error = QStringLiteral("'count' must be 1, 2 or 3.");
        }
        notch.count = static_cast<int>(count);
    }
    if (error.isEmpty())
    {
        notchNumber(arguments, "length", notch.length, error);
    }
    if (error.isEmpty())
    {
        notchNumber(arguments, "width", notch.width, error);
    }
    notch.on_cutline = arguments.value(QStringLiteral("show_on_cutline")).toBool(notch.on_cutline);
    notch.on_seamline = arguments.value(QStringLiteral("show_on_seamline")).toBool(notch.on_seamline);
}

//---------------------------------------------------------------------------------------------------------------------
/// Applies the seam allowance arguments `corner`, `width_before` and `width_after` of `set_corner` to `node`.
void applyCornerArguments(const PieceRef &ref, const QJsonObject &arguments, VPieceNode &node, QString &error)
{
    const QHash<QString, QSharedPointer<VInternalVariable>> variables = *ref.data->DataVariables();
    if (arguments.contains(QStringLiteral("corner")))
    {
        const int type = corner_types.indexOf(arguments.value(QStringLiteral("corner")).toString().toLower());
        if (type < 0)
        {
            error = QStringLiteral("'corner' must be one of: %1.").arg(corner_types.join(QStringLiteral(", ")));
        }
        else
        {
            node.SetAngleType(static_cast<PieceNodeAngle>(type));
        }
    }
    for (const char *key : {"width_before", "width_after"})
    {
        if (error.isEmpty() && arguments.contains(QLatin1String(key)))
        {
            QString formula = formulaArg(arguments, key);
            double value = 0;
            if (formula == QLatin1String("default"))
            {
                formula = currentSeamAllowance;   // follow the width of the piece
            }
            else if (formulaValue(variables, QLatin1String(key), formula, value, error) && value < 0)
            {
                error = QStringLiteral("'%1' must not be negative.").arg(QLatin1String(key));
            }
            if (QLatin1String(key) == QLatin1String("width_before"))
            {
                node.setBeforeSAFormula(formula);
            }
            else
            {
                node.setAfterSAFormula(formula);
            }
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads the number or formula argument `key` of `set_label`; `value` is its result. Sets `error` when it is invalid.
QString labelFormula(const PieceRef &ref, const QJsonObject &arguments, const char *key, double &value,
                     QString &error)
{
    QString text = formulaArg(arguments, key);
    formulaValue(*ref.data->DataVariables(), QLatin1String(key), text, value, error);
    return text;
}

//---------------------------------------------------------------------------------------------------------------------
/// Applies width, height, angle and font size of `set_label` to `label`; sets `error` when one is invalid.
void applyLabelSize(const PieceRef &ref, const QJsonObject &arguments, VPatternLabelData &label, QString &error)
{
    double value = 0;
    for (const char *key : {"width", "height"})
    {
        if (error.isEmpty() && arguments.contains(QLatin1String(key)))
        {
            labelFormula(ref, arguments, key, value, error);
            if (error.isEmpty() && value <= 0)
            {
                error = QStringLiteral("'%1' must be greater than 0.").arg(QLatin1String(key));
            }
            // The label sizes are stored as plain numbers: a formula is evaluated now.
            if (error.isEmpty() && QLatin1String(key) == QLatin1String("width"))
            {
                label.SetLabelWidth(QString::number(value, 'g', 10));
            }
            else if (error.isEmpty())
            {
                label.SetLabelHeight(QString::number(value, 'g', 10));
            }
        }
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("angle")))
    {
        const QString angle = labelFormula(ref, arguments, "angle", value, error);
        if (error.isEmpty())
        {
            label.SetRotation(angle);
        }
    }
    const QJsonValue size = arguments.value(QStringLiteral("font_size"));
    if (error.isEmpty() && arguments.contains(QStringLiteral("font_size")))
    {
        if (!size.isDouble() || size.toDouble() < 4 || size.toDouble() > 100
            || size.toDouble() != qFloor(size.toDouble()))
        {
            error = QStringLiteral("'font_size' must be a whole number from 4 to 100 (points).");
        }
        else
        {
            label.SetFontSize(static_cast<int>(size.toDouble()));
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Moves the label to the position given by x and y: its center, measured from the top left corner of the piece (y
/// grows downwards).
void applyLabelPosition(const PieceRef &ref, const QJsonObject &arguments, const QRectF &box, VPatternLabelData &label,
                        QString &error)
{
    QPointF pos = label.GetPos().isNull() ? box.center() : label.GetPos();
    double value = 0;
    for (const char *key : {"x", "y"})
    {
        if (error.isEmpty() && arguments.contains(QLatin1String(key)))
        {
            labelFormula(ref, arguments, key, value, error);
            if (QLatin1String(key) == QLatin1String("x"))
            {
                pos.rx() = box.left() + qApp->toPixel(value);
            }
            else
            {
                pos.ry() = box.top() + qApp->toPixel(value);
            }
        }
    }
    if (error.isEmpty())
    {
        label.setCenterAnchorPoint(NULL_ID);
        label.setTopLeftAnchorPoint(NULL_ID);
        label.setBottomRightAnchorPoint(NULL_ID);
        label.SetPos(pos);
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// A label without size or position cannot be seen: gives it the size of a small tag in the middle of the piece, like
/// a label that was just switched on in the piece dialog.
void giveVisibleLabelASize(const QRectF &box, VPatternLabelData &label)
{
    bool width_ok = false;
    bool height_ok = false;
    label.GetLabelWidth().toDouble(&width_ok);
    label.GetLabelHeight().toDouble(&height_ok);
    if (!width_ok || label.GetLabelWidth().toDouble() <= 0)
    {
        label.SetLabelWidth(QString::number(UnitConvertor(60.0, Unit::Mm, qApp->patternUnit())));
    }
    if (!height_ok || label.GetLabelHeight().toDouble() <= 0)
    {
        label.SetLabelHeight(QString::number(UnitConvertor(30.0, Unit::Mm, qApp->patternUnit())));
    }
    if (label.GetPos().isNull())
    {
        label.setCenterAnchorPoint(NULL_ID);
        label.setTopLeftAnchorPoint(NULL_ID);
        label.setBottomRightAnchorPoint(NULL_ID);
        label.SetPos(box.center());
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::setNotch(const QJsonObject &arguments)
{
    McpToolResult result;
    const PieceRef ref = findPiece(arguments);
    QString error = ref.error;
    quint32 point_id = NULL_ID;
    const int index = error.isEmpty() ? outlineNodeArg(ref, arguments, point_id, error) : -1;
    VPiece piece = ref.piece;
    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else if (arguments.contains(QStringLiteral("notch")) && !arguments.value(QStringLiteral("notch")).toBool(true))
    {
        VPieceNode node = piece.GetPath().at(index);
        node.setNotch(false);
        node.setShowNotch(true);
        node.setShowSeamlineNotch(true);
        piece.GetPath()[index] = node;
        result = applyPieceChange(ref, piece, QObject::tr("MCP: remove notch from %1").arg(piece.GetName()),
                                  QStringLiteral("Removed the notch at point %1 of piece \"%2\".")
                                      .arg(point_id).arg(piece.GetName()));
    }
    else
    {
        VPieceNode node = piece.GetPath().at(index);
        NotchSettings notch = currentNotch(node, piece);
        readNotchArguments(arguments, notch, error);
        if (!error.isEmpty())
        {
            result = McpToolResult::error(error);
        }
        else
        {
            node.setNotch(true);
            node.setNotchType(notch.type);
            node.setNotchSubType(notch.sub_type);
            node.setNotchCount(notch.count);
            node.setNotchLength(notch.length);
            node.setNotchWidth(notch.width);
            node.setShowNotch(notch.on_cutline);
            node.setShowSeamlineNotch(notch.on_seamline);
            piece.GetPath()[index] = node;
            result = applyPieceChange(ref, piece, QObject::tr("MCP: set notch of %1").arg(piece.GetName()),
                                      QStringLiteral("Set a notch at point %1 of piece \"%2\". Undo restores the "
                                                     "old state.").arg(point_id).arg(piece.GetName()));
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::setCorner(const QJsonObject &arguments)
{
    McpToolResult result;
    const PieceRef ref = findPiece(arguments);
    QString error = ref.error;
    quint32 point_id = NULL_ID;
    VPiece piece = ref.piece;
    if (error.isEmpty() && !piece.hasSeamAllowance())
    {
        error = QStringLiteral("Piece \"%1\" has no seam allowance (switch it on with update_piece first).")
                    .arg(piece.GetName());
    }
    const int index = error.isEmpty() ? outlineNodeArg(ref, arguments, point_id, error) : -1;
    if (error.isEmpty())
    {
        checkKnownArguments(arguments, {QStringLiteral("piece_id"), QStringLiteral("point_id"),
                                        QStringLiteral("corner"), QStringLiteral("width_before"),
                                        QStringLiteral("width_after")}, error);
    }
    if (error.isEmpty() && arguments.size() < 3)
    {
        error = QStringLiteral("Nothing to change: give 'corner' (%1), 'width_before' and/or 'width_after'.")
                    .arg(corner_types.join(QStringLiteral(", ")));
    }
    VPieceNode node;
    if (error.isEmpty())
    {
        node = piece.GetPath().at(index);
        applyCornerArguments(ref, arguments, node, error);
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        piece.GetPath()[index] = node;
        result = applyPieceChange(ref, piece, QObject::tr("MCP: change seam allowance corner of %1")
                                                  .arg(piece.GetName()),
                                  QStringLiteral("Changed the seam allowance at point %1 of piece \"%2\".")
                                      .arg(point_id).arg(piece.GetName()));
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::setLabel(const QJsonObject &arguments)
{
    McpToolResult result;
    const PieceRef ref = findPiece(arguments);
    QString error = ref.error;
    const QString which = stringArg(arguments, "label").isEmpty() ? QStringLiteral("piece")
                                                                  : stringArg(arguments, "label").toLower();
    if (error.isEmpty() && which != QLatin1String("piece") && which != QLatin1String("pattern"))
    {
        error = QStringLiteral("'label' must be \"piece\" (name, letter, quantity) or \"pattern\" (information "
                               "about the pattern).");
    }
    if (error.isEmpty())
    {
        checkKnownArguments(arguments, {QStringLiteral("piece_id"), QStringLiteral("label"),
                                        QStringLiteral("visible"), QStringLiteral("width"), QStringLiteral("height"),
                                        QStringLiteral("font_size"), QStringLiteral("angle"), QStringLiteral("x"),
                                        QStringLiteral("y")}, error);
    }

    VPiece piece = ref.piece;
    VPatternLabelData &label = which == QLatin1String("piece")
                                   ? static_cast<VPatternLabelData &>(piece.GetPatternPieceData())
                                   : piece.GetPatternInfo();
    QRectF box;
    if (error.isEmpty())
    {
        box = QPolygonF(piece.mainPathPoints(ref.data)).boundingRect();
        applyLabelSize(ref, arguments, label, error);
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("visible")))
    {
        label.SetVisible(arguments.value(QStringLiteral("visible")).toBool(true));
    }
    if (error.isEmpty() && (arguments.contains(QStringLiteral("x")) || arguments.contains(QStringLiteral("y"))))
    {
        applyLabelPosition(ref, arguments, box, label, error);
    }
    if (error.isEmpty() && label.IsVisible())
    {
        giveVisibleLabelASize(box, label);
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        result = applyPieceChange(ref, piece, QObject::tr("MCP: change %1 label of %2").arg(which, piece.GetName()),
                                  QStringLiteral("Changed the %1 label of piece \"%2\" (%3).")
                                      .arg(which, piece.GetName(),
                                           label.IsVisible() ? QStringLiteral("visible") : QStringLiteral("hidden")));
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::deletePiece(const QJsonObject &arguments)
{
    McpToolResult result;
    VContainer *data = qApp->getCurrentData();
    const QJsonValue id_value = arguments.value(QStringLiteral("id"));
    PatternPieceTool *tool = nullptr;
    quint32 id = NULL_ID;
    QString error;
    if (data == nullptr)
    {
        error = QStringLiteral("No pattern is open in Seamly2D.");
    }
    else if (!id_value.isDouble() || id_value.toDouble() < 1 || id_value.toDouble() != qFloor(id_value.toDouble()))
    {
        error = QStringLiteral("'id' is required: the id of the piece (see list_pieces).");
    }
    else if (!data->DataPieces()->contains(id = static_cast<quint32>(id_value.toDouble())))
    {
        error = QStringLiteral("There is no piece with id %1 (see list_pieces).").arg(id);
    }
    else if ((tool = qobject_cast<PatternPieceTool *>(VAbstractPattern::getTool(id))) == nullptr)
    {
        error = QStringLiteral("The piece %1 cannot be deleted with this tool.").arg(id);
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        const QString name = data->GetPiece(id).GetName();
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: delete piece %1").arg(name));
        tool->Remove(false);   // no confirmation; throws internally and is handled inside Remove()
        // Remove(false) only schedules the re-parse when it asks for confirmation; without it the piece would stay in
        // the program's data until the next full parse. Trigger it like the confirmed path does.
        VAbstractPattern *doc = qApp->getCurrentDocument();
        emit doc->NeedFullParsing();
        stack->endMacro();
        // The same applies to Undo/Redo of that command: connect its re-parse request, which the tool left
        // unconnected.
        if (stack->index() > 0)
        {
            const QUndoCommand *macro = stack->command(stack->index() - 1);
            for (int i = 0; macro != nullptr && i < macro->childCount(); ++i)
            {
                DeletePiece *deleted = const_cast<DeletePiece *>(dynamic_cast<const DeletePiece *>(macro->child(i)));
                if (deleted != nullptr)
                {
                    QObject::connect(deleted, &DeletePiece::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
                }
            }
        }
        result = McpToolResult::ok(QStringLiteral("Deleted piece \"%1\". Undo restores it.").arg(name),
                                   QJsonObject{{QStringLiteral("id"), static_cast<qint64>(id)}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::undoRedo(const QJsonObject &arguments, bool undo)
{
    McpToolResult result;
    const QJsonValue steps_value = arguments.value(QStringLiteral("steps"));
    const int steps = steps_value.isDouble() ? static_cast<int>(steps_value.toDouble()) : 1;
    if (steps < 1 || steps > steps_max)
    {
        result = McpToolResult::error(QStringLiteral("'steps' must be from 1 to %1.").arg(steps_max));
    }
    else
    {
        QUndoStack *stack = qApp->getUndoStack();
        QJsonArray done;
        bool can_continue = true;
        for (int i = 0; i < steps && can_continue; ++i)
        {
            can_continue = undo ? stack->canUndo() : stack->canRedo();
            if (can_continue)
            {
                done.append(undo ? stack->undoText() : stack->redoText());
                undo ? stack->undo() : stack->redo();
            }
        }
        if (done.isEmpty())
        {
            result = McpToolResult::error(undo ? QStringLiteral("There is nothing to undo.")
                                               : QStringLiteral("There is nothing to redo."));
        }
        else
        {
            result = McpToolResult::ok(QStringLiteral("%1 %2 step(s).")
                                           .arg(undo ? QStringLiteral("Undid") : QStringLiteral("Redid"))
                                           .arg(done.size()),
                                       QJsonObject{{QStringLiteral("steps"), done}});
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
void PatternEditor::registerTools(McpToolRegistry &registry)
{
    registry.registerTool(readOnlyTool(
        QStringLiteral("get_pattern_info"),
        QStringLiteral("Returns the state of the pattern open in Seamly2D: unit, file path, whether it has unsaved "
                       "changes, the draft blocks (and which one is active), the measurement file and how many "
                       "geometric objects exist. Call this first."),
        emptySchema(), [](const QJsonObject &arguments) { return PatternEditor::getPatternInfo(arguments); }));

    const QJsonObject list_properties{
        {QStringLiteral("element"), stringProperty(QStringLiteral("Only this kind of element, e.g. \"point\" or "
                                                                  "\"line\"."))},
        {QStringLiteral("type"), stringProperty(QStringLiteral("Only this type, e.g. \"endLine\" or "
                                                               "\"alongLine\"."))},
        {QStringLiteral("name_contains"), stringProperty(QStringLiteral("Only objects whose name contains this text "
                                                                        "(case-insensitive)."))},
        {QStringLiteral("ids"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                            {QStringLiteral("items"),
                                             QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}},
                                            {QStringLiteral("description"), QStringLiteral("Only these ids.")}}}};
    registry.registerTool(readOnlyTool(
        QStringLiteral("list_objects"),
        QStringLiteral("Lists the objects (points, lines, ...) of the active draft block in construction order. Each "
                       "entry has its element type, its stored definition (formulas, referenced ids) and, for "
                       "points, id, name and position (x, y in the pattern unit, y grows downwards). Use the ids as "
                       "references when drawing. Use the optional filters (they combine) to list only what you "
                       "need."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), list_properties}},
        [](const QJsonObject &arguments) { return PatternEditor::listObjects(arguments); }));

    registry.registerTool(readOnlyTool(
        QStringLiteral("list_variables"),
        QStringLiteral("Lists the custom variables (increments) with name, formula, value and description, and the "
                       "measurements of the loaded measurement file with their values (pattern unit). In formulas a "
                       "variable is written as its 'reference' (#name) and a measurement by its name."),
        emptySchema(), [](const QJsonObject &arguments) { return PatternEditor::listVariables(arguments); }));

    const QJsonObject crossing_property{
        {QStringLiteral("type"), QStringLiteral("string")},
        {QStringLiteral("enum"), QJsonArray{QStringLiteral("first"), QStringLiteral("second")}},
        {QStringLiteral("description"),
         QStringLiteral("Circle, arc and tangent types: which of the two solutions (default first).")}};
    QJsonObject point_properties;
    point_properties.insert(
        QStringLiteral("type"),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                    {QStringLiteral("enum"), QJsonArray::fromStringList(
                         QStringList{VToolEndLine::ToolType, VToolAlongLine::ToolType}
                         + otherPointParsers().keys())},
                    {QStringLiteral("description"), QStringLiteral("Kind of point to add.")}});
    point_properties.insert(QStringLiteral("base_point_id"),
                            idProperty(QStringLiteral("endLine, alongLine, normal, height, lineIntersectAxis, "
                                                      "curveIntersectAxis: id of the point to start from.")));
    point_properties.insert(QStringLiteral("second_point_id"),
                            idProperty(QStringLiteral("alongLine, normal: id of the point that gives the line "
                                                      "direction. lineIntersectAxis: second line point.")));
    point_properties.insert(QStringLiteral("first_point_id"),
                            idProperty(QStringLiteral("bisector: first angle point. lineIntersectAxis: first line "
                                                      "point. triangle: first point.")));
    point_properties.insert(QStringLiteral("vertex_point_id"), idProperty(QStringLiteral("bisector: angle vertex.")));
    point_properties.insert(QStringLiteral("third_point_id"),
                            idProperty(QStringLiteral("bisector: third angle point.")));
    for (const char *key : {"line1_point1_id", "line1_point2_id", "line2_point1_id", "line2_point2_id",
                            "line_point1_id", "line_point2_id", "shoulder_point_id", "axis_point1_id",
                            "axis_point2_id", "x_from_point_id", "y_from_point_id", "curve_id", "center1_point_id",
                            "center2_point_id", "center_point_id", "tangent_point_id", "first_arc_id",
                            "second_arc_id", "arc_id", "first_curve_id", "second_curve_id"})
    {
        point_properties.insert(QLatin1String(key),
                                idProperty(QStringLiteral("Used by some of the types above (see the description of "
                                                          "the tool).")));
    }
    point_properties.insert(QStringLiteral("from"),
                            QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                        {QStringLiteral("enum"), QJsonArray{QStringLiteral("start"),
                                                                            QStringLiteral("end")}},
                                        {QStringLiteral("description"),
                                         QStringLiteral("cutCurve: count the length from the start (default) or "
                                                        "the end.")}});
    for (const char *key : {"radius", "radius1", "radius2"})
    {
        point_properties.insert(QLatin1String(key),
                                stringProperty(QStringLiteral("Radius of the circle (circle types), number or "
                                                              "formula, greater than 0.")));
    }
    point_properties.insert(QStringLiteral("crossing"), crossing_property);
    point_properties.insert(QStringLiteral("vertical"),
                            QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                        {QStringLiteral("enum"), QJsonArray{QStringLiteral("highest"),
                                                                            QStringLiteral("lowest")}}});
    point_properties.insert(QStringLiteral("horizontal"),
                            QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                        {QStringLiteral("enum"), QJsonArray{QStringLiteral("leftmost"),
                                                                            QStringLiteral("rightmost")}}});
    point_properties.insert(QStringLiteral("length"),
                            stringProperty(QStringLiteral("endLine, alongLine, normal, bisector, cutCurve, "
                                                          "shoulder: number or formula in the pattern unit, e.g. "
                                                          "\"10\".")));
    point_properties.insert(QStringLiteral("angle"),
                            stringProperty(QStringLiteral("endLine (required), normal (optional), lineIntersectAxis "
                                                          "and curveIntersectAxis (required): number or formula in "
                                                          "degrees (0 = right, 90 = up, 180 = left, 270 = down on "
                                                          "the screen).")));
    point_properties.insert(QStringLiteral("name"),
                            stringProperty(QStringLiteral("Optional point name; generated when omitted.")));
    registry.registerTool(editingTool(
        QStringLiteral("add_point"),
        QStringLiteral("Adds one point to the active draft block; it is one undo step. Lengths are in the pattern "
                       "unit and may be formulas using measurements and variables. Angles are in degrees. Types:\n"
                       "- endLine: point at 'length' and 'angle' from 'base_point_id'.\n"
                       "- alongLine: point on the line from 'base_point_id' towards 'second_point_id' at distance "
                       "'length' from the base point ('CurrentLength' = the whole line length may be used in the "
                       "formula).\n"
                       "- normal: point at 'length' from 'base_point_id' on the perpendicular to the line "
                       "'base_point_id' -> 'second_point_id'. A positive length goes to the left of the direction "
                       "base -> second as seen on the screen (up for a line pointing right), a negative length to "
                       "the right; optional 'angle' turns that direction further (default 0).\n"
                       "- bisector: point at 'length' from 'vertex_point_id' on the bisector of the angle "
                       "'first_point_id' - 'vertex_point_id' - 'third_point_id'.\n"
                       "- lineIntersect: crossing point of the line 'line1_point1_id'-'line1_point2_id' with the "
                       "line 'line2_point1_id'-'line2_point2_id' (no length; the lines must not be parallel).\n"
                       "- height: foot of the perpendicular from 'base_point_id' onto the line "
                       "'line_point1_id'-'line_point2_id' (the line is extended if needed).\n"
                       "- lineIntersectAxis: where the line 'first_point_id'-'second_point_id' is crossed by an "
                       "axis through 'base_point_id' at 'angle' degrees (0 = horizontal to the right).\n"
                       "- curveIntersectAxis: where the curve or arc 'curve_id' is crossed by an axis through "
                       "'base_point_id' at 'angle' degrees.\n"
                       "- cutCurve: the point at 'length' along the spline, path or arc 'curve_id', counted from its "
                       "start ('from' \"start\", default) or its end (\"end\"); 0 < length < curve length.\n"
                       "- shoulder: on the line 'line_point1_id' -> 'line_point2_id', beyond line_point2, the point "
                       "whose distance to 'shoulder_point_id' is 'length' (the classic shoulder point).\n"
                       "- triangle: a point X on the axis 'axis_point1_id' -> 'axis_point2_id' from which the two "
                       "points 'first_point_id' and 'second_point_id' are seen at a right angle (90 degrees at X). "
                       "The axis must cross the segment between the two points; X is found by walking from that "
                       "crossing in the direction axis_point1 -> axis_point2, so swapping the axis points gives the "
                       "mirror solution on the other side.\n"
                       "- intersectXY: the point with the x of 'x_from_point_id' and the y of 'y_from_point_id'.\n"
                       "- intersectCircles: where the circle around 'center1_point_id' with 'radius1' meets the "
                       "circle around 'center2_point_id' with 'radius2'; 'crossing' \"first\" (default) or "
                       "\"second\" chooses one of the two intersections.\n"
                       "- intersectCircleLine: where the circle around 'center_point_id' with 'radius' meets the "
                       "line 'line_point1_id'-'line_point2_id' (the one on the segment if only one is).\n"
                       "- tangentToCircle: the point where the tangent from 'tangent_point_id' touches the circle "
                       "around 'center_point_id' with 'radius'; 'crossing' picks one of the two tangents.\n"
                       "- intersectArcs: where the two arcs 'first_arc_id' and 'second_arc_id' meet; 'crossing' "
                       "picks one of two intersections.\n"
                       "- tangentToArc: the point where the tangent from 'tangent_point_id' touches the arc "
                       "'arc_id'; 'crossing' picks one of the two tangents.\n"
                       "- intersectCurves: where the curves or arcs 'first_curve_id' and 'second_curve_id' cross; "
                       "if they cross more than once 'vertical' (highest, lowest) and 'horizontal' (leftmost, "
                       "rightmost) choose which crossing.\n"
                       "Call list_objects first to get the ids. Errors (unknown id, bad formula) leave the pattern "
                       "unchanged. Points are not connected by lines unless the tool draws one to its base point; "
                       "use add_line for further edges."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), point_properties},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("type")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addPoint(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("add_line"),
        QStringLiteral("Draws a straight line between two existing points of the active draft block; it is one undo "
                       "step. endLine and alongLine points already draw a line to their base point; a second line "
                       "between the same two points is refused."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("first_point_id"), idProperty(QStringLiteral("Id of a point."))},
                                 {QStringLiteral("second_point_id"), idProperty(QStringLiteral("Id of another "
                                                                                                "point."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("first_point_id"),
                                                            QStringLiteral("second_point_id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addLine(arguments); }));

    QJsonObject curve_properties;
    curve_properties.insert(QStringLiteral("type"),
                            QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                        {QStringLiteral("enum"), QJsonArray{QStringLiteral("spline"),
                                                                            VToolCubicBezier::ToolType,
                                                                            QStringLiteral("path")}},
                                        {QStringLiteral("description"), QStringLiteral("Kind of curve.")}});
    curve_properties.insert(QStringLiteral("start_point_id"), idProperty(QStringLiteral("Id of the start point.")));
    curve_properties.insert(QStringLiteral("end_point_id"), idProperty(QStringLiteral("Id of the end point.")));
    curve_properties.insert(QStringLiteral("control1_point_id"),
                            idProperty(QStringLiteral("cubicBezier: id of the first control point.")));
    curve_properties.insert(QStringLiteral("control2_point_id"),
                            idProperty(QStringLiteral("cubicBezier: id of the second control point.")));
    curve_properties.insert(
        QStringLiteral("points"),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                    {QStringLiteral("minItems"), 3},
                    {QStringLiteral("items"),
                     QJsonObject{{QStringLiteral("oneOf"),
                                  QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}},
                                             QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}}}}}},
                    {QStringLiteral("description"),
                     QStringLiteral("path: the point ids in the order the curve runs; an entry may be an object "
                                    "with point_id, angle, length_in, length_out.")}});
    curve_properties.insert(QStringLiteral("angle1"),
                            stringProperty(QStringLiteral("spline: leaving direction at the start, degrees.")));
    curve_properties.insert(QStringLiteral("angle2"),
                            stringProperty(QStringLiteral("spline: direction from the end point towards its control "
                                                          "handle, degrees (= arrival direction + 180).")));
    curve_properties.insert(QStringLiteral("length1"),
                            stringProperty(QStringLiteral("spline: handle length at the start (number or "
                                                          "formula).")));
    curve_properties.insert(QStringLiteral("length2"),
                            stringProperty(QStringLiteral("spline: handle length at the end (number or formula).")));
    registry.registerTool(editingTool(
        QStringLiteral("add_curve"),
        QStringLiteral("Draws a curve between existing points of the active draft block; it is one undo step. The "
                       "result contains the curve's id, name and length. Types:\n"
                       "- spline: a smooth curve from 'start_point_id' to 'end_point_id'. 'angle1' is the direction "
                       "in degrees in which the curve leaves the start point and 'angle2' the direction from the "
                       "end point towards its control handle, i.e. the direction of travel on arrival turned by 180 "
                       "degrees (a curve that arrives heading right has angle2 = 180). Same as in Seamly2D's own "
                       "dialog. Angles: 0 = right, 90 = up, 180 = left, 270 = down on the screen. 'length1' and "
                       "'length2' (pattern unit, formulas allowed) are the lengths of the control handles at start "
                       "and end: longer handles make a rounder curve.\n"
                       "- cubicBezier: a Bezier curve through 'start_point_id' and 'end_point_id' that is pulled "
                       "towards the control points 'control1_point_id' (at the start) and 'control2_point_id' (at "
                       "the end), which must be existing points.\n"
                       "- path: one smooth curve through three or more existing points in the order given "
                       "('points'): armholes, necklines, hip curves. Without further input the curve runs smoothly "
                       "through the points (the direction at each point follows its neighbours, handles are a third "
                       "of the distance to the neighbour). To shape it, an entry can be {\"point_id\":..., "
                       "\"angle\": direction of travel at that point in degrees, \"length_in\" / \"length_out\": "
                       "handle lengths before / after the point (pattern unit, formulas allowed)}; a longer handle "
                       "makes the curve fuller there. The ends use only the handle that points into the curve.\n"
                       "Errors leave the pattern unchanged."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), curve_properties},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("type")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addCurve(arguments); }));

    QJsonObject arc_properties;
    arc_properties.insert(QStringLiteral("center_point_id"), idProperty(QStringLiteral("Id of the center point.")));
    arc_properties.insert(QStringLiteral("radius"), stringProperty(QStringLiteral("Radius, number or formula.")));
    arc_properties.insert(QStringLiteral("start_angle"), stringProperty(QStringLiteral("Start angle in degrees.")));
    arc_properties.insert(QStringLiteral("end_angle"), stringProperty(QStringLiteral("End angle in degrees.")));
    registry.registerTool(editingTool(
        QStringLiteral("add_arc"),
        QStringLiteral("Draws a circular arc around an existing point; it is one undo step. The arc runs "
                       "counter-clockwise (as seen on the screen) from 'start_angle' to 'end_angle' (degrees, 0 = "
                       "right, 90 = up) at distance 'radius' (pattern unit, formula allowed, greater than 0) from "
                       "the center point. The result contains the arc's id, name and length."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), arc_properties},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("center_point_id"),
                                                            QStringLiteral("radius"), QStringLiteral("start_angle"),
                                                            QStringLiteral("end_angle")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addArc(arguments); }));

    QJsonObject ellipse_properties = arc_properties;
    ellipse_properties.remove(QStringLiteral("radius"));
    ellipse_properties.insert(QStringLiteral("radius1"),
                              stringProperty(QStringLiteral("First half axis, number or formula.")));
    ellipse_properties.insert(QStringLiteral("radius2"),
                              stringProperty(QStringLiteral("Second half axis, number or formula.")));
    ellipse_properties.insert(QStringLiteral("rotation_angle"),
                              stringProperty(QStringLiteral("Rotation of the ellipse in degrees (default 0).")));
    registry.registerTool(editingTool(
        QStringLiteral("add_elliptical_arc"),
        QStringLiteral("Draws an elliptical arc around an existing point; it is one undo step. 'radius1' and "
                       "'radius2' are the two half axes (pattern unit, formulas allowed, greater than 0). The arc "
                       "runs counter-clockwise from 'start_angle' to 'end_angle' (degrees on the ellipse, 0 = along "
                       "the first axis); 'rotation_angle' (default 0) turns the whole ellipse (0 = first axis "
                       "points right, 90 = up)."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), ellipse_properties},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("center_point_id"),
                                                            QStringLiteral("radius1"), QStringLiteral("radius2"),
                                                            QStringLiteral("start_angle"),
                                                            QStringLiteral("end_angle")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addEllipticalArc(arguments); }));

    registry.registerTool(deleteTool(
        QStringLiteral("delete_object"),
        QStringLiteral("Deletes one object (point, line, curve, arc, ...) of the active draft block without asking; "
                       "it is one undo step and Undo restores it. Refused, naming the dependents, while another "
                       "object or a piece still uses it, and for the base point of the draft block."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("id"), idProperty(QStringLiteral("Id of the object to delete (see "
                                                                                   "list_objects)."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::deleteObject(arguments); }));

    QJsonObject update_properties;
    update_properties.insert(QStringLiteral("id"), idProperty(QStringLiteral("Id of the object to change (see "
                                                                             "list_objects).")));
    update_properties.insert(QStringLiteral("name"), stringProperty(QStringLiteral("New point name.")));
    update_properties.insert(QStringLiteral("length"),
                             stringProperty(QStringLiteral("New number or formula (alongLine: 'CurrentLength' may "
                                                           "be used).")));
    update_properties.insert(QStringLiteral("angle"),
                             stringProperty(QStringLiteral("New number or formula in degrees.")));
    update_properties.insert(QStringLiteral("x"),
                             stringProperty(QStringLiteral("Base point only: x in the pattern unit.")));
    update_properties.insert(QStringLiteral("y"),
                             stringProperty(QStringLiteral("Base point only: y in the pattern unit.")));
    for (const char *key : {"base_point_id", "first_point_id", "second_point_id", "vertex_point_id",
                            "third_point_id", "line1_point1_id", "line1_point2_id", "line2_point1_id",
                            "line2_point2_id", "line_point1_id", "line_point2_id", "shoulder_point_id",
                            "axis_point1_id", "axis_point2_id", "x_from_point_id", "y_from_point_id", "curve_id",
                            "center_point_id", "center1_point_id", "center2_point_id", "tangent_point_id",
                            "first_arc_id", "second_arc_id", "arc_id", "first_curve_id", "second_curve_id"})
    {
        update_properties.insert(QLatin1String(key),
                                 idProperty(QStringLiteral("New referenced point (or, for curves and arcs, curve) "
                                                           "id: an earlier object.")));
    }
    for (const char *key : {"radius", "radius1", "radius2"})
    {
        update_properties.insert(QLatin1String(key),
                                 stringProperty(QStringLiteral("Circle points: new radius, number or formula.")));
    }
    update_properties.insert(QStringLiteral("from"),
                             QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                         {QStringLiteral("enum"), QJsonArray{QStringLiteral("start"),
                                                                             QStringLiteral("end")}},
                                         {QStringLiteral("description"),
                                          QStringLiteral("cutCurve points: count from the start or the end.")}});
    registry.registerTool(editingTool(
        QStringLiteral("update_object"),
        QStringLiteral("Changes parameters of an existing object; everything that depends on it follows "
                       "automatically. One undo step. Give the object's 'id' plus only the parameters to change; "
                       "the parameters are the same as when the object was created: name, length, angle (formulas "
                       "or numbers), the referenced point ids (base_point_id, second_point_id, first_point_id, "
                       "vertex_point_id, third_point_id, line1_point1_id, line_point1_id, axis_point1_id, "
                       "curve_id, ...; 'from' \"start\"/\"end\" for cutCurve points), and x/y for the base point of "
                       "a draft block (pattern unit). Which ones apply depends on the object: see its definition "
                       "in list_objects. Errors (bad formula, reference to a later object, a name still used in "
                       "formulas, a result that would not exist such as circles that no longer meet) leave the "
                       "pattern unchanged."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), update_properties},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::updateObject(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("set_variable"),
        QStringLiteral("Creates a custom variable (increment) or changes an existing one; it is one undo step. "
                       "Variables are used in formulas as #name. A new variable needs a 'formula'; for an existing "
                       "one only the given properties change. The formula may use measurements and other "
                       "variables, but not itself. Everything that uses the variable follows."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("name"),
                                  stringProperty(QStringLiteral("Variable name without the leading #: letters, "
                                                                "digits and underscores."))},
                                 {QStringLiteral("formula"),
                                  stringProperty(QStringLiteral("Number or formula in the pattern unit. Example: "
                                                                "\"60\" or \"#waist_ease*2\"."))},
                                 {QStringLiteral("description"),
                                  stringProperty(QStringLiteral("Optional description."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("name")}}},
        [](const QJsonObject &arguments) { return PatternEditor::setVariable(arguments); }));

    registry.registerTool(deleteTool(
        QStringLiteral("delete_variable"),
        QStringLiteral("Deletes a custom variable; it is one undo step. Refused, naming the places, while a formula "
                       "of a point, line or another variable still uses it."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("name"),
                                  stringProperty(QStringLiteral("Variable name without #."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("name")}}},
        [](const QJsonObject &arguments) { return PatternEditor::deleteVariable(arguments); }));

    registry.registerTool(readOnlyTool(
        QStringLiteral("list_pieces"),
        QStringLiteral("Lists the pattern pieces with id, name, number of outline nodes, seam allowance, cutting "
                       "instructions (quantity, on fold, in layout, letter, annotation), area and perimeter (pattern "
                       "unit). Use the ids with update_piece and delete_piece."),
        emptySchema(), [](const QJsonObject &arguments) { return PatternEditor::listPieces(arguments); }));

    QJsonObject piece_properties;
    piece_properties.insert(QStringLiteral("name"),
                            stringProperty(QStringLiteral("Name of the piece, e.g. \"Front\".")));
    piece_properties.insert(
        QStringLiteral("nodes"),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                    {QStringLiteral("minItems"), 3},
                    {QStringLiteral("items"),
                     QJsonObject{{QStringLiteral("oneOf"),
                                  QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}},
                                             QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}}}}}},
                    {QStringLiteral("description"),
                     QStringLiteral("Ids of the outline in order: the points, and between two points the id of a "
                                    "curve or arc if the edge is curved. Each entry is an id or {\"id\":..., "
                                    "\"reverse\":true|false}.")}});
    piece_properties.insert(QStringLiteral("seam_allowance"),
                            QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                                        {QStringLiteral("description"), QStringLiteral("Add a seam allowance.")}});
    piece_properties.insert(QStringLiteral("seam_allowance_width"),
                            stringProperty(QStringLiteral("Seam allowance width, number or formula in the pattern "
                                                          "unit; default: the preferences' default.")));
    registry.registerTool(editingTool(
        QStringLiteral("add_piece"),
        QStringLiteral("Creates a pattern piece from the outline of the active draft block: the piece is what gets "
                       "laid out, graded and exported. 'nodes' lists the ids of the outline's points in order "
                       "(clockwise is the convention), and between two points the id of a curve or arc if the edge "
                       "between them is curved; a straight edge needs no entry. The outline is closed "
                       "automatically. Curves are flipped to run along the outline direction unless you give "
                       "{\"id\":..., \"reverse\":true|false}. Optionally add a seam allowance. The result reports "
                       "area and perimeter. It is one undo step; errors leave the pattern unchanged."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), piece_properties},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("name"), QStringLiteral("nodes")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addPiece(arguments); }));

    QJsonObject update_piece_properties;
    update_piece_properties.insert(QStringLiteral("piece_id"),
                                   idProperty(QStringLiteral("Id of the piece (see list_pieces).")));
    update_piece_properties.insert(QStringLiteral("name"), stringProperty(QStringLiteral("New name.")));
    update_piece_properties.insert(QStringLiteral("quantity"),
                                   idProperty(QStringLiteral("How many pieces to cut (1-999).")));
    update_piece_properties.insert(QStringLiteral("letter"), stringProperty(QStringLiteral("Piece letter.")));
    update_piece_properties.insert(QStringLiteral("annotation"), stringProperty(QStringLiteral("Annotation text.")));
    update_piece_properties.insert(QStringLiteral("on_fold"),
                                   QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                                               {QStringLiteral("description"), QStringLiteral("Cut on the fold.")}});
    update_piece_properties.insert(QStringLiteral("in_layout"),
                                   QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                                               {QStringLiteral("description"),
                                                QStringLiteral("Include in the layout.")}});
    update_piece_properties.insert(QStringLiteral("seam_allowance"),
                                   QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                                               {QStringLiteral("description"), QStringLiteral("Seam allowance on.")}});
    update_piece_properties.insert(QStringLiteral("seam_allowance_width"),
                                   stringProperty(QStringLiteral("Seam allowance width, number or formula.")));
    registry.registerTool(editingTool(
        QStringLiteral("update_piece"),
        QStringLiteral("Changes properties of a piece: name, quantity, letter, annotation, on_fold, in_layout and "
                       "the seam allowance. Give 'piece_id' and only what changes; it is one undo step. Locked "
                       "pieces are refused."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), update_piece_properties},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("piece_id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::updatePiece(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("set_grainline"),
        QStringLiteral("Shows and sets the grainline of a piece, or hides it with visible=false; it is one undo step. "
                       "Defaults: 'angle' 90 (degrees, 0 = right, 90 = up), 'length' 60 % of the piece height, "
                       "'arrow_length' 5 mm, 'arrows' both (both, top or bottom). Angle and lengths may be "
                       "formulas (pattern unit). The grainline is placed in the middle of the piece."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("piece_id"), idProperty(QStringLiteral("Piece id from list_pieces."))},
                                 {QStringLiteral("visible"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                                              {QStringLiteral("description"),
                                               QStringLiteral("false hides the grainline.")}}},
                                 {QStringLiteral("angle"), stringProperty(QStringLiteral("Direction, degrees."))},
                                 {QStringLiteral("length"), stringProperty(QStringLiteral("Length, number or "
                                                                                         "formula."))},
                                 {QStringLiteral("arrow_length"), stringProperty(QStringLiteral("Arrow length."))},
                                 {QStringLiteral("arrows"), stringProperty(QStringLiteral("both, top or "
                                                                                        "bottom."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("piece_id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::setGrainline(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("add_anchor_point"),
        QStringLiteral("Adds an anchor point to a piece: a point of the drawing that the piece carries along (for "
                       "example for a pocket position or a label). It does not have to lie on the outline. "
                       "'point_id' is the id of a point of the active draft block. One undo step; removing an "
                       "anchor point is done with undo or in Seamly2D."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("piece_id"), idProperty(QStringLiteral("Piece id from list_pieces."))},
                                 {QStringLiteral("point_id"), idProperty(QStringLiteral("Id of the point."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("piece_id"), QStringLiteral("point_id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addAnchorPoint(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("add_internal_path"),
        QStringLiteral("Adds an internal path to a piece: a line drawn inside the piece (a dart, a fold line, a "
                       "pocket position) through the given points, in order; curves and arcs can be listed between "
                       "their points. 'line_type' is dash (default), solid, dot or dash_dot; cut=true cuts the "
                       "piece along the path. One undo step."),
        QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"),
             QJsonObject{{QStringLiteral("piece_id"), idProperty(QStringLiteral("Piece id from list_pieces."))},
                         {QStringLiteral("nodes"),
                          QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                      {QStringLiteral("items"),
                                       QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}},
                                      {QStringLiteral("description"), QStringLiteral("Object ids in path order.")}}},
                         {QStringLiteral("name"), stringProperty(QStringLiteral("Name of the path."))},
                         {QStringLiteral("line_type"), stringProperty(QStringLiteral("solid, dash, dot or "
                                                                                    "dash_dot."))},
                         {QStringLiteral("cut"), QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")}}}}},
            {QStringLiteral("required"), QJsonArray{QStringLiteral("piece_id"), QStringLiteral("nodes")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addInternalPath(arguments); }));

    QJsonObject notch_properties;
    notch_properties.insert(QStringLiteral("piece_id"), idProperty(QStringLiteral("Piece id from list_pieces.")));
    notch_properties.insert(QStringLiteral("point_id"), idProperty(QStringLiteral("Id of the outline point.")));
    notch_properties.insert(QStringLiteral("notch"),
                            QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                                        {QStringLiteral("description"),
                                         QStringLiteral("false removes the notch (default true).")}});
    notch_properties.insert(QStringLiteral("type"),
                            QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                        {QStringLiteral("enum"), QJsonArray::fromStringList(notch_types)}});
    notch_properties.insert(QStringLiteral("sub_type"),
                            QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                        {QStringLiteral("enum"), QJsonArray::fromStringList(notch_sub_types)},
                                        {QStringLiteral("description"),
                                         QStringLiteral("Direction of the notch: straightforward (default), along "
                                                        "the bisector of the corner, or at the intersection.")}});
    notch_properties.insert(QStringLiteral("count"), idProperty(QStringLiteral("1, 2 or 3 marks.")));
    for (const char *key : {"length", "width"})
    {
        notch_properties.insert(QLatin1String(key), QJsonObject{{QStringLiteral("type"), QStringLiteral("number")}});
    }
    for (const char *key : {"show_on_cutline", "show_on_seamline"})
    {
        notch_properties.insert(QLatin1String(key), QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")}});
    }
    registry.registerTool(editingTool(
        QStringLiteral("set_notch"),
        QStringLiteral("Adds, changes or removes a notch (the small marks that match pieces when sewing) at a point "
                       "of a piece's outline. 'point_id' is the id of the drawing's point (the one used in "
                       "add_piece). Without further arguments a notch with the program's default type and size is "
                       "added; type is slit, t, v_internal, v_external, u, castle or diamond; 'count' 1-3; 'length' "
                       "and 'width' in the pattern unit; notch=false removes it. One undo step."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), notch_properties},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("piece_id"), QStringLiteral("point_id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::setNotch(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("set_corner"),
        QStringLiteral("Changes the seam allowance at one outline point of a piece (the piece needs a seam "
                       "allowance): 'width_before' and 'width_after' are the widths on the two sides of the corner "
                       "(pattern unit, formula, or \"default\" for the width of the piece; for example 5 on a hem "
                       "edge), 'corner' how the allowance turns the corner: by_length (default), intersection, "
                       "first_edge_symmetry, second_edge_symmetry, first_edge_right_angle, second_edge_right_angle. "
                       "One undo step."),
        QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"),
             QJsonObject{{QStringLiteral("piece_id"), idProperty(QStringLiteral("Piece id from list_pieces."))},
                         {QStringLiteral("point_id"), idProperty(QStringLiteral("Id of the outline point."))},
                         {QStringLiteral("corner"),
                          QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                      {QStringLiteral("enum"), QJsonArray::fromStringList(corner_types)}}},
                         {QStringLiteral("width_before"),
                          stringProperty(QStringLiteral("Width before the point: number, formula or "
                                                        "\"default\"."))},
                         {QStringLiteral("width_after"),
                          stringProperty(QStringLiteral("Width after the point: number, formula or "
                                                        "\"default\"."))}}},
            {QStringLiteral("required"), QJsonArray{QStringLiteral("piece_id"), QStringLiteral("point_id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::setCorner(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("set_label"),
        QStringLiteral("Shows, hides or resizes a label on a piece. 'label' is \"piece\" (default: name, letter, "
                       "quantity) or \"pattern\" (information about the pattern). Optional: visible, width and "
                       "height (pattern unit; a formula is evaluated once), font_size (points), angle (degrees) and "
                       "x/y (the label's center, measured from the top left corner of the piece, y down). A label "
                       "that is switched on without size or position gets a small default size (a 60 x 30 mm box "
                       "with the standard font) in the middle of the piece, which is hard to read on a large piece: "
                       "set font_size (for example 12 to 24) and width/height to match. One undo step."),
        QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"),
             QJsonObject{
                 {QStringLiteral("piece_id"), idProperty(QStringLiteral("Piece id from list_pieces."))},
                 {QStringLiteral("label"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("enum"), QJsonArray{QStringLiteral("piece"),
                                                                  QStringLiteral("pattern")}}}},
                 {QStringLiteral("visible"), QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")}}},
                 {QStringLiteral("width"), stringProperty(QStringLiteral("Width, number or formula."))},
                 {QStringLiteral("height"), stringProperty(QStringLiteral("Height, number or formula."))},
                 {QStringLiteral("font_size"), idProperty(QStringLiteral("Font size in points (4-100)."))},
                 {QStringLiteral("angle"), stringProperty(QStringLiteral("Rotation in degrees."))},
                 {QStringLiteral("x"), stringProperty(QStringLiteral("Center of the label, from the left edge of the "
                                                                     "piece (pattern unit)."))},
                 {QStringLiteral("y"), stringProperty(QStringLiteral("Center of the label, from the top edge of the "
                                                                     "piece (pattern unit, down)."))}}},
            {QStringLiteral("required"), QJsonArray{QStringLiteral("piece_id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::setLabel(arguments); }));

    registry.registerTool(deleteTool(
        QStringLiteral("export_layout"),
        QStringLiteral("Exports the pattern pieces to files. mode \"layout\" (default) arranges all pieces on pages "
                       "of the chosen paper, as for printing or cutting; mode \"pieces\" exports every piece on its "
                       "own. Needs at least one piece (add_piece). 'directory' (absolute) is where the files go; "
                       "they are named after 'name' (default: the pattern's file name) and numbered per page. "
                       "Seamly2D asks the user to confirm the folder first (and warns if files would be replaced). "
                       "A piece that does not fit the paper is reported before anything is written. If pieces that "
                       "would fit together end up on separate pages, allow 'rotate' or reduce 'margin' and 'gap'. "
                       "The result lists the written files and the number of pages."),
        QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"),
             QJsonObject{
                 {QStringLiteral("directory"),
                  stringProperty(QStringLiteral("Absolute path of the folder to write to (it may be created if its "
                                                "parent exists)."))},
                 {QStringLiteral("name"), stringProperty(QStringLiteral("Base file name without extension or "
                                                                        "folder."))},
                 {QStringLiteral("format"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("enum"),
                               QJsonArray{QStringLiteral("pdf"), QStringLiteral("svg"), QStringLiteral("png"),
                                          QStringLiteral("jpg"), QStringLiteral("tif"), QStringLiteral("eps"),
                                          QStringLiteral("ps"), QStringLiteral("dxf"), QStringLiteral("dxf_aama"),
                                          QStringLiteral("dxf_astm")}},
                              {QStringLiteral("description"), QStringLiteral("File format, default pdf.")}}},
                 {QStringLiteral("mode"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("enum"), QJsonArray{QStringLiteral("layout"), QStringLiteral("pieces")}},
                              {QStringLiteral("description"),
                               QStringLiteral("layout = arranged on pages (default); pieces = one file per "
                                              "piece.")}}},
                 {QStringLiteral("paper"),
                  stringProperty(QStringLiteral("Layout mode: page size A0, A1, A2, A3, A4 (default), Letter, Legal "
                                                "or Tabloid."))},
                                 {QStringLiteral("paper_width"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("number")},
                                              {QStringLiteral("description"),
                                               QStringLiteral("Custom page width in paper_unit (instead of 'paper'; "
                                                              "needs paper_height).")}}},
                                 {QStringLiteral("paper_height"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("number")},
                                              {QStringLiteral("description"),
                                               QStringLiteral("Custom page height in paper_unit.")}}},
                 {QStringLiteral("paper_unit"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("enum"), QJsonArray{QStringLiteral("mm"), QStringLiteral("cm"),
                                                                  QStringLiteral("inch")}},
                              {QStringLiteral("description"),
                               QStringLiteral("Unit of paper_width, paper_height and margin (default mm).")}}},
                                 {QStringLiteral("margin"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("number")},
                                              {QStringLiteral("description"),
                                               QStringLiteral("Page margin on all sides, in paper_unit.")}}},
                                 {QStringLiteral("gap"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("number")},
                                              {QStringLiteral("description"),
                                               QStringLiteral("Space between pieces on a page, in mm.")}}},
                 {QStringLiteral("rotate"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                              {QStringLiteral("description"), QStringLiteral("Allow rotating pieces to save "
                                                                             "space.")}}},
                 {QStringLiteral("crop"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                              {QStringLiteral("description"), QStringLiteral("Crop each page to its content.")}}}}},
            {QStringLiteral("required"), QJsonArray{QStringLiteral("directory")}}},
        [](const QJsonObject &arguments) { return PatternEditor::exportLayout(arguments); }));

    registry.registerTool(readOnlyTool(
        QStringLiteral("fit_view"),
        QStringLiteral("Zooms the canvas so that the user sees what you worked on; call it after drawing. target "
                       "\"all\" (default) is the toolbar's Zoom fit: everything in the current view, all draft "
                       "blocks. \"block\" is Zoom selected in the draft view: only the active draft block. \"piece\" "
                       "zooms to one piece in the piece view (give piece_id from list_pieces). Does not change the "
                       "pattern."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("target"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                              {QStringLiteral("enum"), QJsonArray{QStringLiteral("all"),
                                                                                  QStringLiteral("block"),
                                                                                  QStringLiteral("piece")}}}},
                                 {QStringLiteral("piece_id"),
                                  idProperty(QStringLiteral("target \"piece\": id of the piece to show."))}}}},
        [](const QJsonObject &arguments) { return PatternEditor::fitView(arguments); }));

    registry.registerTool(readOnlyTool(
        QStringLiteral("show_mode"),
        QStringLiteral("Switches what the Seamly2D window shows: \"draft\" (the construction drawing) or \"piece\" "
                       "(the pattern pieces; needs at least one piece). Does not change the pattern."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("mode"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                              {QStringLiteral("enum"), QJsonArray{QStringLiteral("draft"),
                                                                                  QStringLiteral("piece")}}}}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("mode")}}},
        [](const QJsonObject &arguments) { return PatternEditor::showMode(arguments); }));

    registry.registerTool(readOnlyTool(
        QStringLiteral("screenshot"),
        QStringLiteral("Returns an image of what is drawn, so that you can check your work visually. Shows the view "
                       "that is currently active (draft drawing or pattern pieces; switch with show_mode). area "
                       "\"drawing\" (default) renders everything, independent of the user's zoom; \"window\" "
                       "returns what the user currently sees. The image is at most max_size pixels on its longer "
                       "side (default 1000). Does not change the pattern."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("area"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                              {QStringLiteral("enum"), QJsonArray{QStringLiteral("drawing"),
                                                                                  QStringLiteral("window")}}}},
                                 {QStringLiteral("max_size"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")},
                                              {QStringLiteral("minimum"), 200},
                                              {QStringLiteral("maximum"), 2000}}}}}},
        [](const QJsonObject &arguments) { return PatternEditor::screenshot(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("add_draft_block"),
        QStringLiteral("Creates a new draft block (a drawing area with its own base point) and makes it the active "
                       "one. Use it to start a pattern (a pattern needs at least one draft block before points can "
                       "be added) or to add a further block. For the first block 'unit' sets the pattern unit, which "
                       "cannot be changed afterwards. The result contains the base point's id, name and position; "
                       "draw the other points relative to it. One undo step."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("name"),
                                  stringProperty(QStringLiteral("Optional block name; generated when omitted. Must "
                                                                "be unique."))},
                                 {QStringLiteral("unit"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                              {QStringLiteral("enum"), QJsonArray{QStringLiteral("mm"),
                                                                                  QStringLiteral("cm"),
                                                                                  QStringLiteral("inch")}},
                                              {QStringLiteral("description"),
                                               QStringLiteral("Pattern unit, only for the first draft block "
                                                              "(default mm).")}}}}}},
        [](const QJsonObject &arguments) { return PatternEditor::addDraftBlock(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("rename_draft_block"),
        QStringLiteral("Renames a draft block. The names of the blocks are in get_pattern_info. The block that is "
                       "active stays active. One undo step."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("name"),
                                  stringProperty(QStringLiteral("Current name of the draft block."))},
                                 {QStringLiteral("new_name"),
                                  stringProperty(QStringLiteral("New name; must not be used by another draft "
                                                                "block."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("name"), QStringLiteral("new_name")}}},
        [](const QJsonObject &arguments) { return PatternEditor::renameDraftBlock(arguments); }));

    registry.registerTool(readOnlyTool(
        QStringLiteral("switch_draft_block"),
        QStringLiteral("Makes another draft block the active one, like picking it in the window's draft block list. "
                       "The drawing tools (add_point, add_line, list_objects, ...) work on the active block. The "
                       "names of the blocks and the active one are in get_pattern_info. Does not change the "
                       "pattern."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("name"),
                                  stringProperty(QStringLiteral("Name of the draft block to activate."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("name")}}},
        [](const QJsonObject &arguments) { return PatternEditor::switchDraftBlock(arguments); }));

    // Groups
    const QJsonObject group_style{
        {QStringLiteral("color"),
         stringProperty(QStringLiteral("Colour name as in the group dialog: black (default), blue, green, "
                                       "darkRed, darkGreen, darkBlue, orange, yellow, lime, violet, ... An "
                                       "unknown name is refused with the full list."))},
        {QStringLiteral("line_type"),
         stringProperty(QStringLiteral("solid, dash, dot, dash_dot or dash_dot_dot (default solid)."))},
        {QStringLiteral("line_weight"),
         QJsonObject{{QStringLiteral("type"), QStringLiteral("number")},
                     {QStringLiteral("description"),
                      QStringLiteral("Line weight in mm, e.g. 0.18, 0.25, 0.35 (default), 0.5, 0.7, 1, 1.4, 2.")}}}};
    const QJsonObject object_ids_property{
        {QStringLiteral("type"), QStringLiteral("array")},
        {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}},
        {QStringLiteral("description"), QStringLiteral("Ids of objects of the active draft block (see list_objects).")}};

    registry.registerTool(readOnlyTool(
        QStringLiteral("list_groups"),
        QStringLiteral("Lists the groups of the active draft block (groups belong to one draft block; "
                       "switch_draft_block changes it). A group collects objects (points, lines, curves) so that "
                       "they can be shown, hidden, locked or drawn in a common colour and line together. Each group "
                       "has id, name, visible, locked, color, lineType, lineWeight and its member objects."),
        emptySchema(),
        [](const QJsonObject &arguments) { return PatternEditor::listGroups(arguments); }));

    {
        QJsonObject properties = group_style;
        properties.insert(QStringLiteral("name"), stringProperty(QStringLiteral("Name of the new group; must be "
                                                                                 "unique.")));
        properties.insert(QStringLiteral("object_ids"), object_ids_property);
        registry.registerTool(editingTool(
            QStringLiteral("add_group"),
            QStringLiteral("Creates a group in the active draft block, optionally with objects. Objects drawn with "
                           "colour, line type or weight \"by group\" take the group's. One undo step."),
            QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                        {QStringLiteral("properties"), properties},
                        {QStringLiteral("required"), QJsonArray{QStringLiteral("name")}}},
            [](const QJsonObject &arguments) { return PatternEditor::addGroup(arguments); }));
    }

    {
        QJsonObject properties = group_style;
        properties.insert(QStringLiteral("name"), stringProperty(QStringLiteral("Current name of the group.")));
        properties.insert(QStringLiteral("new_name"), stringProperty(QStringLiteral("New name; must be unique.")));
        properties.insert(QStringLiteral("visible"),
                          QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                                      {QStringLiteral("description"),
                                       QStringLiteral("Show or hide all objects of the group.")}});
        properties.insert(QStringLiteral("locked"),
                          QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                                      {QStringLiteral("description"),
                                       QStringLiteral("Lock the group. A locked group refuses every change except "
                                                      "unlocking.")}});
        registry.registerTool(editingTool(
            QStringLiteral("update_group"),
            QStringLiteral("Changes a group: rename it, change its colour, line type or weight, show or hide its "
                           "objects, lock or unlock it. Give only what should change. One undo step."),
            QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                        {QStringLiteral("properties"), properties},
                        {QStringLiteral("required"), QJsonArray{QStringLiteral("name")}}},
            [](const QJsonObject &arguments) { return PatternEditor::updateGroup(arguments); }));
    }

    registry.registerTool(deleteTool(
        QStringLiteral("delete_group"),
        QStringLiteral("Deletes a group. Its objects stay in the pattern. Refused while the group is locked. One undo "
                       "step restores the group."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("name"),
                                  stringProperty(QStringLiteral("Name of the group to delete."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("name")}}},
        [](const QJsonObject &arguments) { return PatternEditor::deleteGroup(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("add_to_group"),
        QStringLiteral("Puts objects of the active draft block into a group (an object may be in several groups). "
                       "Refused while the group is locked. One undo step."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("group"), stringProperty(QStringLiteral("Name of the group."))},
                                 {QStringLiteral("object_ids"), object_ids_property}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("group"), QStringLiteral("object_ids")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addToGroup(arguments); }));

    registry.registerTool(deleteTool(
        QStringLiteral("remove_from_group"),
        QStringLiteral("Takes objects out of a group; the objects stay in the pattern. Refused while the group is "
                       "locked. One undo step."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("group"), stringProperty(QStringLiteral("Name of the group."))},
                                 {QStringLiteral("object_ids"), object_ids_property}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("group"), QStringLiteral("object_ids")}}},
        [](const QJsonObject &arguments) { return PatternEditor::removeFromGroup(arguments); }));

    registry.registerTool(deleteTool(
        QStringLiteral("delete_draft_block"),
        QStringLiteral("Deletes a draft block with its base point and everything drawn in it. Refused for the only "
                       "remaining block (rename it instead) and while a piece still uses points of the block (delete "
                       "the piece first). Afterwards another block is active; the result says which. One undo step "
                       "restores the block."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("name"),
                                  stringProperty(QStringLiteral("Name of the draft block to delete."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("name")}}},
        [](const QJsonObject &arguments) { return PatternEditor::deleteDraftBlock(arguments); }));

    registry.registerTool(readOnlyTool(
        QStringLiteral("list_standard_measurements"),
        QStringLiteral("Lists the standard measurement names the program knows (waist_circ, hip_circ, height_knee, "
                       "...) with their code, label and description. Search with 'query' (matches name, label, "
                       "description and code, e.g. \"waist\" or \"leg\"); 'limit' caps the list (default 40). Use "
                       "the names in create_measurements and in formulas."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("query"), stringProperty(QStringLiteral("Text to search for."))},
                                 {QStringLiteral("limit"),
                                  idProperty(QStringLiteral("Maximum number of results (1-400)."))}}}},
        [](const QJsonObject &arguments) { return PatternEditor::listStandardMeasurements(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("create_measurements"),
        QStringLiteral("Creates a new individual measurement file (.smis) for a person, so that patterns can be "
                       "drafted from measurements: 'values' maps measurement names to numbers in 'unit' (default: "
                       "the pattern's unit, or cm). Names are the standard names (see list_standard_measurements) "
                       "or custom ones written @name. Never overwrites an existing file. Seamly2D asks the user to "
                       "confirm the new file. It does not change the pattern: use attach_measurements afterwards."),
        QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"),
             QJsonObject{
                 {QStringLiteral("path"),
                  stringProperty(QStringLiteral("Absolute path of the new file; .smis is appended if missing."))},
                 {QStringLiteral("values"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                              {QStringLiteral("additionalProperties"),
                               QJsonObject{{QStringLiteral("type"), QStringLiteral("number")}}},
                              {QStringLiteral("description"), QStringLiteral("Measurement name -> value.")}}},
                 {QStringLiteral("unit"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("enum"), QJsonArray{QStringLiteral("mm"), QStringLiteral("cm"),
                                                                  QStringLiteral("inch")}}}},
                 {QStringLiteral("given_name"), stringProperty(QStringLiteral("Optional: the person's given name."))},
                 {QStringLiteral("family_name"),
                  stringProperty(QStringLiteral("Optional: the person's family name."))}}},
            {QStringLiteral("required"), QJsonArray{QStringLiteral("path"), QStringLiteral("values")}}},
        [](const QJsonObject &arguments) { return PatternEditor::createMeasurements(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("attach_measurements"),
        QStringLiteral("Makes the open pattern use a measurement file (Measurements > Load Individual or Load "
                       "Multisize): the file's measurements become available in formulas. An individual file "
                       "(.smis) can then be changed with set_measurement; a multisize table (.smms/.vst) is "
                       "calculated for a size and height chosen with set_size. Needs a draft block; refused if the "
                       "pattern already uses measurements that the file does not contain. Seamly2D asks the user to "
                       "confirm the file. Not on the undo stack; attach another file to change it. Use "
                       "create_measurements to make a file first."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("path"),
                                  stringProperty(QStringLiteral("Absolute path of the measurement file."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("path")}}},
        [](const QJsonObject &arguments) { return PatternEditor::attachMeasurements(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("set_size"),
        QStringLiteral("Multisize patterns only (a table attached with attach_measurements): chooses the size and/or "
                       "height the pattern is calculated for, like the Size and Height boxes of the status bar. The "
                       "values must be offered by the table (the error lists them). Without arguments it just "
                       "reports the current size, height and the available values. The measurements, formulas and "
                       "drawing follow; it is not an undo step."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("size"), stringProperty(QStringLiteral("Size, e.g. \"50\"."))},
                                 {QStringLiteral("height"),
                                  stringProperty(QStringLiteral("Height, e.g. \"176\"."))}}}},
        [](const QJsonObject &arguments) { return PatternEditor::setSize(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("set_measurement"),
        QStringLiteral("Changes the value of a measurement (for example waist_circ) in the measurement file of the "
                       "pattern; everything that depends on it follows at once. 'value' is in the pattern unit. The "
                       "measurement file belongs to the person and is shared by every pattern that uses it, so "
                       "Seamly2D asks the user to confirm the change (and the first change to a file in a session "
                       "may therefore take a moment). One undo step, which writes the old value back to the file. "
                       "Only individual measurement files, and only measurements that are stored in the file; see "
                       "list_variables for names and current values."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("name"),
                                  stringProperty(QStringLiteral("Measurement name, e.g. waist_circ."))},
                                 {QStringLiteral("value"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("number")},
                                              {QStringLiteral("description"),
                                               QStringLiteral("New value in the pattern unit.")}}}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("name"), QStringLiteral("value")}}},
        [](const QJsonObject &arguments) { return PatternEditor::setMeasurement(arguments); }));

    registry.registerTool(deleteTool(
        QStringLiteral("open_pattern"),
        QStringLiteral("Opens an existing pattern file (.sm2d) into this window. Only works while the window is "
                       "empty (no pattern, no unsaved changes): otherwise Seamly2D would open another window that "
                       "this connection cannot control, and the call fails with an explanation. Seamly2D asks the "
                       "user to confirm the file first. Optionally give the absolute path of a measurement file "
                       "(.smis/.smms) to use instead of the one the pattern refers to. 'path' must be absolute."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("path"),
                                  stringProperty(QStringLiteral("Absolute path of the .sm2d file."))},
                                 {QStringLiteral("measurements_path"),
                                  stringProperty(QStringLiteral("Optional absolute path of a measurement file."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("path")}}},
        [](const QJsonObject &arguments) { return PatternEditor::openPattern(arguments); }));

    registry.registerTool(deleteTool(
        QStringLiteral("save_pattern"),
        QStringLiteral("Saves the pattern to a .sm2d file. Without 'path' it saves to the file the pattern was "
                       "opened from or saved to before. The first time in a session that a file is written, "
                       "Seamly2D asks the user to confirm (and shows the path), so expect a short delay; if the user "
                       "declines, the call fails and nothing is written. 'path' must be absolute; \".sm2d\" is "
                       "appended if the name has no extension."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("path"),
                                  stringProperty(QStringLiteral("Absolute path of the file to write. Optional when "
                                                                "the pattern already has a file."))}}}},
        [](const QJsonObject &arguments) { return PatternEditor::savePattern(arguments); }));

    registry.registerTool(deleteTool(
        QStringLiteral("delete_piece"),
        QStringLiteral("Deletes a pattern piece without asking; it is one undo step and Undo restores it. The "
                       "objects of the draft block stay."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("id"), idProperty(QStringLiteral("Id of the piece (see "
                                                                                   "list_pieces)."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::deletePiece(arguments); }));

    const QJsonObject steps_schema{
        {QStringLiteral("type"), QStringLiteral("object")},
        {QStringLiteral("properties"),
         QJsonObject{{QStringLiteral("steps"), idProperty(QStringLiteral("How many steps (1-50)."))}}}};
    registry.registerTool(editingTool(
        QStringLiteral("undo"),
        QStringLiteral("Undoes the most recent step of the undo stack (like Ctrl+Z; it may be a step the user made "
                       "by hand), 'steps' times (default 1). The result lists what was undone."),
        steps_schema, [](const QJsonObject &arguments) { return PatternEditor::undoRedo(arguments, true); }));
    registry.registerTool(editingTool(
        QStringLiteral("redo"),
        QStringLiteral("Redoes the step that was undone last (like Ctrl+Y), 'steps' times (default 1)."),
        steps_schema, [](const QJsonObject &arguments) { return PatternEditor::undoRedo(arguments, false); }));
}
