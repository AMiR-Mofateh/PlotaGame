#include "CoachBar.h"

#include "Icons.h"
#include "Theme.h"
#include "widgets/Controls.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>

namespace plota {

namespace {

constexpr int kIconSpace = 46;

QColor toneColor(CoachBar::Tone tone)
{
    switch (tone) {
    case CoachBar::Tone::Good: return theme::kSuccess;
    case CoachBar::Tone::Warning: return theme::kWarning;
    case CoachBar::Tone::Danger: return theme::kDanger;
    case CoachBar::Tone::Tip: return theme::kAccent;
    case CoachBar::Tone::Quiet: break;
    }
    return theme::kTextDim;
}

icons::Icon toneIcon(CoachBar::Tone tone)
{
    switch (tone) {
    case CoachBar::Tone::Good: return icons::Icon::Check;
    case CoachBar::Tone::Warning:
    case CoachBar::Tone::Danger: return icons::Icon::Info;
    default: return icons::Icon::Hint;
    }
}

} // namespace

CoachBar::CoachBar(QWidget* parent)
    : QWidget(parent)
{
    setFixedHeight(56);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(kIconSpace, 4, 10, 4);
    layout->setSpacing(8);
    if (isRightToLeft())
        layout->setContentsMargins(10, 4, kIconSpace, 4);
    m_text = new QLabel(this);
    m_text->setWordWrap(true);
    m_text->setTextFormat(Qt::PlainText);
    m_text->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_text->setMinimumWidth(80);
    alignLeading(m_text);
    layout->addWidget(m_text, 1);
    m_secondary = makeButton(QString(), QStringLiteral("ghost"), icons::Icon::Spark, false, this);
    m_primary = makeButton(QString(), QStringLiteral("primary"), icons::Icon::Spark, false, this);
    for (QPushButton* b : { m_secondary, m_primary }) {
        b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        b->setFocusPolicy(Qt::NoFocus);
        b->hide();
        layout->addWidget(b, 0, Qt::AlignVCenter);
    }
    connect(m_primary, &QPushButton::clicked, this, &CoachBar::primaryClicked);
    connect(m_secondary, &QPushButton::clicked, this, &CoachBar::secondaryClicked);
}

void CoachBar::setMessage(Tone tone, const QString& text, const QString& primary, const QString& secondary)
{
    m_tone = tone;
    // A sentence that starts with a move ("Nf3 ...") must still run from right to left in Persian.
    m_text->setText(isRightToLeft() ? QChar(0x200F) + text : text);
    m_text->setStyleSheet(QStringLiteral("color: %1; font-size: 10pt;").arg((tone == Tone::Quiet ? theme::kTextDim : theme::kText).name()));
    m_primary->setText(primary);
    m_primary->setVisible(!primary.isEmpty());
    m_secondary->setText(secondary);
    m_secondary->setVisible(!secondary.isEmpty());
    update();
}

QString CoachBar::text() const
{
    return m_text->text();
}

void CoachBar::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor color = toneColor(m_tone);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(theme::withAlpha(color, m_tone == Tone::Quiet ? 26 : 80), 1));
    p.setBrush(m_tone == Tone::Quiet ? QColor(255, 255, 255, 8) : theme::withAlpha(color, 24));
    p.drawRoundedRect(r, 14, 14);
    if (m_text->text().isEmpty())
        return;
    const qreal x = isRightToLeft() ? r.right() - kIconSpace + 14 : r.left() + 14;
    icons::paint(p, toneIcon(m_tone), QRectF(x, r.center().y() - 10, 20, 20), color);
}

} // namespace plota
