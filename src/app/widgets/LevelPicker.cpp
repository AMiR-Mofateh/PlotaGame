#include "LevelPicker.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "widgets/Controls.h"
#include "widgets/TileGrid.h"

#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include <algorithm>

namespace plota {

LevelPicker::LevelPicker(const QString& gameId, QWidget* parent)
    : QWidget(parent)
    , m_game(gameId)
    , m_tiles(new TileGrid(kAiLevels, 70, 8, this))
    , m_text(makeLabel(QString(), QStringLiteral("muted"), this))
{
    const UserProfile* user = app().currentUser();
    m_suggested = user ? user->recommendedLevel(gameId) : 0;
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    m_tiles->setCount(kAiLevels);
    m_tiles->setPainter([this](QPainter& p, const TileGrid::Tile& tile) {
        const QColor color = theme::levelColor(tile.index);
        TileGrid::paintBase(p, tile, color, 12);
        const QRectF r = tile.rect;
        // Strength bars, one more per level.
        const qreal w = 5;
        const qreal gap = 3;
        const qreal total = kAiLevels * w + (kAiLevels - 1) * gap;
        p.setPen(Qt::NoPen);
        for (int i = 0; i < kAiLevels; ++i) {
            const int slot = isRightToLeft() ? kAiLevels - 1 - i : i;
            const qreal h = 7 + i * 4.2;
            p.setBrush(i <= tile.index ? color : QColor(255, 255, 255, 26));
            p.drawRoundedRect(QRectF(r.center().x() - total / 2 + slot * (w + gap), r.top() + 38 - h, w, h), 1.8, 1.8);
        }
        p.setFont(theme::font(9.5, tile.current ? QFont::Bold : QFont::DemiBold));
        p.setPen(tile.current ? QColor(Qt::white) : theme::kTextDim);
        p.drawText(QRectF(r.left() + 2, r.bottom() - 29, r.width() - 4, 22), Qt::AlignCenter, aiLevelName(tile.index));
        const UserProfile* profile = app().currentUser();
        if (profile && profile->hasBeaten(m_game, tile.index)) {
            const QRectF badge(isRightToLeft() ? r.left() + 6 : r.right() - 20, r.top() + 6, 14, 14);
            icons::paint(p, icons::Icon::Check, badge, theme::kSuccess, 1.3);
        } else if (tile.index == m_suggested) {
            const QRectF badge(isRightToLeft() ? r.left() + 6 : r.right() - 20, r.top() + 6, 14, 14);
            icons::paint(p, icons::Icon::Star, badge, theme::kWarning);
        }
    });
    m_tiles->setToolTips([this](int index) {
        const UserProfile* profile = app().currentUser();
        if (profile && profile->hasBeaten(m_game, index))
            return tr("You have beaten this level");
        return index == m_suggested ? tr("Suggested for you") : QString();
    });
    layout->addWidget(m_tiles);
    m_text->setWordWrap(true);
    m_text->setAlignment(Qt::AlignTop | Qt::AlignLeading);
    layout->addWidget(m_text);
    connect(m_tiles, &TileGrid::chosen, this, &LevelPicker::setLevel);
    m_level = -1;
    setLevel(m_suggested);
}

void LevelPicker::setLevel(int level)
{
    level = std::clamp(level, 0, kAiLevels - 1);
    if (level == m_level)
        return;
    m_level = level;
    m_tiles->setCurrent(level);
    QString text = aiLevelDescription(level);
    if (level != m_suggested)
        text += QLatin1Char(' ') + tr("Suggested for you: %1.").arg(aiLevelName(m_suggested));
    m_text->setText(text);
    emit levelChanged(level);
}

} // namespace plota
