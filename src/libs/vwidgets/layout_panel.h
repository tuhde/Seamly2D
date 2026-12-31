//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_panel.h
//
//  @brief  The tray of unplaced pieces, the sheet and arrange buttons, and how much of a sheet is used.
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

#ifndef LAYOUT_PANEL_H
#define LAYOUT_PANEL_H

#include <QListWidget>
#include <QPointer>
#include <QWidget>

#include "layout_editor.h"

class QLabel;
class QPushButton;

/// @brief The pieces that lie on no sheet. They can be dragged onto a sheet.
class LayoutTray : public QListWidget
{
    Q_OBJECT
public:
    explicit LayoutTray(QWidget *parent = nullptr);

    quint32 pieceId(const QListWidgetItem *item) const;

protected:
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    virtual QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override;
#else
    virtual QMimeData *mimeData(const QList<QListWidgetItem *> items) const override;
#endif
    virtual QStringList mimeTypes() const override;

private:
    Q_DISABLE_COPY(LayoutTray)
};

/// @brief Shown below the list of sheets. That list's rows are the sheets of the editor.
class LayoutPanel : public QWidget
{
    Q_OBJECT
public:
    explicit LayoutPanel(QListWidget *sheetList, QWidget *parent = nullptr);

    /// @brief The editor to work on, or nullptr.
    void setEditor(LayoutEditor *editor);
    void refresh();
    /// @brief Takes pieces that were dragged out of the view to what they were dropped on: the tray or a sheet in
    /// the list.
    void dropPieces(const QVector<quint32> &pieces, const QPoint &screenPos);

    LayoutTray  *tray() const;
    QPushButton *addSheetButton() const;
    QPushButton *removeSheetButton() const;
    QPushButton *arrangeUnlockedButton() const;
    QString      usageText() const;

signals:
    /// @brief "Arrange all" is left to the application, which has the autoplacer's settings.
    void arrangeAllRequested();

private:
    Q_DISABLE_COPY(LayoutPanel)
    QPointer<LayoutEditor> m_editor{};
    QListWidget           *m_sheetList;
    LayoutTray            *m_tray{nullptr};
    QPushButton           *m_addSheet{nullptr};
    QPushButton           *m_removeSheet{nullptr};
    QPushButton           *m_arrangeAll{nullptr};
    QPushButton           *m_arrangeUnlocked{nullptr};
    QLabel                *m_usage{nullptr};

    int currentSheet() const;
};

#endif // LAYOUT_PANEL_H
