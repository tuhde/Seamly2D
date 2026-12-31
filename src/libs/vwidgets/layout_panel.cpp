//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_panel.cpp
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

#include "layout_panel.h"

#include <QGridLayout>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include "../vmisc/def.h"
#include "../vmisc/vabstractapplication.h"

namespace
{
const int trayIconSize = 48;

//---------------------------------------------------------------------------------------------------------------------
QIcon iconOf(const VLayoutPiece &piece)
{
    const QPolygonF outline = layout_check::outline(piece);
    const QRectF rect = outline.boundingRect();

    QPixmap pixmap(trayIconSize, trayIconSize);
    pixmap.fill(Qt::transparent);
    if (!rect.isEmpty())
    {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        const qreal scale = (trayIconSize - 4) / qMax(rect.width(), rect.height());
        painter.translate(trayIconSize / 2, trayIconSize / 2);
        painter.scale(scale, scale);
        painter.translate(-rect.center());
        QPen pen(Qt::black, 1);
        pen.setCosmetic(true);
        painter.setPen(pen);
        painter.setBrush(Qt::white);
        painter.drawPolygon(outline);
    }
    return QIcon(pixmap);
}
}

//---------------------------------------------------------------------------------------------------------------------
LayoutTray::LayoutTray(QWidget *parent)
    : QListWidget(parent)
{
    setIconSize(QSize(trayIconSize, trayIconSize));
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
}

//---------------------------------------------------------------------------------------------------------------------
quint32 LayoutTray::pieceId(const QListWidgetItem *item) const
{
    return item->data(Qt::UserRole).toUInt();
}

//---------------------------------------------------------------------------------------------------------------------
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
QMimeData *LayoutTray::mimeData(const QList<QListWidgetItem *> &items) const
#else
QMimeData *LayoutTray::mimeData(const QList<QListWidgetItem *> items) const
#endif
{
    if (items.isEmpty())
    {
        return nullptr;
    }
    auto *data = new QMimeData();
    data->setData(QLatin1String(layoutPieceMimeType), QByteArray::number(pieceId(items.first())));
    return data;
}

//---------------------------------------------------------------------------------------------------------------------
QStringList LayoutTray::mimeTypes() const
{
    return {QLatin1String(layoutPieceMimeType)};
}

//---------------------------------------------------------------------------------------------------------------------
LayoutPanel::LayoutPanel(QListWidget *sheetList, QWidget *parent)
    : QWidget(parent)
    , m_sheetList(sheetList)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *buttons = new QGridLayout();
    m_addSheet = new QPushButton(tr("Add sheet"), this);
    m_removeSheet = new QPushButton(tr("Remove sheet"), this);
    m_removeSheet->setToolTip(tr("Removes the shown sheet. Its pieces go to the tray."));
    m_arrangeAll = new QPushButton(tr("Arrange all"), this);
    m_arrangeAll->setToolTip(tr("Arranges all pieces anew, also locked ones."));
    m_arrangeUnlocked = new QPushButton(tr("Arrange unlocked"), this);
    m_arrangeUnlocked->setToolTip(tr("Arranges the pieces that are not locked around the locked ones."));
    buttons->addWidget(m_addSheet, 0, 0);
    buttons->addWidget(m_removeSheet, 0, 1);
    buttons->addWidget(m_arrangeAll, 1, 0);
    buttons->addWidget(m_arrangeUnlocked, 1, 1);
    layout->addLayout(buttons);

    m_usage = new QLabel(this);
    m_usage->setWordWrap(true);
    layout->addWidget(m_usage);

    layout->addWidget(new QLabel(tr("Tray (not on any sheet):"), this));
    m_tray = new LayoutTray(this);
    m_tray->setToolTip(tr("Drag a piece onto the sheet, or double-click it. Drop pieces here to take them off."));
    layout->addWidget(m_tray);

    connect(m_addSheet, &QPushButton::clicked, this, [this]()
    {
        if (m_editor)
        {
            m_editor->addSheet(currentSheet());
            m_sheetList->setCurrentRow(m_editor->sheetCount() - 1);
        }
    });
    connect(m_removeSheet, &QPushButton::clicked, this, [this]()
    {
        if (m_editor)
        {
            m_editor->removeSheet(currentSheet());
        }
    });
    connect(m_arrangeUnlocked, &QPushButton::clicked, this, [this]()
    {
        if (m_editor)
        {
            m_editor->arrangeUnlocked();
        }
    });
    connect(m_arrangeAll, &QPushButton::clicked, this, &LayoutPanel::arrangeAllRequested);
    connect(m_tray, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item)
    {
        if (m_editor)
        {
            m_editor->moveToSheet({m_tray->pieceId(item)}, currentSheet());
        }
    });
    connect(m_sheetList, &QListWidget::currentRowChanged, this, &LayoutPanel::refresh);

    refresh();
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutPanel::setEditor(LayoutEditor *editor)
{
    if (m_editor)
    {
        m_editor->disconnect(this);
    }
    m_editor = editor;
    if (m_editor)
    {
        connect(m_editor, &LayoutEditor::changed, this, &LayoutPanel::refresh);
        connect(m_editor, &LayoutEditor::droppedOutside, this, &LayoutPanel::dropPieces);
    }
    refresh();
}

//---------------------------------------------------------------------------------------------------------------------
int LayoutPanel::currentSheet() const
{
    const int count = m_editor ? m_editor->model().sheets().size() : 0;
    return qBound(0, m_sheetList->currentRow(), qMax(0, count - 1));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutPanel::refresh()
{
    setEnabled(m_editor != nullptr);
    m_tray->clear();
    m_usage->clear();
    if (!m_editor)
    {
        return;
    }

    const LayoutModel &model = m_editor->model();
    const QVector<quint32> unplaced = model.state().unplaced;
    for (const quint32 id : unplaced)
    {
        const VLayoutPiece piece = model.piece(id);
        auto *item = new QListWidgetItem(iconOf(piece), piece.GetName(), m_tray);
        item->setData(Qt::UserRole, id);
    }

    const QVector<LayoutSheet> sheets = model.sheets();
    const int current = currentSheet();
    m_removeSheet->setEnabled(m_editor->canRemoveSheet(current));
    if (current >= sheets.size())
    {
        return;
    }

    const Unit *patternUnit = qApp->patternUnitP();
    const Unit unit = patternUnit != nullptr ? *patternUnit : Unit::Cm;
    const auto lengthText = [this, unit](qreal pixels)
    {
        return locale().toString(FromPixel(pixels, unit), 'f', 1) + QLatin1Char(' ') + UnitsToStr(unit, true);
    };

    const QVector<QVector<VLayoutPiece>> pieces = model.pieces();
    qreal length = 0;
    qreal area = 0;
    qreal room = 0;
    QString text;
    for (int i = 0; i < sheets.size(); ++i)
    {
        const layout_check::Usage usage = layout_check::usage(pieces.at(i));
        const qreal strip = sheets.at(i).size.width() * usage.length;
        length += usage.length;
        area += usage.area;
        room += strip;
        if (i == current)
        {
            text = tr("Sheet %1: %2 used, %3% of it covered").arg(i + 1).arg(lengthText(usage.length))
                       .arg(strip > 0 ? qRound(usage.area / strip * 100) : 0);
        }
    }
    text += QLatin1Char('\n') + tr("All sheets: %1 used, %2% covered").arg(lengthText(length))
                                    .arg(room > 0 ? qRound(area / room * 100) : 0);
    m_usage->setText(text);
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutPanel::dropPieces(const QVector<quint32> &pieces, const QPoint &screenPos)
{
    if (!m_editor)
    {
        return;
    }

    if (m_tray->rect().contains(m_tray->mapFromGlobal(screenPos)))
    {
        m_editor->moveToTray(pieces);
        return;
    }

    const QPoint inList = m_sheetList->viewport()->mapFromGlobal(screenPos);
    if (m_sheetList->viewport()->rect().contains(inList))
    {
        if (const QListWidgetItem *item = m_sheetList->itemAt(inList))
        {
            m_editor->moveToSheet(pieces, m_sheetList->row(item));
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
LayoutTray *LayoutPanel::tray() const
{
    return m_tray;
}

//---------------------------------------------------------------------------------------------------------------------
QPushButton *LayoutPanel::addSheetButton() const
{
    return m_addSheet;
}

//---------------------------------------------------------------------------------------------------------------------
QPushButton *LayoutPanel::removeSheetButton() const
{
    return m_removeSheet;
}

//---------------------------------------------------------------------------------------------------------------------
QPushButton *LayoutPanel::arrangeUnlockedButton() const
{
    return m_arrangeUnlocked;
}

//---------------------------------------------------------------------------------------------------------------------
QString LayoutPanel::usageText() const
{
    return m_usage->text();
}
