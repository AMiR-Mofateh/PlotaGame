#include "Controls.h"

#include "AppContext.h"
#include "Theme.h"
#include "widgets/Effects.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <cmath>

namespace plota {

// ------------------------------------------------------------ SegmentedControl

SegmentedControl::SegmentedControl(QWidget* parent)
    : QWidget(parent)
    , m_anim(new QVariantAnimation(this))
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFocusPolicy(Qt::TabFocus);
    m_anim->setDuration(220);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_highlight = v.toReal();
        update();
    });
}

void SegmentedControl::addOption(const QString& text, const QVariant& data)
{
    m_options.append({ text, data });
    updateGeometry();
    update();
}

void SegmentedControl::setOptionText(int index, const QString& text)
{
    if (index >= 0 && index < m_options.size()) {
        m_options[index].text = text;
        updateGeometry();
        update();
    }
}

void SegmentedControl::clear()
{
    m_options.clear();
    m_current = 0;
    m_highlight = 0;
    update();
}

QVariant SegmentedControl::currentData() const
{
    return m_current >= 0 && m_current < m_options.size() ? m_options[m_current].data : QVariant();
}

void SegmentedControl::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_options.size() || index == m_current)
        return;
    m_current = index;
    m_anim->stop();
    if (app().animationFactor() > 0 && isVisible()) {
        m_anim->setStartValue(m_highlight);
        m_anim->setEndValue(qreal(index));
        m_anim->start();
    } else {
        m_highlight = index;
        update();
    }
    emit currentIndexChanged(index);
}

bool SegmentedControl::selectData(const QVariant& data)
{
    for (int i = 0; i < m_options.size(); ++i) {
        if (m_options[i].data == data) {
            setCurrentIndex(i);
            m_highlight = i;
            update();
            return true;
        }
    }
    return false;
}

QSize SegmentedControl::sizeHint() const
{
    const QFontMetrics fm(font());
    int widest = 40;
    for (const Option& o : m_options)
        widest = std::max(widest, fm.horizontalAdvance(o.text));
    return QSize((widest + 30) * std::max<qsizetype>(1, m_options.size()) + 8, 40);
}

QSize SegmentedControl::minimumSizeHint() const
{
    return QSize(60 * std::max<qsizetype>(1, m_options.size()), 40);
}

QRectF SegmentedControl::segmentRect(int index) const
{
    const QRectF r = QRectF(rect()).adjusted(4, 4, -4, -4);
    const int n = std::max<qsizetype>(1, m_options.size());
    const qreal w = r.width() / n;
    const int visual = isRightToLeft() ? n - 1 - index : index;
    return QRectF(r.left() + visual * w, r.top(), w, r.height());
}

int SegmentedControl::indexAt(const QPointF& pos) const
{
    for (int i = 0; i < m_options.size(); ++i)
        if (segmentRect(i).contains(pos))
            return i;
    return -1;
}

void SegmentedControl::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(QColor(255, 255, 255, 22), 1));
    p.setBrush(QColor(255, 255, 255, 10));
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    if (m_options.isEmpty())
        return;

    // Sliding highlight between the two nearest segments.
    const int lo = std::clamp(int(std::floor(m_highlight)), 0, int(m_options.size()) - 1);
    const int hi = std::clamp(lo + 1, 0, int(m_options.size()) - 1);
    const qreal frac = m_highlight - lo;
    const QRectF a = segmentRect(lo), b = segmentRect(hi);
    const QRectF h(a.left() + (b.left() - a.left()) * frac, a.top(), a.width(), a.height());
    QLinearGradient g(h.topLeft(), h.topRight());
    g.setColorAt(0, QColor(0x06, 0xB6, 0xD4));
    g.setColorAt(1, QColor(0x8B, 0x5C, 0xF6));
    p.setPen(Qt::NoPen);
    p.setBrush(isEnabled() ? QBrush(g) : QBrush(QColor(255, 255, 255, 30)));
    p.drawRoundedRect(h, h.height() / 2, h.height() / 2);

    QFont f = font();
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    for (int i = 0; i < m_options.size(); ++i) {
        const QRectF sr = segmentRect(i);
        if (i == m_hover && i != m_current) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 14));
            p.drawRoundedRect(sr, sr.height() / 2, sr.height() / 2);
        }
        p.setPen(i == m_current ? QColor(Qt::white) : (isEnabled() ? theme::kTextDim : theme::kTextMuted));
        p.drawText(sr, Qt::AlignCenter, QFontMetrics(f).elidedText(m_options[i].text, Qt::ElideRight, int(sr.width()) - 10));
    }
}

void SegmentedControl::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !isEnabled())
        return;
    const int i = indexAt(event->position());
    if (i >= 0 && i != m_current) {
        app().play(Sfx::Click);
        setCurrentIndex(i);
    }
}

void SegmentedControl::mouseMoveEvent(QMouseEvent* event)
{
    const int i = indexAt(event->position());
    if (i != m_hover) {
        m_hover = i;
        update();
    }
}

void SegmentedControl::leaveEvent(QEvent*)
{
    m_hover = -1;
    update();
}

// ------------------------------------------------------------ ToggleSwitch

ToggleSwitch::ToggleSwitch(QWidget* parent)
    : QAbstractButton(parent)
    , m_anim(new QVariantAnimation(this))
{
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_anim->setDuration(180);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_pos = v.toReal();
        update();
    });
    connect(this, &QAbstractButton::toggled, this, [this](bool on) {
        m_anim->stop();
        if (isVisible() && app().animationFactor() > 0) {
            m_anim->setStartValue(m_pos);
            m_anim->setEndValue(on ? 1.0 : 0.0);
            m_anim->start();
        } else {
            m_pos = on ? 1.0 : 0.0;
            update();
        }
    });
}

void ToggleSwitch::enterEvent(QEnterEvent*)
{
    m_hovered = true;
    update();
}

void ToggleSwitch::leaveEvent(QEvent*)
{
    m_hovered = false;
    update();
}

void ToggleSwitch::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    const qreal pos = m_anim->state() == QAbstractAnimation::Running ? m_pos : (isChecked() ? 1.0 : 0.0);
    QColor track = theme::mix(QColor(255, 255, 255, 30), theme::kAccent, pos);
    if (!isEnabled())
        track = QColor(255, 255, 255, 18);
    p.setPen(Qt::NoPen);
    p.setBrush(track);
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    const qreal d = r.height() - 6;
    const qreal travel = r.width() - d - 6;
    const qreal x = isRightToLeft() ? r.right() - 3 - d - travel * pos : r.left() + 3 + travel * pos;
    p.setBrush(QColor(0, 0, 0, 50));
    p.drawEllipse(QRectF(x, r.top() + 4, d, d));
    p.setBrush(m_hovered ? QColor(255, 255, 255) : QColor(0xF1, 0xF5, 0xF9));
    p.drawEllipse(QRectF(x, r.top() + 3, d, d));
}

// ------------------------------------------------------------ Avatar

void paintAvatar(QPainter& p, const QRectF& rect, const QString& name, const QColor& color, bool robot)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QColor base = color.isValid() ? color : theme::kAccent;
    QLinearGradient g(rect.topLeft(), rect.bottomRight());
    g.setColorAt(0, base.lighter(125));
    g.setColorAt(1, base.darker(155));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(rect);
    if (robot) {
        const qreal inset = rect.width() * 0.22;
        icons::paint(p, icons::Icon::Robot, rect.adjusted(inset, inset, -inset, -inset), Qt::white, 1.1);
    } else {
        QString initials;
        const QStringList parts = name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            initials += part.left(1).toUpper();
            if (initials.size() >= 2)
                break;
        }
        if (initials.isEmpty())
            initials = QStringLiteral("?");
        QFont f = theme::font(1, QFont::Bold);
        f.setPixelSize(std::max(8, int(rect.height() * 0.38)));
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(rect, Qt::AlignCenter, initials);
    }
    p.restore();
}

AvatarWidget::AvatarWidget(int size, QWidget* parent)
    : QWidget(parent)
{
    setFixedSize(size, size);
}

void AvatarWidget::setPerson(const QString& name, const QColor& color, bool robot)
{
    m_name = name;
    m_color = color;
    m_robot = robot;
    update();
}

void AvatarWidget::setRing(const QColor& color, qreal strength)
{
    m_ring = color;
    m_ringStrength = strength;
    update();
}

void AvatarWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal inset = m_ringStrength > 0 ? 4.0 : 0.0;
    const QRectF r = QRectF(rect()).adjusted(inset, inset, -inset, -inset);
    if (m_ringStrength > 0 && m_ring.isValid()) {
        p.setPen(QPen(theme::withAlpha(m_ring, int(255 * m_ringStrength)), 2.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5));
    }
    paintAvatar(p, r, m_name, m_color, m_robot);
}

// ------------------------------------------------------------ LogoWidget

LogoWidget::LogoWidget(int size, QWidget* parent)
    : QWidget(parent)
{
    setFixedSize(size, size);
}

void LogoWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    theme::paintLogo(p, QRectF(rect()));
}

// ------------------------------------------------------------ ElidedLabel

ElidedLabel::ElidedLabel(const QString& role, QWidget* parent)
    : QLabel(parent)
{
    if (!role.isEmpty())
        setProperty("role", role);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    alignLeading(this);
}

void ElidedLabel::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    const QString shown = fontMetrics().elidedText(text(), Qt::ElideRight, width());
    setToolTip(shown == text() ? QString() : text());
    style()->drawItemText(&p, rect(), int(Qt::AlignLeading | Qt::AlignVCenter), palette(), isEnabled(), shown, foregroundRole());
}

// ------------------------------------------------------------ StatTile

StatTile::StatTile(const QString& caption, QWidget* parent)
    : QFrame(parent)
    , m_value(new QLabel(QStringLiteral("-"), this))
    , m_caption(new QLabel(caption, this))
{
    setObjectName(QStringLiteral("Card"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(2);
    m_value->setFont(theme::font(17, QFont::ExtraBold));
    theme::setRole(m_caption, "role", QStringLiteral("muted"));
    alignLeading(m_value);
    alignLeading(m_caption);
    layout->addWidget(m_value);
    layout->addWidget(m_caption);
}

void StatTile::setValue(const QString& value, const QColor& color)
{
    m_value->setText(value);
    m_value->setStyleSheet(color.isValid() ? QStringLiteral("color: %1;").arg(color.name()) : QString());
}

void StatTile::setCaption(const QString& caption)
{
    m_caption->setText(caption);
}

// ------------------------------------------------------------ factories

QPushButton* makeButton(const QString& text, const QString& variant, icons::Icon icon, bool withIcon, QWidget* parent)
{
    auto* b = new QPushButton(text, parent);
    b->setCursor(Qt::PointingHandCursor);
    if (!variant.isEmpty())
        b->setProperty("variant", variant);
    if (withIcon) {
        const QColor color = variant == QLatin1String("primary") ? QColor(Qt::white)
                           : variant == QLatin1String("danger") ? QColor(0xFC, 0xA5, 0xA5)
                           : theme::kText;
        b->setIcon(icons::icon(icon, color));
        b->setIconSize(QSize(18, 18));
    }
    return b;
}

QPushButton* makeIconButton(icons::Icon icon, const QString& tooltip, QWidget* parent)
{
    auto* b = new QPushButton(parent);
    b->setProperty("variant", QStringLiteral("icon"));
    b->setIcon(icons::icon(icon, theme::kText));
    b->setIconSize(QSize(20, 20));
    b->setToolTip(tooltip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFixedSize(40, 40);
    return b;
}

QPushButton* makeMusicButton(QWidget* parent)
{
    auto* button = makeIconButton(icons::Icon::Music, QCoreApplication::translate("plota::Controls", "Music on/off (M)"), parent);
    auto refresh = [button] {
        const bool on = app().musicEnabled();
        button->setIcon(icons::icon(on ? icons::Icon::Music : icons::Icon::MusicOff, on ? theme::kAccent : theme::kTextDim));
    };
    refresh();
    QObject::connect(&app(), &AppContext::settingsChanged, button, refresh);
    QObject::connect(button, &QPushButton::clicked, button, [button] { toggleMusic(button->window()); });
    return button;
}

void toggleMusic(QWidget* toastHost)
{
    const bool on = !app().musicEnabled();
    app().setMusicEnabled(on);
    if (!toastHost)
        return;
    const QString style = AppContext::musicStyleName(int(app().sound().musicMood()));
    Toast::show(toastHost, on ? QCoreApplication::translate("plota::Controls", "Music on \u00B7 %1").arg(style)
                              : QCoreApplication::translate("plota::Controls", "Music off"));
}

void alignLeading(QLabel* label)
{
    if (QGuiApplication::isRightToLeft())
        label->setAlignment(Qt::AlignRight | Qt::AlignAbsolute | Qt::AlignVCenter);
}

QLabel* makeLabel(const QString& text, const QString& role, QWidget* parent)
{
    auto* l = new QLabel(text, parent);
    alignLeading(l);
    if (!role.isEmpty())
        l->setProperty("role", role);
    return l;
}

QFrame* makeCard(QWidget* parent)
{
    auto* f = new QFrame(parent);
    f->setObjectName(QStringLiteral("Card"));
    return f;
}

QFrame* makeDivider(QWidget* parent)
{
    auto* f = new QFrame(parent);
    f->setObjectName(QStringLiteral("Divider"));
    f->setFixedHeight(1);
    return f;
}

} // namespace plota
