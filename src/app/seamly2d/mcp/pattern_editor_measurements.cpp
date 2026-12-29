/***************************************************************************
 **  @file   pattern_editor_measurements.cpp
 **
 **  @brief  MCP tools that work on measurement files and the size of the pattern.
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

// These functions are friends of MainWindow (see mainwindow.h) and drive it like the user does through its menus.

#include "pattern_editor.h"
#include "pattern_editor_files.h"

#include <cmath>
#include <functional>

#include <QComboBox>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QUndoCommand>
#include <QUndoStack>

#include "../core/application_2d.h"
#include "../mainwindow.h"
#include "ui_mainwindow.h"
#include "../../../libs/vformat/measurements.h"
#include "../../../libs/vmisc/def.h"
#include "../../../libs/vpatterndb/vcontainer.h"
#include "../../../libs/vpatterndb/variables/vinternalvariable.h"
#include "../../../libs/vpatterndb/vtranslatemeasurements.h"
#include "../xml/vpattern.h"

namespace
{
const double max_measurement_value = 100000.0;
const int default_search_limit = 40;
const int max_search_limit = 400;

//---------------------------------------------------------------------------------------------------------------------
/// Gives access to the table of standard measurements (a protected member of VTranslateMeasurements).
class StandardMeasurements : public VTranslateMeasurements
{
public:
    QStringList names() const { return m_measurements.keys(); }
};

//---------------------------------------------------------------------------------------------------------------------
/// An undo step made of two functions (here: write a measurement value to its file). The first redo() is skipped: the
/// change has already been made when the command is pushed.
class FunctionCommand : public QUndoCommand
{
public:
    FunctionCommand(const QString &text, std::function<void()> redo_function, std::function<void()> undo_function)
        : QUndoCommand(text), m_redo(std::move(redo_function)), m_undo(std::move(undo_function))
    {}
    void redo() override
    {
        if (m_first_redo)
        {
            m_first_redo = false;
        }
        else
        {
            m_redo();
        }
    }
    void undo() override { m_undo(); }

private:
    std::function<void()> m_redo;
    std::function<void()> m_undo;
    bool                  m_first_redo = true;
};

//---------------------------------------------------------------------------------------------------------------------
QString textArg(const QJsonObject &arguments, const char *key)
{
    return arguments.value(QLatin1String(key)).toString().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
/// A size or height argument; numbers like 50 match "50".
QString sizeArg(const QJsonObject &arguments, const char *key)
{
    const QJsonValue value = arguments.value(QLatin1String(key));
    return value.isDouble() ? QString::number(value.toDouble()) : value.toString().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
MainWindow *mainWindow(QString &error)
{
    MainWindow *window = qobject_cast<MainWindow *>(qApp->getMainWindow());
    if (window == nullptr)
    {
        error = QStringLiteral("The Seamly2D main window is not available.");
    }
    return window;
}

//---------------------------------------------------------------------------------------------------------------------
QJsonArray itemsOf(const QComboBox *box)
{
    QJsonArray list;
    for (int i = 0; box != nullptr && i < box->count(); ++i)
    {
        list.append(box->itemText(i));
    }
    return list;
}

//---------------------------------------------------------------------------------------------------------------------
/// The type of the measurements and, for a multisize table, the chosen size and height with what is on offer.
QJsonObject gradationOf(const QComboBox *sizes, const QComboBox *heights)
{
    QJsonObject result{{QStringLiteral("measurementsType"),
                        qApp->patternType() == MeasurementsType::Multisize ? QStringLiteral("multisize")
                                                                           : QStringLiteral("individual")}};
    if (qApp->patternType() == MeasurementsType::Multisize && sizes != nullptr && heights != nullptr)
    {
        result.insert(QStringLiteral("size"), sizes->currentText());
        result.insert(QStringLiteral("height"), heights->currentText());
        result.insert(QStringLiteral("sizes"), itemsOf(sizes));
        result.insert(QStringLiteral("heights"), itemsOf(heights));
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QString joined(const QJsonValue &list)
{
    return list.toVariant().toStringList().join(QStringLiteral(", "));
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks the arguments of create_measurements and returns the file to write; sets `error` when something is wrong.
QString checkNewMeasurementFile(const QString &path, QString &error)
{
    const QFileInfo info(path);
    QString target = QDir::cleanPath(info.absoluteFilePath());
    if (info.suffix().isEmpty())
    {
        target += QLatin1String(".") + smisExt;
    }
    const QFileInfo target_info(target);
    if (!info.isAbsolute())
    {
        error = QStringLiteral("'path' must be an absolute path.");
    }
    else if (target_info.suffix() != smisExt)
    {
        error = QStringLiteral("Individual measurement files end in .%1 (got \"%2\").")
                    .arg(smisExt, info.fileName());
    }
    else if (target_info.exists())
    {
        error = QStringLiteral("\"%1\" already exists; choose another name (an existing measurement file is never "
                               "overwritten).").arg(target);
    }
    else if (!target_info.dir().exists() || !QFileInfo(target_info.dir().absolutePath()).isWritable())
    {
        error = QStringLiteral("The folder \"%1\" does not exist or is not writable.")
                    .arg(target_info.dir().absolutePath());
    }
    return target;
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks names and values (standard names or custom ones written @name); sets `error` when one is wrong.
void checkMeasurementValues(const QJsonObject &values, const QString &unit_name, QString &error)
{
    static const StandardMeasurements table;
    static const QRegularExpression custom_name(QStringLiteral("^@[\\p{L}_][\\p{L}\\p{N}_]*$"));
    const QStringList known = table.names();
    if (unit_name != QLatin1String("mm") && unit_name != QLatin1String("cm") && unit_name != QLatin1String("inch"))
    {
        error = QStringLiteral("'unit' must be \"mm\", \"cm\" or \"inch\".");
    }
    else if (values.isEmpty())
    {
        error = QStringLiteral("'values' must contain at least one measurement (name: value); see "
                               "list_standard_measurements for the names.");
    }
    QStringList names = values.keys();
    names.sort();
    for (auto it = names.constBegin(); it != names.constEnd() && error.isEmpty(); ++it)
    {
        const QJsonValue value = values.value(*it);
        if (!known.contains(*it) && !it->contains(custom_name))
        {
            error = QStringLiteral("\"%1\" is not a standard measurement name. Use a name from "
                                   "list_standard_measurements, or a custom name starting with @ (e.g. "
                                   "@sleeve_ease).").arg(*it);
        }
        else if (!value.isDouble() || !std::isfinite(value.toDouble()) || value.toDouble() < 0
                 || value.toDouble() > max_measurement_value)
        {
            error = QStringLiteral("The value of \"%1\" must be a number from 0 to 100000 (in %2).")
                        .arg(*it, unit_name);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Names of the measurements a file defines; sets `error` when it is not a readable measurement file.
QSet<QString> measurementsIn(const QString &file, QString &error)
{
    static const QStringList suffixes{smisExt, vitExt, smmsExt, vstExt};
    static const QStringList root_tags{MeasurementDoc::TagSMIS, MeasurementDoc::TagVIT, MeasurementDoc::TagSMMS,
                                       MeasurementDoc::TagVST};
    QSet<QString> available;
    QFile source(file);
    QDomDocument xml;
    if (!suffixes.contains(QFileInfo(file).suffix()))
    {
        error = QStringLiteral("Only measurement files (.%1 individual, .%2 multisize) can be attached here.")
                    .arg(smisExt, smmsExt);
    }
    else if (!source.open(QIODevice::ReadOnly) || !xml.setContent(&source))
    {
        error = QStringLiteral("\"%1\" is not a readable measurement file.").arg(file);
    }
    else if (!root_tags.contains(xml.documentElement().tagName()))
    {
        error = QStringLiteral("\"%1\" is not a measurement file.").arg(file);
    }
    else
    {
        const QDomNodeList entries = xml.elementsByTagName(QStringLiteral("m"));
        for (int i = 0; i < entries.size(); ++i)
        {
            available.insert(entries.at(i).toElement().attribute(QStringLiteral("name")));
        }
    }
    return available;
}

//---------------------------------------------------------------------------------------------------------------------
/// The measurement text stored in the file for `name` (a number or a formula); empty when it is not stored.
QString storedText(const MeasurementDoc *measurements, const QString &name)
{
    QString text;
    const QDomNodeList entries = measurements->elementsByTagName(QStringLiteral("m"));
    for (int i = 0; i < entries.size(); ++i)
    {
        const QDomElement element = entries.at(i).toElement();
        if (element.attribute(QStringLiteral("name")) == name)
        {
            text = element.attribute(QStringLiteral("value"));
        }
    }
    return text;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::listStandardMeasurements(const QJsonObject &arguments)
{
    static const StandardMeasurements table;
    const QString query = textArg(arguments, "query");
    const QJsonValue limit_value = arguments.value(QStringLiteral("limit"));
    const int limit = qBound(1, limit_value.isDouble() ? static_cast<int>(limit_value.toDouble())
                                                       : default_search_limit, max_search_limit);
    QJsonArray list;
    int matches = 0;
    for (const QString &name : table.names())
    {
        const QString label = table.guiText(name);
        const QString description = table.Description(name);
        const QString code = table.MNumber(name);
        const bool found = query.isEmpty() || name.contains(query, Qt::CaseInsensitive)
                           || label.contains(query, Qt::CaseInsensitive)
                           || description.contains(query, Qt::CaseInsensitive)
                           || code.contains(query, Qt::CaseInsensitive);
        matches += found ? 1 : 0;
        if (found && list.size() < limit)
        {
            list.append(QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("code"), code},
                                    {QStringLiteral("label"), label}, {QStringLiteral("description"), description}});
        }
    }
    return McpToolResult::ok(
        QStringLiteral("%1 of %2 matching standard measurement(s). Use 'name' in create_measurements and in "
                       "formulas; custom measurements are written @name.").arg(list.size()).arg(matches),
        QJsonObject{{QStringLiteral("total"), table.names().size()},
                    {QStringLiteral("matches"), matches},
                    {QStringLiteral("measurements"), list}});
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::createMeasurements(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QJsonValue values_value = arguments.value(QStringLiteral("values"));
    QString target;
    QString unit_name;
    if (window != nullptr && !values_value.isObject())
    {
        error = QStringLiteral("'values' is required: an object mapping measurement names to numbers, e.g. "
                               "{\"waist_circ\": 84, \"hip_circ\": 100}.");
    }
    else if (window != nullptr)
    {
        const QString unit = textArg(arguments, "unit").toLower();
        unit_name = !unit.isEmpty() ? unit
                                    : (window->draft_block_combobox->count() > 0 ? UnitsToStr(qApp->patternUnit())
                                                                                 : QStringLiteral("cm"));
        target = checkNewMeasurementFile(textArg(arguments, "path"), error);
        if (error.isEmpty())
        {
            checkMeasurementValues(values_value.toObject(), unit_name, error);
        }
    }

    QStringList names = values_value.toObject().keys();
    names.sort();
    if (error.isEmpty()
        && !mcp_files::confirmFileAccess(window, QObject::tr("An MCP client wants to create a measurement file"),
                                         QObject::tr("An MCP client wants to create this measurement file with %1 "
                                                     "measurement(s) in %2:\n\n%3")
                                             .arg(names.size()).arg(unit_name, target),
                                         target))
    {
        error = QStringLiteral("The user did not allow creating \"%1\".").arg(target);
    }
    if (error.isEmpty())
    {
        MeasurementDoc measurements(StrToUnits(unit_name), window->pattern);
        for (const QString &name : names)
        {
            measurements.addEmpty(name, QString::number(values_value.toObject().value(name).toDouble(), 'g', 10));
        }
        if (!textArg(arguments, "given_name").isEmpty())
        {
            measurements.SetGivenName(textArg(arguments, "given_name"));
        }
        if (!textArg(arguments, "family_name").isEmpty())
        {
            measurements.SetFamilyName(textArg(arguments, "family_name"));
        }
        QString save_error;
        if (!measurements.SaveDocument(target, save_error))
        {
            error = QStringLiteral("Could not write the measurement file: %1").arg(save_error);
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        result = McpToolResult::ok(
            QStringLiteral("Created %1 with %2 measurement(s) in %3. Use attach_measurements to use it in the "
                           "pattern.").arg(target).arg(names.size()).arg(unit_name),
            QJsonObject{{QStringLiteral("path"), target},
                        {QStringLiteral("unit"), unit_name},
                        {QStringLiteral("measurements"), names.size()}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::attachMeasurements(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QFileInfo info(textArg(arguments, "path"));
    const QString file = QDir::cleanPath(info.absoluteFilePath());
    QSet<QString> available;
    if (window != nullptr && window->draft_block_combobox->count() == 0)
    {
        error = QStringLiteral("The pattern has no draft block yet; create one first with add_draft_block.");
    }
    else if (window != nullptr && (!info.isAbsolute() || !info.isFile() || !info.isReadable()))
    {
        error = QStringLiteral("'path' must be the absolute path of an existing measurement file.");
    }
    else if (window != nullptr)
    {
        available = measurementsIn(file, error);
    }
    // The measurements the pattern already uses must be in the new file.
    QStringList missing;
    if (error.isEmpty())
    {
        const QStringList used = window->doc->ListMeasurements();
        std::copy_if(used.constBegin(), used.constEnd(), std::back_inserter(missing),
                     [&available](const QString &name) { return !available.contains(name); });
        if (!missing.isEmpty())
        {
            error = QStringLiteral("The pattern uses measurements that this file does not contain: %1.")
                        .arg(missing.join(QStringLiteral(", ")));
        }
    }
    if (error.isEmpty()
        && !mcp_files::confirmFileAccess(window, QObject::tr("An MCP client wants to use a measurement file"),
                                         QObject::tr("An MCP client wants to use this measurement file for the "
                                                     "pattern:\n\n%1").arg(file),
                                         file))
    {
        error = QStringLiteral("The user did not allow using \"%1\".").arg(file);
    }
    if (error.isEmpty())
    {
        const QString previous = window->doc->MPath().isEmpty() ? QString()
                                                                : AbsoluteMPath(qApp->getFilePath(),
                                                                                window->doc->MPath());
        if (!window->loadMeasurements(file))
        {
            if (!previous.isEmpty())
            {
                window->loadMeasurements(previous);   // keep working with the file that was in use
            }
            error = QStringLiteral("The measurement file could not be used (see the message in Seamly2D).");
        }
    }
    if (error.isEmpty())
    {
        // The same steps as Measurements > Load Individual.
        if (!window->doc->MPath().isEmpty() && !window->m_watcher->files().isEmpty())
        {
            window->m_watcher->removePaths(window->m_watcher->files());
        }
        window->ui->unloadMeasurements_Action->setEnabled(true);
        window->doc->SetMPath(RelativeMPath(qApp->getFilePath(), file));
        window->m_watcher->addPath(file);
        window->patternChangesWereSaved(false);
        window->ui->editCurrent_Action->setEnabled(true);
        window->setStatusMessage(QObject::tr("Measurements loaded"));
        window->doc->LiteParseTree(Document::LiteParse);
        window->updateWindowTitle();
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        QJsonObject info_json{{QStringLiteral("path"), file},
                              {QStringLiteral("unit"), UnitsToStr(window->m_measurements->measurementUnits())},
                              {QStringLiteral("measurements"), available.size()}};
        const QJsonObject gradation = gradationOf(window->gradationSizes, window->gradationHeights);
        for (auto it = gradation.constBegin(); it != gradation.constEnd(); ++it)
        {
            info_json.insert(it.key(), it.value());
        }
        result = McpToolResult::ok(
            QStringLiteral("The pattern now uses %1 (%2 measurements, unit %3). Measurement names can be used in "
                           "formulas; see list_variables for their values.")
                .arg(file).arg(available.size()).arg(info_json.value(QStringLiteral("unit")).toString()),
            info_json);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::setSize(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QString size = sizeArg(arguments, "size");
    const QString height = sizeArg(arguments, "height");
    QJsonObject gradation;
    if (window != nullptr)
    {
        const QComboBox *sizes = window->gradationSizes;
        const QComboBox *heights = window->gradationHeights;
        gradation = gradationOf(sizes, heights);
        const int size_index = sizes != nullptr ? sizes->findText(size) : -1;
        const int height_index = heights != nullptr ? heights->findText(height) : -1;
        if (!gradation.contains(QStringLiteral("size")))
        {
            error = QStringLiteral("The pattern does not use a multisize measurement table; set_size only applies to "
                                   "those (attach one with attach_measurements).");
        }
        else if (!size.isEmpty() && size_index < 0)
        {
            error = QStringLiteral("Size \"%1\" is not in the table. Available: %2.")
                        .arg(size, joined(gradation.value(QStringLiteral("sizes"))));
        }
        else if (!height.isEmpty() && height_index < 0)
        {
            error = QStringLiteral("Height \"%1\" is not in the table. Available: %2.")
                        .arg(height, joined(gradation.value(QStringLiteral("heights"))));
        }
        else
        {
            // Both values were checked, so a bad value changes nothing. This runs ChangedSize like the toolbar.
            if (!size.isEmpty())
            {
                window->gradationSizes->setCurrentIndex(size_index);
            }
            if (!height.isEmpty())
            {
                window->gradationHeights->setCurrentIndex(height_index);
            }
            gradation = gradationOf(window->gradationSizes, window->gradationHeights);
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        result = McpToolResult::ok(
            QStringLiteral("Size %1, height %2. Sizes: %3. Heights: %4.")
                .arg(gradation.value(QStringLiteral("size")).toString(),
                     gradation.value(QStringLiteral("height")).toString(),
                     joined(gradation.value(QStringLiteral("sizes"))),
                     joined(gradation.value(QStringLiteral("heights")))),
            gradation);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::setMeasurement(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QString name = textArg(arguments, "name");
    const QJsonValue value_json = arguments.value(QStringLiteral("value"));
    const double value = value_json.toDouble();
    QString path;
    QString old_text;
    double old_value = 0;
    QSharedPointer<VInternalVariable> variable;
    if (window != nullptr)
    {
        const MeasurementDoc *measurements = window->m_measurements.data();
        const bool has_file = measurements != nullptr && !measurements->isNull() && !window->doc->MPath().isEmpty();
        path = has_file ? AbsoluteMPath(qApp->getFilePath(), window->doc->MPath()) : QString();
        variable = window->pattern->DataVariables()->value(name);
        old_text = has_file ? storedText(measurements, name) : QString();
        if (name.isEmpty() || !value_json.isDouble())
        {
            error = QStringLiteral("'name' (a measurement from list_variables) and 'value' (a number in the pattern "
                                   "unit) are required.");
        }
        else if (!has_file)
        {
            error = QStringLiteral("The pattern has no measurement file (open one together with the pattern: "
                                   "open_pattern with measurements_path).");
        }
        else if (measurements->Type() != MeasurementsType::Individual)
        {
            error = QStringLiteral("Only individual measurement files can be changed here; this one is a multisize "
                                   "table (its values depend on the size and height).");
        }
        else if (measurements->isReadOnly())
        {
            error = QStringLiteral("The measurement file is marked read only.");
        }
        else if (!QFileInfo(path).isFile() || !QFileInfo(path).isWritable())
        {
            error = QStringLiteral("The measurement file \"%1\" does not exist or is not writable.").arg(path);
        }
        else if (variable.isNull() || variable->GetType() != VarType::Measurement)
        {
            error = QStringLiteral("There is no measurement named \"%1\" in this pattern (see list_variables).")
                        .arg(name);
        }
        else if (!std::isfinite(value) || value < 0 || value > max_measurement_value)
        {
            error = QStringLiteral("'value' must be a number from 0 to 100000, in the pattern unit (%1).")
                        .arg(UnitsToStr(qApp->patternUnit()));
        }
        else if (old_text.isEmpty())
        {
            error = QStringLiteral("The measurement \"%1\" is not stored in the measurement file (it is a built-in "
                                   "value).").arg(name);
        }
    }
    if (error.isEmpty())
    {
        old_value = *variable->GetValue();
    }
    if (error.isEmpty()
        && !mcp_files::confirmFileAccess(
            window, QObject::tr("An MCP client wants to change a measurement"),
            QObject::tr("An MCP client wants to change the measurement \"%1\" from %2 to %3 %4 in the measurement "
                        "file:\n\n%5\n\nEvery pattern that uses this file is affected.")
                .arg(name).arg(old_value).arg(value).arg(UnitsToStr(qApp->patternUnit()), path),
            path))
    {
        error = QStringLiteral("The user did not allow changing the measurement file \"%1\".").arg(path);
    }

    if (error.isEmpty())
    {
        // The file keeps its own unit; writes one value to it and reads it again like "sync measurements" does.
        const QString new_text = QString::number(
            UnitConvertor(value, qApp->patternUnit(), window->m_measurements->measurementUnits()), 'g', 10);
        const auto write = [window, path, name](const QString &text, QString &problem) -> bool
        {
            const bool watched = window->m_watcher->files().contains(path);
            if (watched)
            {
                window->m_watcher->removePath(path);   // our own write must not look like an edit by someone else
            }
            window->m_measurements->SetMValue(name, text);
            QString save_error;
            bool done = window->m_measurements->SaveDocument(path, save_error);
            problem = save_error;
            if (done)
            {
                done = window->updateMeasurements(path, static_cast<int>(VContainer::size()),
                                                  static_cast<int>(VContainer::height()));
                problem = done ? QString() : QObject::tr("The measurement file could not be read again.");
            }
            if (done)
            {
                window->doc->LiteParseTree(Document::LiteParse);
            }
            window->m_changes = false;
            window->updateWindowTitle();
            if (watched)
            {
                window->m_watcher->addPath(path);
            }
            return done;
        };
        QString problem;
        if (write(new_text, problem))
        {
            qApp->getUndoStack()->push(new FunctionCommand(
                QObject::tr("MCP: set measurement %1").arg(name),
                [write, new_text]() { QString ignored; write(new_text, ignored); },
                [write, old_text]() { QString ignored; write(old_text, ignored); }));
        }
        else
        {
            QString ignored;
            write(old_text, ignored);   // put the old value back
            error = QStringLiteral("Could not change the measurement: %1").arg(problem);
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        result = McpToolResult::ok(
            QStringLiteral("Changed measurement %1 from %2 to %3 %4 in %5. Undo writes the old value back.")
                .arg(name).arg(old_value).arg(value).arg(UnitsToStr(qApp->patternUnit()), path),
            QJsonObject{{QStringLiteral("name"), name},
                        {QStringLiteral("oldValue"), old_value},
                        {QStringLiteral("value"), value},
                        {QStringLiteral("unit"), UnitsToStr(qApp->patternUnit())},
                        {QStringLiteral("file"), path}});
    }
    return result;
}
