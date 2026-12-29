#pragma once

#include <QWidget>

class QLabel;
class QSlider;

namespace plota {

class CardThemePicker;
class SegmentedControl;
class TileGrid;
class ToggleSwitch;

class SettingsPage : public QWidget {
    Q_OBJECT

public:
    explicit SettingsPage(QWidget* parent = nullptr);
    void refresh();

signals:
    void languageChanged(const QString& code);

private:
    SegmentedControl* m_language = nullptr;
    SegmentedControl* m_animation = nullptr;
    CardThemePicker* m_cardTheme = nullptr;
    TileGrid* m_backdrop = nullptr;
    ToggleSwitch* m_coach = nullptr;
    ToggleSwitch* m_sound = nullptr;
    QSlider* m_volume = nullptr;
    ToggleSwitch* m_music = nullptr;
    QSlider* m_musicVolume = nullptr;
    SegmentedControl* m_musicStyle = nullptr;
    ToggleSwitch* m_hints = nullptr;
    ToggleSwitch* m_confirmResign = nullptr;
    QLabel* m_dataPath = nullptr;
    bool m_loading = false;
};

} // namespace plota
