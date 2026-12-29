#pragma once

#include <QWidget>

class QLabel;
class QPushButton;

namespace plota {

// A line of advice next to a board: tips, explained hints, warnings. It keeps its height, so the
// board never jumps when a message comes or goes.
class CoachBar : public QWidget {
    Q_OBJECT

public:
    enum class Tone { Tip, Good, Warning, Danger, Quiet };

    explicit CoachBar(QWidget* parent = nullptr);

    // Buttons without a text stay hidden.
    void setMessage(Tone tone, const QString& text, const QString& primary = {}, const QString& secondary = {});
    QString text() const;
    Tone tone() const { return m_tone; }
    QPushButton* primaryButton() const { return m_primary; }
    QPushButton* secondaryButton() const { return m_secondary; }

signals:
    void primaryClicked();
    void secondaryClicked();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    Tone m_tone = Tone::Quiet;
    QLabel* m_text = nullptr;
    QPushButton* m_primary = nullptr;
    QPushButton* m_secondary = nullptr;
};

} // namespace plota
