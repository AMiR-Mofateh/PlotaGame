#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QFrame;

namespace plota {

class FadeStack;
class ToggleSwitch;
class StrengthMeter;

// Sign in / create account / reset password screen with an animated hero panel.
class AuthPage : public QWidget {
    Q_OBJECT

public:
    explicit AuthPage(QWidget* parent = nullptr);
    void reset();

private:
    QWidget* buildSignIn();
    QWidget* buildSignUp();
    QWidget* buildReset();
    void doSignIn();
    void doSignUp();
    void doReset();
    void showError(QLabel* label, const QString& text);
    void shake();

    QFrame* m_card = nullptr;
    FadeStack* m_forms = nullptr;
    QWidget* m_signInView = nullptr;
    QWidget* m_signUpView = nullptr;
    QWidget* m_resetView = nullptr;

    QLineEdit* m_user = nullptr;
    QLineEdit* m_pass = nullptr;
    ToggleSwitch* m_remember = nullptr;
    QLabel* m_signInError = nullptr;

    QLineEdit* m_suName = nullptr;
    QLineEdit* m_suUser = nullptr;
    QLineEdit* m_suEmail = nullptr;
    QLineEdit* m_suPhone = nullptr;
    QLineEdit* m_suPass = nullptr;
    QLineEdit* m_suPass2 = nullptr;
    StrengthMeter* m_strength = nullptr;
    QLabel* m_suError = nullptr;

    QLineEdit* m_rsUser = nullptr;
    QLineEdit* m_rsCode = nullptr;
    QLineEdit* m_rsPass = nullptr;
    QLineEdit* m_rsPass2 = nullptr;
    QLabel* m_rsError = nullptr;
};

} // namespace plota
