#pragma once

#include "Icons.h"

#include <QAbstractButton>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QVariant>
#include <QWidget>

class QVariantAnimation;

namespace plota {

// Pill-shaped option selector with a sliding highlight.
class SegmentedControl : public QWidget {
    Q_OBJECT

public:
    explicit SegmentedControl(QWidget* parent = nullptr);

    void addOption(const QString& text, const QVariant& data = {});
    void setOptionText(int index, const QString& text);
    void clear();
    int count() const { return int(m_options.size()); }
    int currentIndex() const { return m_current; }
    QVariant currentData() const;
    void setCurrentIndex(int index);
    bool selectData(const QVariant& data);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void currentIndexChanged(int index);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QRectF segmentRect(int index) const;
    int indexAt(const QPointF& pos) const;

    struct Option {
        QString text;
        QVariant data;
    };
    QList<Option> m_options;
    int m_current = 0;
    int m_hover = -1;
    qreal m_highlight = 0.0; // animated index position
    QVariantAnimation* m_anim = nullptr;
};

// iOS-style animated on/off switch.
class ToggleSwitch : public QAbstractButton {
    Q_OBJECT

public:
    explicit ToggleSwitch(QWidget* parent = nullptr);
    QSize sizeHint() const override { return { 46, 26 }; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    qreal m_pos = 0.0;
    bool m_hovered = false;
    QVariantAnimation* m_anim = nullptr;
};

// Round avatar with initials (or a robot for AI players).
void paintAvatar(QPainter& p, const QRectF& rect, const QString& name, const QColor& color, bool robot = false);

class AvatarWidget : public QWidget {
    Q_OBJECT

public:
    explicit AvatarWidget(int size, QWidget* parent = nullptr);
    void setPerson(const QString& name, const QColor& color, bool robot = false);
    void setRing(const QColor& color, qreal strength);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_name;
    QColor m_color;
    bool m_robot = false;
    QColor m_ring;
    qreal m_ringStrength = 0.0;
};

// The Plota logo tile.
class LogoWidget : public QWidget {
    Q_OBJECT

public:
    explicit LogoWidget(int size, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
};

// A one-line label that shortens its text with an ellipsis when there is not enough room.
class ElidedLabel : public QLabel {
    Q_OBJECT

public:
    explicit ElidedLabel(const QString& role = {}, QWidget* parent = nullptr);
    QSize minimumSizeHint() const override { return { 60, QLabel::minimumSizeHint().height() }; }

protected:
    void paintEvent(QPaintEvent* event) override;
};

// Small statistic tile: big value + caption.
class StatTile : public QFrame {
    Q_OBJECT

public:
    StatTile(const QString& caption, QWidget* parent = nullptr);
    void setValue(const QString& value, const QColor& color = QColor());
    void setCaption(const QString& caption);

private:
    QLabel* m_value = nullptr;
    QLabel* m_caption = nullptr;
};

// Factory helpers keep page code compact.
QPushButton* makeButton(const QString& text, const QString& variant = {}, icons::Icon icon = icons::Icon::Spark,
                        bool withIcon = false, QWidget* parent = nullptr);
QPushButton* makeIconButton(icons::Icon icon, const QString& tooltip, QWidget* parent = nullptr);
// Background-music toggle for game screens; keeps its icon in sync with the setting.
QPushButton* makeMusicButton(QWidget* parent = nullptr);
// Turns the music on or off and shows which style is playing.
void toggleMusic(QWidget* toastHost);
QLabel* makeLabel(const QString& text, const QString& role = {}, QWidget* parent = nullptr);
// Latin names and numbers start at the same edge as the Persian text around them.
void alignLeading(QLabel* label);
QFrame* makeCard(QWidget* parent = nullptr);
QFrame* makeDivider(QWidget* parent = nullptr);

} // namespace plota
