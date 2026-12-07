#pragma once

#include <QFrame>
#include <QPixmap>
#include <QStackedWidget>

class QVariantAnimation;
class QVBoxLayout;

namespace plota {

// QStackedWidget that cross-fades from the previous page to the next one.
class FadeStack : public QStackedWidget {
    Q_OBJECT

public:
    using QStackedWidget::QStackedWidget;
    void setCurrentAnimated(QWidget* widget);
    // Size the stack to the current page instead of the largest one.
    void setAdaptiveSize(bool on);

private:
    void updatePolicies();
    bool m_adaptive = false;
};

// In-window modal dialog: dims the host and shows a centred card with a
// short fade/slide animation. Content goes into body(). Deletes itself when done.
class Overlay : public QWidget {
    Q_OBJECT

public:
    explicit Overlay(QWidget* host, int cardWidth = 460);

    QFrame* card() const { return m_card; }
    QVBoxLayout* body() const { return m_body; }
    void setDismissible(bool on) { m_dismissible = on; }
    void open();
    void dismiss(int result = 0);
    void relayout() { layoutCard(); }

signals:
    void finished(int result);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void layoutCard();

    QWidget* m_host = nullptr;
    QFrame* m_card = nullptr;
    QVBoxLayout* m_body = nullptr;
    QVariantAnimation* m_anim = nullptr;
    qreal m_opacity = 0.0;
    int m_cardWidth = 460;
    bool m_dismissible = true;
    bool m_closing = false;
};

// Small notification pill that slides in at the top of the host widget.
class Toast : public QWidget {
    Q_OBJECT

public:
    enum Kind { Info, Success, Warning, Error };
    static void show(QWidget* host, const QString& text, Kind kind = Info, int durationMs = 2600);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    Toast(QWidget* host, const QString& text, Kind kind);
    QString m_text;
    Kind m_kind;
    qreal m_opacity = 0.0;
};

} // namespace plota
