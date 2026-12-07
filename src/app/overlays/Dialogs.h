#pragma once

#include "GameTypes.h"
#include "widgets/Effects.h"

#include <functional>

namespace plota {

// Generic confirmation dialog. `onAccept` runs when the primary button is pressed.
Overlay* showConfirm(QWidget* host, const QString& title, const QString& message, const QString& acceptText,
                     bool danger, std::function<void()> onAccept, const QString& cancelText = {});

// Simple information dialog with a single button.
Overlay* showMessage(QWidget* host, const QString& title, const QString& message);

// Rules of a game ("How to play").
Overlay* showRules(QWidget* host, GameKind kind);

// One-time recovery code shown after sign-up / regeneration.
Overlay* showRecoveryCode(QWidget* host, const QString& code, std::function<void()> onDone = {});

} // namespace plota
