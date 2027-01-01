/***************************************************************************
 **  @file   mainwindowsnogui.h
 **  @author Douglas S Caskey
 **  @date   Dec 31, 2022
 **
 **  @copyright
 **  Copyright (C) 2017 - 2022 Seamly, LLC
 **  https://github.com/fashionfreedom/seamly2d
 **
 **  @brief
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
 **  along with Seamly2D. if not, see <http://www.gnu.org/licenses/>.
 **************************************************************************/

/************************************************************************
 **
 **  @file   mainwindowsnogui.h
 **  @author Roman Telezhynskyi <dismine(at)gmail.com>
 **  @date   12 5, 2015
 **
 **  @brief
 **  @copyright
 **  This source code is part of the Valentina project, a pattern making
 **  program, whose allow create and modeling patterns of clothing.
 **  Copyright (C) 2015 Valentina project
 **  <https://bitbucket.org/dismine/valentina> All Rights Reserved.
 **
 **  Valentina is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Valentina is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Valentina.  If not, see <http://www.gnu.org/licenses/>.
 **
 *************************************************************************/

#ifndef MAINWINDOWSNOGUI_H
#define MAINWINDOWSNOGUI_H

#include <QMainWindow>
#include <QPrinter>
#include <QToolButton>

#include "../vlayout/layout_file.h"
#include "../vlayout/layout_model.h"
#include "../vlayout/vlayoutpiece.h"
#include "xml/vpattern.h"
#include "dialogs/export_layout_dialog.h"
#include "../vlayout/vlayoutgenerator.h"
#include "../vwidgets/vabstractmainwindow.h"

class LayoutEditor;
class PatternEditor;

class QGraphicsScene;
struct PosterData;
class QGraphicsRectItem;

class MainWindowsNoGUI : public VAbstractMainWindow
{
    Q_OBJECT
    friend class PatternEditor;   ///< The MCP tools edit the layout like the layout editor does.
public:
    explicit MainWindowsNoGUI(QWidget *parent = nullptr);
    virtual ~MainWindowsNoGUI() override;

public slots:
    void toolLayoutSettings(QToolButton *tButton, bool checked);
    void PrintPreviewOrigin();
    void PrintPreviewTiled();
    void PrintOrigin();
    void PrintTiled();
    void refreshLabels();
    void refreshGrainLines();
    void refreshSeamAllowances();
    void exportSVG(const QString &name, QGraphicsRectItem *paper, QGraphicsScene *scene)const;
    void exportSVG(const QString &name, QGraphicsRectItem *paper, const QList<QGraphicsItem *> &pieces)const;
    void exportPNG(const QString &name, QGraphicsScene *scene)const;
    void exportTIF(const QString &name, QGraphicsScene *scene)const;
    void exportJPG(const QString &name, QGraphicsScene *scene)const;
    void exportBMP(const QString &name, QGraphicsScene *scene)const;
    void exportPPM(const QString &name, QGraphicsScene *scene)const;
    void exportPDF(const QString &name, QGraphicsRectItem *paper, QGraphicsScene *scene, bool ignoreMargins,
                   const QMarginsF &margins)const;
    void exportEPS(const QString &name, QGraphicsRectItem *paper, QGraphicsScene *scene, bool ignoreMargins,
                   const QMarginsF &margins)const;
    void exportPS(const QString &name, QGraphicsRectItem *paper, QGraphicsScene *scene, bool ignoreMargins,
                  const QMarginsF &margins)const;

protected:
    QVector<VLayoutPiece> pieceList;
    LayoutModel           layoutModel; /** @brief layoutModel placement of the pieces on the layout sheets */
    LayoutEditor         *layoutEditor{nullptr}; /** @brief layoutEditor editor scenes of the sheets, GUI only */

    QGraphicsScene *currentScene;    /** @brief currentScene pointer to current scene. */
    QGraphicsScene *layout_scene; /** @brief pattern container with data (points, arcs, splines, spline paths, variables) */
    VContainer     *pattern;         /** @brief pattern container with data (points, arcs, splines, spline paths, variables) */
    VPattern       *doc;             /** @brief doc dom document container */

    QList<QGraphicsItem *>          papers;
    QList<QGraphicsItem *>          shadows;
    QList<QGraphicsScene *>         scenes;
    QList<QList<QGraphicsItem *>  > pieces;
    QVector<QVector<VLayoutPiece> > piecesOnLayout;

    QAction     *undoAction;
    QAction     *redoAction;
    QAction     *actionDockWidgetToolOptions;
    QAction     *actionDockWidgetGroups;
    QAction     *actionDockWidgetPieces;
    QAction     *actionDockWidgetLayouts;
    QAction     *actionDockWidgetToolbox;

    bool         isNoScaling;
    bool         isLayoutStale;
    bool         ignoreMargins;
    QMarginsF    margins;
    QSizeF       paperSize;

    static QVector<VLayoutPiece> preparePiecesForLayout(const QHash<quint32, VPiece> &pieces);

    void         ExportData(const QVector<VLayoutPiece> &pieceList, const ExportLayoutDialog &dialog);

    void         InitTempLayoutScene();
    virtual void CleanLayout()=0;
    virtual void PrepareSceneList()=0;
    virtual void updateSceneIcons() {}
    virtual void layoutModifiedChanged() {}
    virtual bool confirmLayoutOverwrite(const QString &path) { Q_UNUSED(path) return false; }

    bool                hasUnsavedLayout() const;
    /// Writes the layout next to the pattern. If none is loaded, the one of the previous pattern path is copied.
    bool                saveLayout(const QString &patternPath, const QString &previousPatternPath, QString &error);
    layout_file::Status loadLayout(const QString &patternPath, int &newPieces);
    void                forgetLayoutState();
    QIcon        ScenePreview(int i) const;
    bool         LayoutSettings(VLayoutGenerator& lGenerator);
    /// @brief Asks whether to go on if pieces of the edited layout overlap or leave their sheet.
    bool         confirmLayoutProblems();
    /// @brief Runs the autoplacer on all pieces for sheets of the given size, as a step that can be undone.
    void         arrangeAllPieces(const QSize &sheetSize);
    /// @brief Gives the layout the current shapes of the pieces in pieceList.
    /// @return the number of pieces that went to the tray because they are new.
    int          refreshLayoutPieces();
    int          ContinueIfLayoutStale();
    QString      FileName() const;
    void         setSizeHeightForIndividualM() const;

private slots:
    void         PrintPages (QPrinter *printer);
    void         ErrorConsoleMode(const LayoutErrors &state);

private:
    Q_DISABLE_COPY(MainWindowsNoGUI)

    bool         isTiled;
    bool         isAutoCrop;
    bool         isUnitePages;
    bool         m_textAsPaths{false};

    qreal        m_layoutGap{0};
    bool         m_layoutReplaced{false};  /** @brief the layout differs from the file, apart from undoable edits */
    bool         m_layoutProtected{false}; /** @brief the file couldn't be read, so ask before overwriting it */

    void         buildLayoutScenes();
    void         createLayoutEditor();

    QString      layoutPrinterName;

    static QList<QGraphicsItem *> CreateShadows(const QList<QGraphicsItem *> &papers);
    static QList<QGraphicsScene *> CreateScenes(const QList<QGraphicsItem *> &papers,
                                                const QList<QGraphicsItem *> &shadows,
                                                const QList<QList<QGraphicsItem *> > &pieces);



    void PdfTiledFile(const QString &name);

    void convertPdfToPs(const QStringList &params)const;
    void ObjFile(const QString &name, QGraphicsRectItem *paper, QGraphicsScene *scene)const;
    void FlatDxfFile(const QString &name, int version, bool binary, QGraphicsRectItem *paper, QGraphicsScene *scene,
                     const QList<QList<QGraphicsItem *> > &pieces)const;
    void AAMADxfFile(const QString &name, int version, bool binary, const QSize &size,
                     const QVector<VLayoutPiece> &pieces) const;

    void PreparePaper(int index) const;
    void RestorePaper(int index) const;

    void PrepareTextForDXF(const QString &placeholder, const QList<QList<QGraphicsItem *> > &pieces) const;
    void RestoreTextAfterDXF(const QString &placeholder, const QList<QList<QGraphicsItem *> > &pieces) const;

    void PrintPreview();
    void LayoutPrint();

    enum class PrintType : char {PrintPDF, PrintPreview, PrintNative};

    void SetPrinterSettings(QPrinter *printer, const PrintType &printType);
    bool IsLayoutGrayscale() const;
    QPageSize FindQPrinterPageSize(const QSizeF &size) const;

    bool isPagesUniform() const;
    bool IsPagesFit(const QSizeF &printPaper) const;

    void ExportScene(const ExportLayoutDialog &dialog,
                     const QList<QGraphicsScene *> &scenes,
                     const QList<QGraphicsItem *> &papers,
                     const QList<QGraphicsItem *> &shadows,
                     const QList<QList<QGraphicsItem *> > &pieces,
                     bool ignoreMargins, const QMarginsF &margins) const;

    void ExportApparelLayout(const ExportLayoutDialog &dialog, const QVector<VLayoutPiece> &pieces, const QString &name,
                             const QSize &size) const;

    void exportPiecesAsApparelLayout(const ExportLayoutDialog &dialog, QVector<VLayoutPiece> pieceList);

    void ExportFlatLayout(const ExportLayoutDialog &dialog,
                          const QList<QGraphicsScene *> &scenes,
                          const QList<QGraphicsItem *> &papers,
                          const QList<QGraphicsItem *> &shadows,
                          const QList<QList<QGraphicsItem *> > &pieces,
                          bool ignoreMargins, const QMarginsF &margins);

    void exportPiecesAsFlatLayout(const ExportLayoutDialog &dialog, const QVector<VLayoutPiece> &pieceList);
};

#endif // MAINWINDOWSNOGUI_H
