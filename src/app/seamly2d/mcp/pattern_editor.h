/***************************************************************************
 **  @file   pattern_editor.h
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


#ifndef PATTERN_EDITOR_H
#define PATTERN_EDITOR_H

#include <QJsonObject>

#include "../../../libs/vmcp/mcptoolregistry.h"

/// The MCP tools that read and draw in the pattern that is open in the application.
///
/// All functions must run in the GUI thread. Drawing goes through the same tool classes and undo commands as the
/// tool dialogs, so results show up on the canvas at once and each call is one undo step. Arguments are validated
/// before anything is changed; on error the pattern stays untouched.
class PatternEditor
{
public:
    /// Adds all tools of this class to the registry.
    static void registerTools(McpToolRegistry &registry);

    /// Tool `get_pattern_info`: unit, file, draft blocks and measurement file of the open pattern.
    static McpToolResult getPatternInfo(const QJsonObject &arguments);

    /// Tool `list_objects`: the objects of the active draft block in construction order.
    static McpToolResult listObjects(const QJsonObject &arguments);

    /// Tool `list_variables`: custom variables (increments) and measurements with their values.
    static McpToolResult listVariables(const QJsonObject &arguments);

    /// Tool `add_point`: adds a point of type endLine or alongLine as one undo step.
    static McpToolResult addPoint(const QJsonObject &arguments);

    /// Tool `add_line`: draws a line between two existing points as one undo step.
    static McpToolResult addLine(const QJsonObject &arguments);

    /// Tool `add_curve`: draws a spline, a cubic Bezier or a smooth path through several points as one undo step.
    static McpToolResult addCurve(const QJsonObject &arguments);

    /// Tool `add_arc`: draws a circular arc around an existing point as one undo step.
    static McpToolResult addArc(const QJsonObject &arguments);

    /// Tool `add_elliptical_arc`: draws an elliptical arc around an existing point as one undo step.
    static McpToolResult addEllipticalArc(const QJsonObject &arguments);

    /// Tool `add_piece`: creates a pattern piece from an outline of the active draft block as one undo step.
    static McpToolResult addPiece(const QJsonObject &arguments);

    /// Tool `list_pieces`: the pattern pieces with their properties.
    static McpToolResult listPieces(const QJsonObject &arguments);

    /// Tool `update_piece`: changes name, cutting instructions or seam allowance of a piece as one undo step.
    static McpToolResult updatePiece(const QJsonObject &arguments);

    /// Tool `set_grainline`: shows, sets or hides the grainline of a piece as one undo step.
    static McpToolResult setGrainline(const QJsonObject &arguments);

    /// Tool `add_anchor_point`: adds a point of the drawing to a piece as an anchor point, as one undo step.
    static McpToolResult addAnchorPoint(const QJsonObject &arguments);

    /// Tool `add_internal_path`: adds a line inside a piece through points, curves and arcs as one undo step.
    static McpToolResult addInternalPath(const QJsonObject &arguments);

    /// Tool `set_notch`: adds, changes or removes a notch at a point of a piece's outline as one undo step.
    static McpToolResult setNotch(const QJsonObject &arguments);

    /// Tool `set_corner`: changes the seam allowance at a point of a piece's outline as one undo step.
    static McpToolResult setCorner(const QJsonObject &arguments);

    /// Tool `set_label`: shows, hides, resizes or moves a label of a piece as one undo step.
    static McpToolResult setLabel(const QJsonObject &arguments);

    /// Tool `add_draft_block`: creates a draft block with its base point as one undo step.
    static McpToolResult addDraftBlock(const QJsonObject &arguments);

    /// Tool `rename_draft_block`: renames a draft block as one undo step.
    static McpToolResult renameDraftBlock(const QJsonObject &arguments);

    /// Tool `list_groups`: the groups of the active draft block with their settings and members.
    static McpToolResult listGroups(const QJsonObject &arguments);

    /// Tool `add_group`: creates a group, optionally with objects, as one undo step.
    static McpToolResult addGroup(const QJsonObject &arguments);

    /// Tool `update_group`: renames a group or changes its colour, line, visibility or lock as one undo step.
    static McpToolResult updateGroup(const QJsonObject &arguments);

    /// Tool `delete_group`: deletes a group (not its objects) as one undo step.
    static McpToolResult deleteGroup(const QJsonObject &arguments);

    /// Tool `add_to_group`: puts objects into a group as one undo step.
    static McpToolResult addToGroup(const QJsonObject &arguments);

    /// Tool `remove_from_group`: takes objects out of a group as one undo step.
    static McpToolResult removeFromGroup(const QJsonObject &arguments);

    /// Tool `switch_draft_block`: makes another draft block the active one; not an undo step.
    static McpToolResult switchDraftBlock(const QJsonObject &arguments);

    /// Tool `delete_draft_block`: deletes a draft block with all its objects as one undo step.
    static McpToolResult deleteDraftBlock(const QJsonObject &arguments);

    /// Tool `export_layout`: writes the pieces to files, on pages or one file per piece, after the user allowed it.
    static McpToolResult exportLayout(const QJsonObject &arguments);

    /// Tool `fit_view`: zooms the canvas to the drawing, the active draft block or one piece.
    static McpToolResult fitView(const QJsonObject &arguments);

    /// Tool `show_mode`: switches the window between the draft and the piece view.
    static McpToolResult showMode(const QJsonObject &arguments);

    /// Tool `screenshot`: returns a PNG image of the current view.
    static McpToolResult screenshot(const QJsonObject &arguments);

    /// Tool `list_standard_measurements`: searches the names of the standard measurements.
    static McpToolResult listStandardMeasurements(const QJsonObject &arguments);

    /// Tool `create_measurements`: writes a new individual measurement file, after the user allowed it.
    static McpToolResult createMeasurements(const QJsonObject &arguments);

    /// Tool `attach_measurements`: makes the pattern use a measurement file, after the user allowed it.
    static McpToolResult attachMeasurements(const QJsonObject &arguments);

    /// Tool `set_size`: chooses the size and height of a multisize pattern.
    static McpToolResult setSize(const QJsonObject &arguments);

    /// Tool `set_measurement`: changes one value in the measurement file as one undo step.
    static McpToolResult setMeasurement(const QJsonObject &arguments);

    /// Tool `open_pattern`: opens a pattern file into an empty window, after the user allowed it.
    static McpToolResult openPattern(const QJsonObject &arguments);

    /// Tool `save_pattern`: saves the pattern to its file or to a new path, after the user allowed it.
    static McpToolResult savePattern(const QJsonObject &arguments);

    /// Tool `delete_piece`: deletes a piece as one undo step.
    static McpToolResult deletePiece(const QJsonObject &arguments);

    /// Tool `set_variable`: creates or changes a custom variable (increment) as one undo step.
    static McpToolResult setVariable(const QJsonObject &arguments);

    /// Tool `delete_variable`: deletes an unused custom variable as one undo step.
    static McpToolResult deleteVariable(const QJsonObject &arguments);

    /// Tool `update_object`: changes properties of a point or line of the active draft block as one undo step.
    static McpToolResult updateObject(const QJsonObject &arguments);

    /// Tool `delete_object`: deletes one unused object of the active draft block as one undo step.
    static McpToolResult deleteObject(const QJsonObject &arguments);

    /// Tools `undo` and `redo`: steps on the application's undo stack.
    static McpToolResult undoRedo(const QJsonObject &arguments, bool undo);
};

#endif // PATTERN_EDITOR_H
