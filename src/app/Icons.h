#pragma once

#include "Theme.h"

#include <QIcon>

class QPainter;

namespace plota::icons {

// Vector icons drawn in code (24x24 design grid) so no image assets are needed.
enum class Icon {
    Home, Games, Online, Profile, Trophy, Settings, Logout, Back, Undo, Hint, Flag, Half, Restart,
    SoundOn, SoundOff, Rules, Chat, Send, Play, Pause, Server, Plus, Close, Copy, Edit, Clock, Robot,
    Users, Lan, Crown, Eye, EyeOff, First, Prev, Next, Last, Check, Folder, Code, Info, Star, Spark, Music, MusicOff,
    Heart, Lock, Calendar, Percent, Expand, Collapse, Panel, Coach, Chart
};

QIcon icon(Icon id, const QColor& color = theme::kText);
void paint(QPainter& p, Icon id, const QRectF& rect, const QColor& color, qreal strokeScale = 1.0);

} // namespace plota::icons
