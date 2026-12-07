#include "Effects.h"

#include "AppContext.h"
#include "Theme.h"

#include <QGraphicsOpacityEffect>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <utility>

namespace plota {

namespace {

class FadeLayer : public QWidget {
public:
    FadeLayer(QWidget* parent, QPixmap pixmap)
        : QWidget(parent)
        , m_pixmap(std::move(pixmap))
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    void setOpacity(qreal o)
    {
        m_opacity = o;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setOpacity(m_opacity);
        p.drawPixmap(QPointF(0, -(1.0 - m_opacity) * 10.0), m_pixmap);
    }

private:
    QPixmap m_pixmap;
    qreal m_opacity = 1.0;
};

} // namespace

void FadeStack::setCurrentAnimated(QWidget* widget)
{
    if (!widget || widget == currentWidget())
        return;
    const qreal factor = app().animationFactor();
    if (factor <= 0.0 || !isVisible() || !currentWidget()) {
        setCurrentWidget(widget);
        return;
    }
    QPixmap snapshot = currentWidget()->grab();
    setCurrentWidget(widget);
    auto* layer = new FadeLayer(this, snapshot);
    layer->setGeometry(rect());
    layer->show();
    layer->raise();
    auto* anim = new QVariantAnimation(layer);
    anim->setDuration(int(230 * factor));
    anim->setStartValue(1.0);
    anim->setEndValue(0.0);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim, &QVariantAnimation::valueChanged, layer, [layer](const QVariant& v) { layer->setOpacity(v.toReal()); });
    connect(anim, &QVariantAnimation::finished, layer, &QObject::deleteLater);
    anim->start();
}

void FadeStack::setAdaptiveSize(bool on)
{
    if (m_adaptive == on)
        return;
    m_adaptive = on;
    if (on)
        connect(this, &QStackedWidget::currentChanged, this, &FadeStack::updatePolicies);
    else
        disconnect(this, &QStackedWidget::currentChanged, this, &FadeStack::updatePolicies);
    updatePolicies();
}

void FadeStack::updatePolicies()
{
    for (int i = 0; i < count(); ++i) {
        QWidget* page = widget(i);
        const bool current = page == currentWidget() || !m_adaptive;
        page->setSizePolicy(current ? QSizePolicy::Preferred : QSizePolicy::Ignored,
                            current ? QSizePolicy::Preferred : QSizePolicy::Ignored);
    }
    updateGeometry();
    if (QWidget* p = parentWidget())
        p->adjustSize();
}

// ---------------------------------------------------------------------------

Overlay::Overlay(QWidget* host, int cardWidth)
    : QWidget(host)
    , m_host(host)
    , m_card(new QFrame(this))
    , m_body(new QVBoxLayout(m_card))
    , m_anim(new QVariantAnimation(this))
    , m_cardWidth(cardWidth)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setFocusPolicy(Qt::StrongFocus);
    m_card->setObjectName(QStringLiteral("OverlayCard"));
    m_body->setContentsMargins(28, 26, 28, 24);
    m_body->setSpacing(14);
    host->installEventFilter(this);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_opacity = v.toReal();
        if (auto* effect = qobject_cast<QGraphicsOpacityEffect*>(m_card->graphicsEffect()))
            effect->setOpacity(m_opacity);
        layoutCard();
        update();
    });
    hide();
}

void Overlay::open()
{
    setGeometry(m_host->rect());
    layoutCard();
    show();
    raise();
    setFocus();
    const qreal factor = app().animationFactor();
    if (factor <= 0.0) {
        m_opacity = 1.0;
        layoutCard();
        return;
    }
    auto* effect = new QGraphicsOpacityEffect(m_card);
    effect->setOpacity(0.0);
    m_card->setGraphicsEffect(effect);
    m_anim->stop();
    m_anim->setDuration(int(200 * factor));
    m_anim->setStartValue(0.0);
    m_anim->setEndValue(1.0);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    disconnect(m_anim, &QVariantAnimation::finished, nullptr, nullptr);
    connect(m_anim, &QVariantAnimation::finished, this, [this] { m_card->setGraphicsEffect(nullptr); });
    m_anim->start();
}

void Overlay::dismiss(int result)
{
    if (m_closing)
        return;
    m_closing = true;
    const qreal factor = app().animationFactor();
    auto done = [this, result] {
        emit finished(result);
        hide();
        deleteLater();
    };
    if (factor <= 0.0) {
        done();
        return;
    }
    auto* effect = new QGraphicsOpacityEffect(m_card);
    effect->setOpacity(m_opacity);
    m_card->setGraphicsEffect(effect);
    m_anim->stop();
    m_anim->setDuration(int(150 * factor));
    m_anim->setStartValue(m_opacity);
    m_anim->setEndValue(0.0);
    m_anim->setEasingCurve(QEasingCurve::InCubic);
    disconnect(m_anim, &QVariantAnimation::finished, nullptr, nullptr);
    connect(m_anim, &QVariantAnimation::finished, this, done);
    m_anim->start();
}

void Overlay::layoutCard()
{
    m_body->invalidate();
    m_body->activate();
    const int maxH = std::max(200, height() - 40);
    const int w = std::min(m_cardWidth, std::max(280, width() - 40));
    m_card->setFixedWidth(w);
    int h = m_card->heightForWidth(w);
    if (h <= 0)
        h = m_card->sizeHint().height();
    h = std::min(h, maxH);
    const qreal offset = (1.0 - m_opacity) * 18.0;
    m_card->setGeometry((width() - w) / 2, int((height() - h) / 2 + offset), w, h);
}

bool Overlay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_host && event->type() == QEvent::Resize) {
        setGeometry(m_host->rect());
        layoutCard();
    }
    return QWidget::eventFilter(watched, event);
}

void Overlay::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(3, 6, 15, int(175 * m_opacity)));
    p.setOpacity(m_opacity);
    theme::paintShadow(p, m_card->geometry(), 18, 24, 140);
}

void Overlay::mousePressEvent(QMouseEvent* event)
{
    if (m_dismissible && !m_card->geometry().contains(event->position().toPoint()))
        dismiss(0);
}

void Overlay::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape && m_dismissible) {
        dismiss(0);
        return;
    }
    QWidget::keyPressEvent(event);
}

// ---------------------------------------------------------------------------

Toast::Toast(QWidget* host, const QString& text, Kind kind)
    : QWidget(host)
    , m_text(text)
    , m_kind(kind)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont f = theme::font(10, QFont::DemiBold);
    setFont(f);
    const QFontMetrics fm(f);
    const int w = std::min(host->width() - 40, fm.horizontalAdvance(text) + 64);
    resize(std::max(160, w), 44);
}

void Toast::show(QWidget* host, const QString& text, Kind kind, int durationMs)
{
    if (!host)
        return;
    int stacked = 0;
    for (QObject* child : host->children())
        if (qobject_cast<Toast*>(child))
            ++stacked;
    auto* toast = new Toast(host, text, kind);
    const int y = 18 + stacked * 52;
    toast->move((host->width() - toast->width()) / 2, y);
    toast->QWidget::show();
    toast->raise();
    auto* anim = new QVariantAnimation(toast);
    anim->setDuration(220);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    QObject::connect(anim, &QVariantAnimation::valueChanged, toast, [toast, y](const QVariant& v) {
        toast->m_opacity = v.toReal();
        toast->move(toast->x(), int(y - (1.0 - toast->m_opacity) * 12));
        toast->update();
    });
    anim->start(QAbstractAnimation::DeleteWhenStopped);
    QPointer<Toast> guard(toast);
    QTimer::singleShot(durationMs, toast, [guard] {
        if (!guard)
            return;
        auto* out = new QVariantAnimation(guard.data());
        out->setDuration(260);
        out->setStartValue(1.0);
        out->setEndValue(0.0);
        QObject::connect(out, &QVariantAnimation::valueChanged, guard.data(), [guard](const QVariant& v) {
            if (!guard)
                return;
            guard->m_opacity = v.toReal();
            guard->update();
        });
        QObject::connect(out, &QVariantAnimation::finished, guard.data(), &QObject::deleteLater);
        out->start();
    });
}

void Toast::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(m_opacity);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    QColor accent = theme::kAccent;
    if (m_kind == Success)
        accent = theme::kSuccess;
    else if (m_kind == Warning)
        accent = theme::kWarning;
    else if (m_kind == Error)
        accent = theme::kDanger;
    p.setPen(QPen(theme::withAlpha(accent, 120), 1));
    p.setBrush(QColor(0x1A, 0x22, 0x40, 245));
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.setPen(Qt::NoPen);
    p.setBrush(accent);
    p.drawEllipse(QPointF(r.left() + 22, r.center().y()), 5, 5);
    p.setPen(theme::kText);
    p.drawText(r.adjusted(38, 0, -18, 0), Qt::AlignVCenter | Qt::AlignLeft, m_text);
}

} // namespace plota
