//---------------------------------------------------------------------------------------------------------------------
//  @file   tst_layout_model.h
//
//  @brief  Tests of LayoutModel.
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

#ifndef TST_LAYOUT_MODEL_H
#define TST_LAYOUT_MODEL_H

#include <QObject>

class TST_LayoutModel : public QObject
{
    Q_OBJECT
public:
    explicit TST_LayoutModel(QObject *parent = nullptr);

private slots:
    void placementRoundTrip_data() const;
    void placementRoundTrip() const;
    void placementSurvivesShapeChange() const;
    void unplacedPieces() const;
    void matchesAutoplacer_data() const;
    void matchesAutoplacer() const;
    void editOperations() const;
    void autoCropReachesMovedPieces() const;
    void editorDragAndUndo() const;
    void editorKeys() const;
    void editorRotationHandle() const;
    void layoutFileRoundTrip() const;
    void layoutFileProblems_data() const;
    void layoutFileProblems() const;
    void savedPiecesAreMatchedById() const;
    void overlapAndOffSheet() const;
    void autoplacerResultHasNoProblems_data() const;
    void autoplacerResultHasNoProblems() const;
    void snapping() const;
    void editorMarksProblems() const;
    void editorDragSnaps() const;
    void editorRespectsFlippingAndGrain() const;
    void sheetsAndTray() const;
    void lockedPiecesStay() const;
    void arrangeAroundLocked_data() const;
    void arrangeAroundLocked() const;
    void alignAndDistribute() const;
    void patternChangeKeepsPlacements() const;
    void panel() const;
};

#endif // TST_LAYOUT_MODEL_H
