#include "MoveTable.h"

#include "Theme.h"
#include "widgets/GameArt.h"

#include <QHeaderView>
#include <QPainter>

namespace plota {

namespace {

QIcon seatDot(GameKind kind, int seat)
{
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    paintSideToken(p, kind, seat, QRectF(2, 2, 20, 20));
    return QIcon(pm);
}

} // namespace

MoveTable::MoveTable(QWidget* parent)
    : QTableWidget(parent)
{
    setLayoutDirection(Qt::LeftToRight); // move notation is always left-to-right
    setIconSize(QSize(16, 16));
    setFont(theme::font(10));
    setSelectionMode(QAbstractItemView::NoSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setFocusPolicy(Qt::NoFocus);
    setShowGrid(false);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    verticalHeader()->hide();
    horizontalHeader()->hide();
    verticalHeader()->setDefaultSectionSize(30);
    verticalHeader()->setMinimumSectionSize(20);
    setStyleSheet(QStringLiteral("QTableWidget { font-family: Vazirmatn; font-size: 10pt; } QTableWidget::item { padding: 2px 6px; border: none; }"));
    connect(this, &QTableWidget::cellClicked, this, [this](int row, int column) {
        if (!m_clickable || column == 0)
            return;
        const int index = m_kind == GameKind::Chess ? row * 2 + (column - 1) - m_offset : row;
        if (index >= 0 && index < m_count)
            emit plyClicked(index + 1);
    });
}

void MoveTable::reset(GameKind kind)
{
    m_kind = kind;
    m_count = 0;
    m_offset = 0;
    m_current = 0;
    m_notations.clear();
    setRowCount(0);
    setColumnCount(kind == GameKind::Chess ? 3 : 2);
    horizontalHeader()->setMinimumSectionSize(20);
    horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    setColumnWidth(0, 44);
}

QTableWidgetItem* MoveTable::itemFor(int index) const
{
    if (index < 0 || index >= m_count)
        return nullptr;
    if (m_kind != GameKind::Chess)
        return item(index, 1);
    const int slot = index + m_offset;
    return item(slot / 2, 1 + slot % 2);
}

void MoveTable::addMove(int seat, const QString& notation)
{
    if (m_count == 0)
        m_offset = m_kind == GameKind::Chess ? seat : 0;
    const bool chess = m_kind == GameKind::Chess;
    const int slot = m_count + m_offset;
    const int row = chess ? slot / 2 : m_count;
    if (row >= rowCount()) {
        insertRow(row);
        auto* number = new QTableWidgetItem(QStringLiteral("%1.").arg(row + 1));
        number->setForeground(theme::kTextMuted);
        number->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        number->setFlags(Qt::ItemIsEnabled);
        setItem(row, 0, number);
        if (chess && m_count == 0 && m_offset == 1)
            setItem(row, 1, new QTableWidgetItem(QStringLiteral("...")));
    }
    auto* move = new QTableWidgetItem(notation);
    move->setFlags(Qt::ItemIsEnabled);
    if (!chess)
        move->setIcon(seatDot(m_kind, seat));
    setItem(row, chess ? 1 + slot % 2 : 1, move);
    m_notations.append(notation);
    ++m_count;
    setCurrent(m_count);
}

void MoveTable::setGrade(int index, MoveGrade grade)
{
    QTableWidgetItem* move = itemFor(index);
    if (!move)
        return;
    const QString mark = gradeMark(grade);
    move->setText(mark.isEmpty() ? m_notations[index] : m_notations[index] + QLatin1Char(' ') + mark);
    move->setForeground(mark.isEmpty() ? theme::kText : gradeColor(grade));
}

void MoveTable::setCurrent(int ply)
{
    if (QTableWidgetItem* old = itemFor(m_current - 1))
        old->setBackground(Qt::NoBrush);
    m_current = ply;
    QTableWidgetItem* now = itemFor(ply - 1);
    if (!now) {
        if (ply == 0)
            scrollToTop();
        return;
    }
    now->setBackground(theme::withAlpha(theme::kAccent, 46));
    scrollToItem(now);
}

} // namespace plota
