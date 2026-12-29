#pragma once

#include <QWidget>

namespace plota {

// Shows each card theme as a small fan (a back and two faces); click to choose one.
class CardThemePicker : public QWidget {
    Q_OBJECT

public:
    explicit CardThemePicker(QWidget* parent = nullptr);

    int theme() const { return m_theme; }
    void setTheme(int theme);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return { 440, sizeHint().height() }; }

signals:
    void themeChosen(int theme);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QRectF slot(int theme) const;
    int themeAt(const QPointF& pos) const;

    int m_theme = 0;
    int m_hover = -1;
};

} // namespace plota
