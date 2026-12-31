//---------------------------------------------------------------------------------------------------------------------
//  @file   tst_layout_model.cpp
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

#include "tst_layout_model.h"

#include <QGraphicsItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QtTest>

#include "../vlayout/layout_check.h"
#include "../vlayout/layout_file.h"
#include "../vlayout/layout_model.h"
#include "../vlayout/vlayoutgenerator.h"
#include "../vmisc/def.h"
#include "../vlayout/layout_packer.h"
#include "../vwidgets/layout_editor.h"
#include "../vwidgets/layout_panel.h"
#include "../vwidgets/vmaingraphicsview.h"

namespace
{
//---------------------------------------------------------------------------------------------------------------------
// An L shape, so that no rotation or mirroring maps it onto itself.
VLayoutPiece makePiece(quint32 id, qreal width, qreal height)
{
    VLayoutPiece piece;
    piece.setId(id);
    piece.SetName(QString("piece %1").arg(id));
    piece.setMainPathPoints({QPointF(10, 20), QPointF(10 + width, 20), QPointF(10 + width, 20 + height / 2),
                             QPointF(10 + width / 2, 20 + height / 2), QPointF(10 + width / 2, 20 + height),
                             QPointF(10, 20 + height)});
    return piece;
}

//---------------------------------------------------------------------------------------------------------------------
bool samePoints(const QVector<QPointF> &actual, const QVector<QPointF> &expected)
{
    if (actual.size() != expected.size())
    {
        return false;
    }

    for (int i = 0; i < actual.size(); ++i)
    {
        if (QLineF(actual.at(i), expected.at(i)).length() > 1e-6)
        {
            return false;
        }
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
QRectF boundingRectOf(const QList<QGraphicsItem *> &items)
{
    QGraphicsScene scene; // Takes ownership of the items.
    for (QGraphicsItem *item : items)
    {
        scene.addItem(item);
    }
    return scene.itemsBoundingRect();
}

//---------------------------------------------------------------------------------------------------------------------
LayoutModel twoPieces()
{
    VLayoutPiece first = makePiece(1, 100, 200);
    first.Translate(50, 50);
    VLayoutPiece second = makePiece(2, 100, 200);
    second.Translate(300, 50);
    return LayoutModel::fromArrangement({QSize(600, 700)}, {{first, second}}, {first, second});
}

//---------------------------------------------------------------------------------------------------------------------
// A view that shows the only sheet of an editor at 1:1.
struct EditorView
{
    explicit EditorView(LayoutEditor &editor)
        : scene(editor.scene(0))
    {
        view.resize(800, 900);
        view.setScene(scene);
        view.show();
        view.centerOn(300, 350);
    }

    QPoint at(const QPointF &scenePoint) const { return view.mapFromScene(scenePoint); }

    void send(QEvent::Type type, const QPoint &pos, Qt::MouseButton button, Qt::MouseButtons buttons)
    {
        QMouseEvent event(type, pos, view.viewport()->mapToGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &event);
    }

    void drag(const QPoint &from, const QPoint &to)
    {
        send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        send(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    }

    VMainGraphicsView  view{};
    LayoutEditorScene *scene;
};

//---------------------------------------------------------------------------------------------------------------------
bool samePoint(const QPointF &actual, const QPointF &expected)
{
    return QLineF(actual, expected).length() < 1e-6;
}
}

//---------------------------------------------------------------------------------------------------------------------
TST_LayoutModel::TST_LayoutModel(QObject *parent)
    : QObject(parent)
{
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::placementRoundTrip_data() const
{
    QTest::addColumn<qreal>("angle");
    QTest::addColumn<bool>("mirrored");

    for (const qreal angle : {0.0, 33.0, 90.0, 180.0, 271.5})
    {
        QTest::addRow("%g", angle) << angle << false;
        QTest::addRow("%g mirrored", angle) << angle << true;
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::placementRoundTrip() const
{
    QFETCH(qreal, angle);
    QFETCH(bool, mirrored);

    // Placed the way the autoplacer does it.
    VLayoutPiece piece = makePiece(7, 100, 200);
    piece.Translate(300, 400);
    piece.Rotate(QPointF(50, 60), angle);
    if (mirrored)
    {
        piece.Mirror(QLineF(0, 0, 500, 120));
    }

    const LayoutPlacement placement = LayoutModel::placementOf(piece);
    QCOMPARE(placement.pieceId, 7u);
    QCOMPARE(placement.mirrored, mirrored);

    VLayoutPiece source = makePiece(7, 100, 200);
    const VLayoutPiece result = LayoutModel::applyPlacement(source, placement);
    QCOMPARE(result.isMirror(), mirrored);
    QVERIFY(samePoints(result.getContourPoints(), piece.getContourPoints()));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::placementSurvivesShapeChange() const
{
    LayoutPlacement placement;
    placement.center = QPointF(500, 600);
    placement.angle = 90;

    const VLayoutPiece bigger = LayoutModel::applyPlacement(makePiece(1, 140, 260), placement);

    QVERIFY(QLineF(bigger.pieceBoundingRect().center(), placement.center).length() < 1e-6);
    QCOMPARE(qRound(bigger.pieceBoundingRect().width()), 260);
    QCOMPARE(qRound(bigger.pieceBoundingRect().height()), 140);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::unplacedPieces() const
{
    const VLayoutPiece first = makePiece(1, 100, 200);
    const VLayoutPiece second = makePiece(2, 100, 200);

    LayoutModel model = LayoutModel::fromArrangement({QSize(1000, 1000)}, {{second}}, {first, second});
    QCOMPARE(model.unplacedPieces(), QVector<quint32>{1});
    QCOMPARE(model.sheets().size(), 1);
    QCOMPARE(model.sheets().first().placements.first().pieceId, 2u);

    model.clear();
    QVERIFY(model.sheets().isEmpty());
    QVERIFY(model.unplacedPieces().isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::matchesAutoplacer_data() const
{
    QTest::addColumn<bool>("autoCrop");
    QTest::addColumn<bool>("unitePages");

    QTest::newRow("plain") << false << false;
    QTest::newRow("auto crop") << true << false;
    QTest::newRow("unite pages") << false << true;
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::matchesAutoplacer() const
{
    QFETCH(bool, autoCrop);
    QFETCH(bool, unitePages);

    QVector<VLayoutPiece> input;
    for (quint32 id = 1; id <= 6; ++id)
    {
        input.append(makePiece(id, 150 + 20 * id, 350 - 20 * id));
    }

    VLayoutGenerator generator;
    generator.setPieces(input);
    generator.setLayoutGap(5);
    generator.SetPaperWidth(600);
    generator.SetPaperHeight(700);
    generator.SetShift(50);
    generator.SetRotate(true);
    generator.SetRotationIncrease(90);
    generator.SetAutoCrop(autoCrop);
    generator.SetUnitePages(unitePages);
    generator.Generate();
    QCOMPARE(generator.State(), LayoutErrors::NoError);

    const QVector<QVector<VLayoutPiece>> expected = generator.getAllPieces();
    const LayoutModel model = LayoutModel::fromArrangement(generator.getSheetSizes(), expected, input);
    const QVector<QVector<VLayoutPiece>> actual = model.pieces();

    QVERIFY(model.unplacedPieces().isEmpty());
    QCOMPARE(actual.size(), expected.size());
    for (int sheet = 0; sheet < actual.size(); ++sheet)
    {
        QCOMPARE(actual.at(sheet).size(), expected.at(sheet).size());
        for (int i = 0; i < actual.at(sheet).size(); ++i)
        {
            const VLayoutPiece &result = actual.at(sheet).at(i);
            const VLayoutPiece &original = expected.at(sheet).at(i);
            QCOMPARE(result.getId(), original.getId());
            QVERIFY(samePoints(result.getContourPoints(), original.getContourPoints()));
            QVERIFY(samePoints(result.getLayoutAllowancePoints(), original.getLayoutAllowancePoints()));
        }
    }

    const QList<QGraphicsItem *> papers = model.paperItems(autoCrop, false);
    const QList<QGraphicsItem *> expectedPapers = generator.GetPapersItems();
    QCOMPARE(papers.size(), expectedPapers.size());
    for (int i = 0; i < papers.size(); ++i)
    {
        QCOMPARE(static_cast<QGraphicsRectItem *>(papers.at(i))->rect(),
                 static_cast<QGraphicsRectItem *>(expectedPapers.at(i))->rect());
    }
    qDeleteAll(papers);
    qDeleteAll(expectedPapers);

    const QList<QList<QGraphicsItem *>> items = model.pieceItems(false);
    const QList<QList<QGraphicsItem *>> expectedItems = generator.getAllPieceItems();
    QCOMPARE(items.size(), expectedItems.size());
    for (int i = 0; i < items.size(); ++i)
    {
        const QRectF rect = boundingRectOf(items.at(i));
        const QRectF expectedRect = boundingRectOf(expectedItems.at(i));
        QVERIFY(samePoints({rect.topLeft(), rect.bottomRight()},
                           {expectedRect.topLeft(), expectedRect.bottomRight()}));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::editOperations() const
{
    LayoutPlacement placement;
    placement.pieceId = 1;
    placement.center = QPointF(100, 150);
    placement.angle = 30;

    QVERIFY(samePoint(LayoutModel::translated(placement, QPointF(5, -5)).center, QPointF(105, 145)));

    // Turning and flipping the placement must match turning and flipping the drawn piece.
    const QPointF pivot(200, 300);
    const VLayoutPiece source = makePiece(1, 100, 200);
    const QVector<QPointF> before = LayoutModel::applyPlacement(source, placement).getContourPoints();

    QTransform turn;
    turn.translate(pivot.x(), pivot.y());
    turn.rotate(90);
    turn.translate(-pivot.x(), -pivot.y());
    const VLayoutPiece turned = LayoutModel::applyPlacement(source, LayoutModel::rotated(placement, 90, pivot));
    QVERIFY(samePoints(turned.getContourPoints(), turn.map(QPolygonF(before))));

    QTransform flip;
    flip.translate(pivot.x(), 0);
    flip.scale(-1, 1);
    flip.translate(-pivot.x(), 0);
    const VLayoutPiece flipped = LayoutModel::applyPlacement(source, LayoutModel::flipped(placement, pivot.x()));
    QVector<QPointF> expected = flip.map(QPolygonF(before));
    std::reverse(expected.begin(), expected.end()); // A mirrored piece lists its points the other way round.
    QVERIFY(samePoints(flipped.getContourPoints(), expected));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::autoCropReachesMovedPieces() const
{
    LayoutModel model = twoPieces();
    model.setPlacement(LayoutModel::translated(model.placement(1), QPointF(0, 300)));

    const QList<QGraphicsItem *> papers = model.paperItems(true, false);
    const qreal bottom = model.placedPiece(1).pieceBoundingRect().bottom();
    QVERIFY(static_cast<QGraphicsRectItem *>(papers.first())->rect().bottom() >= bottom);
    qDeleteAll(papers);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::editorDragAndUndo() const
{
    LayoutModel model = twoPieces();
    LayoutEditor editor(&model);
    EditorView view(editor);
    QSignalSpy changed(&editor, &LayoutEditor::changed);

    const QPointF start = model.placement(1).center;
    const QPointF other = model.placement(2).center;
    const QPoint grab = view.at(QPointF(80, 100));

    view.drag(grab, grab + QPoint(40, 30));
    QVERIFY(samePoint(model.placement(1).center, start + QPointF(40, 30)));
    QVERIFY(samePoint(model.placement(2).center, other));
    QCOMPARE(changed.count(), 1);
    QVERIFY(view.scene->pieceItem(1)->pos().isNull());

    editor.undoStack()->undo();
    QVERIFY(samePoint(model.placement(1).center, start));
    editor.undoStack()->redo();
    QVERIFY(samePoint(model.placement(1).center, start + QPointF(40, 30)));

    // A click without a drag is not an edit.
    view.drag(view.at(QPointF(330, 100)), view.at(QPointF(330, 100)));
    QCOMPARE(editor.undoStack()->count(), 1);
    QCOMPARE(view.scene->selectedPieces().size(), 1);

    // All selected pieces move together.
    view.scene->pieceItem(1)->setSelected(true);
    view.scene->pieceItem(2)->setSelected(true);
    view.drag(view.at(QPointF(330, 100)), view.at(QPointF(330, 120)));
    QVERIFY(samePoint(model.placement(1).center, start + QPointF(40, 50)));
    QVERIFY(samePoint(model.placement(2).center, other + QPointF(0, 20)));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::editorKeys() const
{
    LayoutModel model = twoPieces();
    LayoutEditor editor(&model);
    EditorView view(editor);
    view.scene->pieceItem(1)->setSelected(true);

    const QPointF start = model.placement(1).center;

    QTest::keyClick(&view.view, Qt::Key_Right);
    QVERIFY(samePoint(model.placement(1).center, start + QPointF(ToPixel(1, Unit::Mm), 0)));
    QTest::keyClick(&view.view, Qt::Key_Down, Qt::ShiftModifier);
    QVERIFY(samePoint(model.placement(1).center,
                      start + QPointF(ToPixel(1, Unit::Mm), ToPixel(10, Unit::Mm))));

    QTest::keyClick(&view.view, Qt::Key_R);
    QCOMPARE(model.placement(1).angle, 90.0);
    QTest::keyClick(&view.view, Qt::Key_R, Qt::ShiftModifier);
    QCOMPARE(model.placement(1).angle, 0.0);
    QTest::keyClick(&view.view, Qt::Key_M);
    QVERIFY(model.placement(1).mirrored);

    QTest::keyClick(&view.view, Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(!model.placement(1).mirrored);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::editorRotationHandle() const
{
    LayoutModel model = twoPieces();
    LayoutEditor editor(&model);
    EditorView view(editor);

    QVERIFY(!view.scene->rotationHandle()->isVisible());
    view.scene->pieceItem(1)->setSelected(true);
    QVERIFY(view.scene->rotationHandle()->isVisible());

    const QPointF center = model.placement(1).center;
    const QPoint handle = view.at(view.scene->rotationHandle()->pos()) + QPoint(0, -27);
    const QPoint pivot = view.at(center);

    // Drag the handle from above the piece to its right.
    view.drag(handle, pivot + QPoint(pivot.y() - handle.y(), 0));
    QVERIFY(qAbs(model.placement(1).angle - 90) < 1);
    QVERIFY(samePoint(model.placement(1).center, center));
    QCOMPARE(editor.undoStack()->count(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::layoutFileRoundTrip() const
{
    QTemporaryDir dir;
    const QString path = layout_file::pathFor(dir.filePath("shirt.v2.sm2d"));
    QCOMPARE(path, dir.filePath("shirt.v2.sm2dlayout"));

    LayoutModel model = twoPieces();
    model.setPlacement(LayoutModel::rotated(model.placement(1), 33.5, QPointF(10, 20)));
    model.setPlacement(LayoutModel::flipped(model.placement(2), 250));

    LayoutDocument document;
    document.paperSize = QSizeF(600, 700);
    document.margins = QMarginsF(1, 2, 3, 4);
    document.ignoreMargins = true;
    document.gap = 7.5;
    document.autoCrop = true;
    document.sheets = model.sheets();

    QString error;
    QVERIFY2(layout_file::write(path, document, error), qUtf8Printable(error));

    LayoutDocument loaded;
    QCOMPARE(layout_file::read(path, loaded), layout_file::Status::Ok);
    QCOMPARE(loaded.paperSize, document.paperSize);
    QCOMPARE(loaded.margins, document.margins);
    QCOMPARE(loaded.ignoreMargins, true);
    QCOMPARE(loaded.gap, 7.5);
    QCOMPARE(loaded.autoCrop, true);
    QCOMPARE(loaded.unitePages, false);
    QCOMPARE(loaded.sheets.size(), 1);
    QCOMPARE(loaded.sheets.first().size, QSize(600, 700));

    const LayoutModel restored = LayoutModel::fromSaved(loaded.sheets,
                                                        {makePiece(1, 100, 200), makePiece(2, 100, 200)}, 7.5);
    for (const quint32 id : {1u, 2u})
    {
        QVERIFY(samePoints(restored.placedPiece(id).getContourPoints(), model.placedPiece(id).getContourPoints()));
        QCOMPARE(restored.placedPiece(id).isMirror(), model.placedPiece(id).isMirror());
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::layoutFileProblems_data() const
{
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<int>("status");

    const int damaged = static_cast<int>(layout_file::Status::Damaged);
    QTest::newRow("empty") << QByteArray() << damaged;
    QTest::newRow("not json") << QByteArray("<layout/>") << damaged;
    QTest::newRow("other format") << QByteArray(R"({"format":"x","version":1})") << damaged;
    QTest::newRow("incomplete") << QByteArray(R"({"format":"seamly2dlayout","version":1})") << damaged;
    QTest::newRow("newer") << QByteArray(R"({"format":"seamly2dlayout","version":2})")
                           << static_cast<int>(layout_file::Status::Newer);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::layoutFileProblems() const
{
    QFETCH(QByteArray, content);
    QFETCH(int, status);

    QTemporaryDir dir;
    const QString path = dir.filePath("broken.sm2dlayout");
    LayoutDocument document;
    QCOMPARE(layout_file::read(path, document), layout_file::Status::Missing);

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
    file.close();

    QCOMPARE(static_cast<int>(layout_file::read(path, document)), status);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::savedPiecesAreMatchedById() const
{
    const QVector<LayoutSheet> saved = twoPieces().sheets();

    // Piece 2 was deleted from the pattern, and 3 and 4 are new.
    LayoutModel model = LayoutModel::fromSaved(saved, {makePiece(4, 400, 500), makePiece(1, 100, 200),
                                                       makePiece(3, 400, 500)}, 5);
    QCOMPARE(model.sheets().size(), 1);
    QCOMPARE(model.sheets().first().placements.size(), 1);
    QCOMPARE(model.placement(1).center, saved.first().placements.first().center);
    QCOMPARE(model.unplacedPieces(), (QVector<quint32>{4, 3}));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::overlapAndOffSheet() const
{
    const auto at = [](quint32 id, qreal x, qreal y, qreal gap)
    {
        VLayoutPiece piece = makePiece(id, 100, 200);
        piece.setLayoutGap(gap);
        piece.SetLayoutAllowancePoints();
        LayoutPlacement placement;
        placement.pieceId = id;
        placement.center  = QPointF(x + 50, y + 100); // x and y are the upper left corner.
        return LayoutModel::applyPlacement(piece, placement);
    };
    const QSize sheet(600, 700);

    // Touching pieces and pieces at the edge are fine.
    layout_check::Problems problems = layout_check::check({at(1, 0, 0, 0), at(2, 100, 0, 0)}, sheet);
    QVERIFY(problems.pieces().isEmpty());

    problems = layout_check::check({at(1, 0, 0, 0), at(2, 90, 0, 0), at(3, 300, 0, 0)}, sheet);
    QCOMPARE(problems.overlapping, QSet<quint32>({1, 2}));
    QVERIFY(problems.offSheet.isEmpty());

    // The second piece lies in the notch of the L: the bounding rects overlap, the pieces don't.
    problems = layout_check::check({at(1, 0, 0, 0), at(2, 50, 100, 0)}, sheet);
    QVERIFY(problems.pieces().isEmpty());

    problems = layout_check::check({at(1, -5, 0, 0), at(2, 300, 505, 0)}, sheet);
    QCOMPARE(problems.offSheet, QSet<quint32>({1, 2}));

    // One piece inside another, and two in exactly the same place.
    QCOMPARE(layout_check::check({at(1, 0, 0, 0), at(2, 0, 0, 0)}, sheet).overlapping.size(), 2);

    // With a gap of 5 each piece is enlarged by 5, so they have to be 10 apart. The sheet edge needs no gap.
    QCOMPARE(layout_check::check({at(1, 0, 0, 5), at(2, 108, 0, 5)}, sheet).overlapping.size(), 2);
    QVERIFY(layout_check::check({at(1, 0, 0, 5), at(2, 111, 0, 5)}, sheet).pieces().isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::autoplacerResultHasNoProblems_data() const
{
    QTest::addColumn<qreal>("gap");
    QTest::addColumn<int>("increment");
    QTest::newRow("small gap, 90 degrees") << 2.0 << 90;
    QTest::newRow("larger gap, 45 degrees") << 12.0 << 45;
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::autoplacerResultHasNoProblems() const
{
    QFETCH(qreal, gap);
    QFETCH(int, increment);

    QVector<VLayoutPiece> input;
    for (quint32 id = 1; id <= 6; ++id)
    {
        input.append(makePiece(id, 150 + 20 * id, 350 - 20 * id));
    }

    VLayoutGenerator generator;
    generator.setPieces(input);
    generator.setLayoutGap(gap);
    generator.SetPaperWidth(600);
    generator.SetPaperHeight(700);
    generator.SetShift(50);
    generator.SetRotate(true);
    generator.SetRotationIncrease(increment);
    generator.Generate();
    QCOMPARE(generator.State(), LayoutErrors::NoError);

    const LayoutModel model = LayoutModel::fromArrangement(generator.getSheetSizes(), generator.getAllPieces(), input);
    for (int sheet = 0; sheet < model.sheets().size(); ++sheet)
    {
        const layout_check::Problems problems = layout_check::check(model.pieces().at(sheet),
                                                                    model.sheets().at(sheet).size);
        QVERIFY(problems.overlapping.isEmpty());
        QVERIFY(problems.offSheet.isEmpty());
    }
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::snapping() const
{
    const QSize sheet(600, 700);
    const auto bounds = [](qreal x, qreal y)
    {
        return layout_check::Bounds{QRectF(x, y, 100, 100), QRectF(x - 5, y - 5, 110, 110)};
    };

    // To the edges of the sheet, with the outline.
    QCOMPARE(layout_check::snapOffset(bounds(3, 597), {}, sheet, 8), QPointF(-3, 3));
    QCOMPARE(layout_check::snapOffset(bounds(20, 300), {}, sheet, 8), QPointF(0, 0));

    // Beside a neighbor with the gap between them, and in line with it.
    QCOMPARE(layout_check::snapOffset(bounds(313, 203), {bounds(200, 200)}, sheet, 8), QPointF(-3, -3));
    // A piece far away does not attract.
    QCOMPARE(layout_check::snapOffset(bounds(203, 450), {bounds(200, 200)}, sheet, 8), QPointF(0, 0));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::editorMarksProblems() const
{
    LayoutModel model = twoPieces();
    LayoutEditor editor(&model);
    QCOMPARE(editor.problemCount(), 0);
    QVERIFY(!editor.scene(0)->pieceItem(1)->hasProblem());

    editor.change({LayoutModel::translated(model.placement(2), QPointF(-200, 0))}, "move");
    QCOMPARE(editor.problemCount(), 2);
    QVERIFY(editor.scene(0)->pieceItem(1)->hasProblem());
    QVERIFY(editor.scene(0)->pieceItem(2)->hasProblem());

    editor.undoStack()->undo();
    QCOMPARE(editor.problemCount(), 0);
    QVERIFY(!editor.scene(0)->pieceItem(1)->hasProblem());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::editorDragSnaps() const
{
    LayoutModel model = twoPieces();
    LayoutEditor editor(&model);
    EditorView view(editor);

    // The first piece starts at 60, 70. Dropping it 3 pixels short of the left edge puts it on the edge.
    const QPointF start(80, 90);
    view.drag(view.at(start), view.at(start + QPointF(-57, 100)));
    QVERIFY(qAbs(editor.scene(0)->pieceItem(1)->bounds().outline.left()) < 1e-6);

    editor.undoStack()->undo();
    editor.setSnapping(false);
    view.drag(view.at(start), view.at(start + QPointF(-57, 100)));
    QVERIFY(qAbs(editor.scene(0)->pieceItem(1)->bounds().outline.left() - 3) < 1.1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::editorRespectsFlippingAndGrain() const
{
    VLayoutPiece piece = makePiece(1, 100, 200);
    piece.SetForbidFlipping(true);
    LayoutModel model = LayoutModel::fromArrangement({QSize(600, 700)}, {{piece}}, {piece});
    LayoutEditor editor(&model);
    LayoutEditorScene *scene = editor.scene(0);
    scene->pieceItem(1)->setSelected(true);

    QVERIFY(!scene->canFlipSelected());
    scene->flipSelected();
    QCOMPARE(editor.undoStack()->count(), 0);

    QSignalSpy options(&editor, &LayoutEditor::optionsChanged);
    editor.setKeepGrain(true);
    QCOMPARE(options.count(), 1);
    scene->rotateSelected(90);
    scene->rotateSelected(33);
    QCOMPARE(editor.undoStack()->count(), 0);
    scene->rotateSelected(180);
    QCOMPARE(editor.undoStack()->count(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::sheetsAndTray() const
{
    LayoutModel model = twoPieces();
    LayoutEditor editor(&model);

    QVERIFY(!editor.canRemoveSheet(0));
    editor.addSheet(0);
    QCOMPARE(editor.sheetCount(), 2);
    QCOMPARE(model.sheets().at(1).size, QSize(600, 700));

    editor.moveToSheet({1}, 1);
    QCOMPARE(model.sheetOf(1), 1);
    QVERIFY(editor.scene(0)->pieceItem(1) == nullptr);
    QVERIFY(editor.scene(1)->pieceItem(1) != nullptr);

    editor.moveToTray({2});
    QCOMPARE(model.state().unplaced, QVector<quint32>{2});
    QVERIFY(editor.scene(0)->pieceItem(2) == nullptr);

    editor.placeAt(2, 0, QPointF(300, 300));
    QCOMPARE(model.sheetOf(2), 0);
    QCOMPARE(model.placement(2).center, QPointF(300, 300));
    QVERIFY(model.state().unplaced.isEmpty());

    editor.removeSheet(1);
    QCOMPARE(editor.sheetCount(), 1);
    QCOMPARE(model.state().unplaced, QVector<quint32>{1});

    // Everything can be undone.
    while (editor.undoStack()->canUndo())
    {
        editor.undoStack()->undo();
    }
    QCOMPARE(editor.sheetCount(), 1);
    QCOMPARE(model.sheetOf(1), 0);
    QCOMPARE(model.sheetOf(2), 0);
    QVERIFY(editor.scene(0)->pieceItem(1) != nullptr);

    // A new sheet, made by moving to it.
    editor.moveToSheet({1, 2}, 1);
    QCOMPARE(editor.sheetCount(), 2);
    QCOMPARE(editor.problemCount(), 0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::lockedPiecesStay() const
{
    LayoutModel model = twoPieces();
    LayoutEditor editor(&model);
    editor.addSheet(0);
    editor.setLocked({1}, true);
    LayoutEditorScene *scene = editor.scene(0);
    QVERIFY(scene->pieceItem(1)->isLocked());
    QVERIFY(!(scene->pieceItem(1)->flags() & QGraphicsItem::ItemIsMovable));
    QVERIFY(!editor.canRemoveSheet(0));
    QVERIFY(editor.canRemoveSheet(1));

    const QPointF locked = model.placement(1).center;
    const QPointF free = model.placement(2).center;
    scene->pieceItem(1)->setSelected(true);
    scene->pieceItem(2)->setSelected(true);
    scene->moveSelected(QPointF(10, 10));
    QCOMPARE(model.placement(1).center, locked);
    QCOMPARE(model.placement(2).center, free + QPointF(10, 10));

    editor.moveToTray({1, 2});
    QCOMPARE(model.sheetOf(1), 0);
    QCOMPARE(model.sheetOf(2), -1);

    editor.setLocked({1}, false);
    QVERIFY(!scene->pieceItem(1)->isLocked());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::arrangeAroundLocked_data() const
{
    QTest::addColumn<qreal>("gap");
    QTest::addColumn<bool>("keepGrain");
    QTest::newRow("no gap") << 0.0 << false;
    QTest::newRow("gap") << 8.0 << false;
    QTest::newRow("gap, grain kept") << 8.0 << true;
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::arrangeAroundLocked() const
{
    QFETCH(qreal, gap);
    QFETCH(bool, keepGrain);

    QVector<VLayoutPiece> input;
    for (quint32 id = 1; id <= 9; ++id)
    {
        input.append(makePiece(id, 100 + 15 * id, 260 - 15 * id));
    }
    LayoutModel model = LayoutModel::fromSaved({LayoutSheet{QSize(400, 500), {}}}, input, gap);
    model.setKeepGrain(keepGrain);
    LayoutEditor editor(&model);

    // One locked piece in the middle of the sheet.
    editor.placeAt(5, 0, QPointF(200, 250));
    editor.setLocked({5}, true);
    editor.arrangeUnlocked();

    QVERIFY(model.state().unplaced.isEmpty());
    QCOMPARE(model.sheetOf(5), 0);
    QCOMPARE(model.placement(5).center, QPointF(200, 250));
    QVERIFY(model.sheets().size() > 1); // They can't all fit on one.
    QCOMPARE(editor.problemCount(), 0);
    if (keepGrain)
    {
        for (quint32 id = 1; id <= 9; ++id)
        {
            const qreal angle = qAbs(model.placement(id).angle);
            QVERIFY(qFuzzyIsNull(angle) || qFuzzyCompare(angle, 180.0));
        }
    }

    // A second run changes nothing but the order in which it works, and needs no more sheets.
    const int sheets = model.sheets().size();
    editor.arrangeUnlocked();
    QCOMPARE(model.sheets().size(), sheets);

    // A piece that fits nowhere stays in the tray.
    LayoutModel tooBig = LayoutModel::fromSaved({LayoutSheet{QSize(600, 700), {}}}, {makePiece(1, 800, 900)}, gap);
    const LayoutState state = layout_packer::arrange(tooBig, {1}, -1, true);
    QCOMPARE(state.unplaced, QVector<quint32>{1});
    QCOMPARE(state.sheets.size(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::alignAndDistribute() const
{
    const QVector<VLayoutPiece> input{makePiece(1, 100, 100), makePiece(2, 60, 100), makePiece(3, 100, 100)};
    LayoutModel model = LayoutModel::fromSaved({LayoutSheet{QSize(900, 700), {}}}, input, 0);
    LayoutEditor editor(&model);
    editor.placeAt(1, 0, QPointF(100, 100));
    editor.placeAt(2, 0, QPointF(200, 220));
    editor.placeAt(3, 0, QPointF(600, 340));
    LayoutEditorScene *scene = editor.scene(0);
    for (quint32 id = 1; id <= 3; ++id)
    {
        scene->pieceItem(id)->setSelected(true);
    }
    const auto rect = [scene](quint32 id) { return scene->pieceItem(id)->bounds().outline; };

    scene->distributeSelected(Qt::Horizontal);
    QCOMPARE(rect(2).left() - rect(1).right(), rect(3).left() - rect(2).right());
    QCOMPARE(model.placement(1).center, QPointF(100, 100));
    QCOMPARE(model.placement(3).center, QPointF(600, 340));

    scene->alignSelected(Qt::AlignTop);
    QCOMPARE(rect(2).top(), rect(1).top());
    QCOMPARE(rect(3).top(), rect(1).top());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::patternChangeKeepsPlacements() const
{
    LayoutModel model = twoPieces();
    const QPointF center = model.placement(1).center;

    // Nothing has changed.
    QVERIFY(!model.updatePieces({makePiece(1, 100, 200), makePiece(2, 100, 200)}, 0));
    QCOMPARE(model.placement(1).center, center);

    // Piece 1 has grown, 2 was deleted and 3 is new.
    QVERIFY(model.updatePieces({makePiece(1, 150, 200), makePiece(3, 100, 100)}, 0));
    QCOMPARE(model.placement(1).center, center);
    QCOMPARE(model.placedPiece(1).pieceBoundingRect().width(), 150.0);
    QCOMPARE(model.sheetOf(2), -1);
    QCOMPARE(model.state().unplaced, QVector<quint32>{3});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_LayoutModel::panel() const
{
    LayoutModel model = twoPieces();
    LayoutEditor editor(&model);
    QListWidget sheets;
    sheets.addItem("1");
    sheets.setCurrentRow(0);
    LayoutPanel panel(&sheets);
    QVERIFY(!panel.isEnabled());
    panel.setEditor(&editor);
    QVERIFY(panel.isEnabled());
    QCOMPARE(panel.tray()->count(), 0);
    QVERIFY(panel.usageText().contains('%'));
    QVERIFY(!panel.removeSheetButton()->isEnabled());

    editor.moveToTray({1});
    QCOMPARE(panel.tray()->count(), 1);
    QCOMPARE(panel.tray()->item(0)->text(), QString("piece 1"));

    emit panel.tray()->itemDoubleClicked(panel.tray()->item(0));
    QCOMPARE(panel.tray()->count(), 0);
    QCOMPARE(model.sheetOf(1), 0);
    QCOMPARE(editor.problemCount(), 0);

    panel.addSheetButton()->click();
    QCOMPARE(editor.sheetCount(), 2);

    // Pieces dropped onto the tray.
    panel.show();
    editor.droppedOutside({2}, panel.tray()->mapToGlobal(QPoint(5, 5)));
    QCOMPARE(model.sheetOf(2), -1);
}
