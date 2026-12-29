#include "AuthPage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "game/BoardView.h"
#include "game/boards/ChessView.h"
#include "overlays/Dialogs.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSequentialAnimationGroup>
#include <QTimer>
#include <QVBoxLayout>

#include <cmath>
#include <QCoreApplication>

namespace plota {

// Animated hero panel with drifting game pieces.
class HeroPanel : public QWidget {
public:
    explicit HeroPanel(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        auto* rng = QRandomGenerator::global();
        for (int i = 0; i < 16; ++i) {
            Piece p;
            p.x = rng->generateDouble();
            p.y = rng->generateDouble();
            p.size = 26 + rng->generateDouble() * 46;
            p.speed = 0.006 + rng->generateDouble() * 0.012;
            p.phase = rng->generateDouble() * 6.28;
            p.kind = int(rng->bounded(6));
            m_pieces.append(p);
        }
        m_timer.setInterval(33);
        connect(&m_timer, &QTimer::timeout, this, [this] {
            m_t += 0.033;
            update();
        });
        m_timer.start();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = rect();
        for (const Piece& pc : m_pieces) {
            const qreal y = std::fmod(pc.y - m_t * pc.speed + 10.0, 1.0);
            const QPointF c(r.left() + pc.x * r.width() + std::sin(m_t * 0.5 + pc.phase) * 14, r.top() + y * (r.height() + 120) - 60);
            p.setOpacity(0.18 + 0.12 * std::sin(m_t + pc.phase));
            const qreal s = pc.size;
            switch (pc.kind) {
            case 0: boardpaint::disc(p, c, s * 0.4, QColor(0xF4, 0x3F, 0x5E)); break;
            case 1: boardpaint::disc(p, c, s * 0.4, QColor(0xFB, 0xBF, 0x24)); break;
            case 2: boardpaint::stone(p, c, s * 0.4, true); break;
            case 3: boardpaint::stone(p, c, s * 0.4, false); break;
            case 4: ChessView::paintPiece(p, c, s, 2 + int(pc.phase) % 5, true); break;
            default: ChessView::paintPiece(p, c, s, 2 + int(pc.phase) % 5, false); break;
            }
        }
        p.setOpacity(1.0);
    }

private:
    struct Piece {
        qreal x, y, size, speed, phase;
        int kind;
    };
    QList<Piece> m_pieces;
    QTimer m_timer;
    qreal m_t = 0;
};

// Password strength bar.
class StrengthMeter : public QWidget {
public:
    explicit StrengthMeter(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setFixedHeight(18);
    }
    void setPassword(const QString& pw)
    {
        m_score = pw.isEmpty() ? -1 : UserStore::passwordStrength(pw);
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor colors[5] = { theme::kDanger, theme::kDanger, theme::kWarning, QColor(0x60, 0xA5, 0xFA), theme::kSuccess };
        const qreal w = (width() - 110) / 4.0;
        for (int i = 0; i < 4; ++i) {
            const QRectF bar(i * (w + 4), 6, w - 4, 5);
            p.setPen(Qt::NoPen);
            p.setBrush(m_score >= 0 && i < std::max(1, m_score) ? colors[std::max(0, m_score)] : QColor(255, 255, 255, 25));
            p.drawRoundedRect(bar, 2.5, 2.5);
        }
        if (m_score >= 0) {
            static const char* kNames[5] = { QT_TRANSLATE_NOOP("plota::AuthPage", "Too weak"), QT_TRANSLATE_NOOP("plota::AuthPage", "Weak"),
                                             QT_TRANSLATE_NOOP("plota::AuthPage", "Fair"), QT_TRANSLATE_NOOP("plota::AuthPage", "Good"),
                                             QT_TRANSLATE_NOOP("plota::AuthPage", "Strong") };
            p.setPen(colors[m_score]);
            p.setFont(theme::font(8.5, QFont::Bold));
            p.drawText(QRectF(width() - 100, 0, 100, height()), Qt::AlignRight | Qt::AlignVCenter,
                       QCoreApplication::translate("plota::AuthPage", kNames[m_score]));
        }
    }

private:
    int m_score = -1;
};

namespace {

QLineEdit* field(const QString& placeholder, QWidget* parent, bool password = false)
{
    auto* edit = new QLineEdit(parent);
    edit->setPlaceholderText(placeholder);
    edit->setMinimumHeight(42);
    if (password) {
        edit->setEchoMode(QLineEdit::Password);
        QAction* toggle = edit->addAction(icons::icon(icons::Icon::Eye, theme::kTextDim), QLineEdit::TrailingPosition);
        QObject::connect(toggle, &QAction::triggered, edit, [edit, toggle] {
            const bool hidden = edit->echoMode() == QLineEdit::Password;
            edit->setEchoMode(hidden ? QLineEdit::Normal : QLineEdit::Password);
            toggle->setIcon(icons::icon(hidden ? icons::Icon::EyeOff : icons::Icon::Eye, theme::kTextDim));
        });
    }
    return edit;
}

void markInvalid(QLineEdit* edit, bool invalid)
{
    theme::setRole(edit, "invalid", invalid ? QStringLiteral("true") : QStringLiteral("false"));
}

} // namespace

AuthPage::AuthPage(QWidget* parent)
    : QWidget(parent)
{
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Hero side ------------------------------------------------------------
    auto* hero = new HeroPanel(this);
    auto* heroLayout = new QVBoxLayout(hero);
    heroLayout->setContentsMargins(64, 56, 48, 56);
    heroLayout->setSpacing(16);
    auto* logoRow = new QHBoxLayout;
    auto* logo = new LogoWidget(64, hero);
    logoRow->addWidget(logo);
    auto* brand = new QLabel(QStringLiteral("Plota"), hero);
    brand->setFont(theme::font(30, QFont::Black));
    logoRow->addWidget(brand);
    logoRow->addStretch();
    heroLayout->addLayout(logoRow);
    heroLayout->addSpacing(12);
    auto* headline = new QLabel(tr("Classic board games,\nreimagined."), hero);
    headline->setFont(theme::font(28, QFont::ExtraBold));
    heroLayout->addWidget(headline);
    auto* tagline = makeLabel(tr("Twelve carefully made games, a computer opponent for every level of play, a coach that "
                                 "explains your mistakes and multiplayer over your network."),
                              QStringLiteral("dim"), hero);
    tagline->setWordWrap(true);
    tagline->setMaximumWidth(520);
    tagline->setStyleSheet(QStringLiteral("font-size: 11.5pt;"));
    heroLayout->addWidget(tagline);
    heroLayout->addSpacing(12);
    const struct {
        icons::Icon icon;
        const char* text;
    } features[] = {
        { icons::Icon::Games, QT_TR_NOOP("Chess, UNO, Spades, Minesweeper, Othello, Connect Four and more") },
        { icons::Icon::Robot, QT_TR_NOOP("Five levels, from a relaxed Easy to the Master") },
        { icons::Icon::Coach, QT_TR_NOOP("A coach, explained hints and a review of every game") },
        { icons::Icon::Lan, QT_TR_NOOP("Host or join LAN matches with chat and clocks") },
    };
    for (const auto& f : features) {
        auto* row = new QHBoxLayout;
        row->setSpacing(12);
        auto* icon = new QLabel(hero);
        icon->setPixmap(icons::icon(f.icon, theme::kAccent).pixmap(22, 22));
        row->addWidget(icon);
        row->addWidget(makeLabel(tr(f.text), QString(), hero), 1);
        heroLayout->addLayout(row);
    }
    heroLayout->addStretch();
    heroLayout->addWidget(makeLabel(tr("Version %1").arg(QStringLiteral(PLOTA_VERSION)), QStringLiteral("muted"), hero));
    root->addWidget(hero, 11);

    // Form side ------------------------------------------------------------
    auto* formSide = new QWidget(this);
    auto* formLayout = new QVBoxLayout(formSide);
    formLayout->setContentsMargins(40, 40, 56, 40);
    formLayout->addStretch();
    m_card = makeCard(formSide);
    m_card->setFixedWidth(440);
    auto* cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(34, 32, 34, 30);
    m_forms = new FadeStack(m_card);
    m_signInView = buildSignIn();
    m_signUpView = buildSignUp();
    m_resetView = buildReset();
    m_forms->addWidget(m_signInView);
    m_forms->addWidget(m_signUpView);
    m_forms->addWidget(m_resetView);
    m_forms->setAdaptiveSize(true);
    cardLayout->addWidget(m_forms);
    formLayout->addWidget(m_card, 0, Qt::AlignCenter);
    formLayout->addStretch();
    root->addWidget(formSide, 9);
}

QWidget* AuthPage::buildSignIn()
{
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(12);
    l->addWidget(makeLabel(tr("Welcome back"), QStringLiteral("h1")));
    l->addWidget(makeLabel(tr("Sign in to continue your games."), QStringLiteral("dim")));
    l->addSpacing(8);
    m_user = field(tr("Username"), w);
    m_pass = field(tr("Password"), w, true);
    l->addWidget(m_user);
    l->addWidget(m_pass);
    auto* row = new QHBoxLayout;
    m_remember = new ToggleSwitch(w);
    m_remember->setChecked(true);
    row->addWidget(m_remember);
    row->addWidget(makeLabel(tr("Keep me signed in"), QStringLiteral("dim")));
    row->addStretch();
    auto* forgot = makeButton(tr("Forgot password?"), QStringLiteral("link"));
    row->addWidget(forgot);
    l->addLayout(row);
    m_signInError = makeLabel(QString(), QStringLiteral("error"), w);
    m_signInError->setWordWrap(true);
    m_signInError->hide();
    l->addWidget(m_signInError);
    auto* signIn = makeButton(tr("Sign in"), QStringLiteral("primary"));
    signIn->setMinimumHeight(44);
    l->addWidget(signIn);
    l->addSpacing(6);
    auto* bottom = new QHBoxLayout;
    bottom->addStretch();
    bottom->addWidget(makeLabel(tr("New to Plota?"), QStringLiteral("dim")));
    auto* create = makeButton(tr("Create an account"), QStringLiteral("link"));
    bottom->addWidget(create);
    bottom->addStretch();
    l->addLayout(bottom);

    connect(signIn, &QPushButton::clicked, this, &AuthPage::doSignIn);
    connect(m_pass, &QLineEdit::returnPressed, this, &AuthPage::doSignIn);
    connect(m_user, &QLineEdit::returnPressed, m_pass, qOverload<>(&QWidget::setFocus));
    connect(create, &QPushButton::clicked, this, [this] {
        m_forms->setCurrentAnimated(m_signUpView);
        m_suName->setFocus();
    });
    connect(forgot, &QPushButton::clicked, this, [this] {
        m_rsUser->setText(m_user->text());
        m_forms->setCurrentAnimated(m_resetView);
        m_rsUser->setFocus();
    });
    return w;
}

QWidget* AuthPage::buildSignUp()
{
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(10);
    l->addWidget(makeLabel(tr("Create your account"), QStringLiteral("h1")));
    l->addWidget(makeLabel(tr("It only takes a moment. Your data stays on this device."), QStringLiteral("dim")));
    l->addSpacing(4);
    m_suName = field(tr("Display name"), w);
    m_suUser = field(tr("Username (letters, digits, _ .)"), w);
    m_suEmail = field(tr("Email (optional)"), w);
    m_suPhone = field(tr("Phone number (optional)"), w);
    m_suPass = field(tr("Password (at least 8 characters)"), w, true);
    m_suPass2 = field(tr("Confirm password"), w, true);
    m_strength = new StrengthMeter(w);
    for (QWidget* e : std::initializer_list<QWidget*> { m_suName, m_suUser, m_suEmail, m_suPhone, m_suPass, m_strength, m_suPass2 })
        l->addWidget(e);
    m_suError = makeLabel(QString(), QStringLiteral("error"), w);
    m_suError->setWordWrap(true);
    m_suError->hide();
    l->addWidget(m_suError);
    auto* create = makeButton(tr("Create account"), QStringLiteral("primary"));
    create->setMinimumHeight(44);
    l->addWidget(create);
    auto* bottom = new QHBoxLayout;
    bottom->addStretch();
    bottom->addWidget(makeLabel(tr("Already have an account?"), QStringLiteral("dim")));
    auto* back = makeButton(tr("Sign in"), QStringLiteral("link"));
    bottom->addWidget(back);
    bottom->addStretch();
    l->addLayout(bottom);

    connect(m_suPass, &QLineEdit::textChanged, m_strength, [this](const QString& t) { m_strength->setPassword(t); });
    connect(create, &QPushButton::clicked, this, &AuthPage::doSignUp);
    connect(m_suPass2, &QLineEdit::returnPressed, this, &AuthPage::doSignUp);
    connect(back, &QPushButton::clicked, this, [this] { m_forms->setCurrentAnimated(m_signInView); });
    return w;
}

QWidget* AuthPage::buildReset()
{
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(12);
    l->addWidget(makeLabel(tr("Reset password"), QStringLiteral("h1")));
    auto* info = makeLabel(tr("Enter your username and the recovery code you saved when you created the account."),
                           QStringLiteral("dim"));
    info->setWordWrap(true);
    l->addWidget(info);
    l->addSpacing(4);
    m_rsUser = field(tr("Username"), w);
    m_rsCode = field(tr("Recovery code (XXXX-XXXX-XXXX-XXXX)"), w);
    m_rsPass = field(tr("New password"), w, true);
    m_rsPass2 = field(tr("Confirm new password"), w, true);
    for (QWidget* e : std::initializer_list<QWidget*> { m_rsUser, m_rsCode, m_rsPass, m_rsPass2 })
        l->addWidget(e);
    m_rsError = makeLabel(QString(), QStringLiteral("error"), w);
    m_rsError->setWordWrap(true);
    m_rsError->hide();
    l->addWidget(m_rsError);
    auto* reset = makeButton(tr("Reset password"), QStringLiteral("primary"));
    reset->setMinimumHeight(44);
    l->addWidget(reset);
    auto* back = makeButton(tr("Back to sign in"), QStringLiteral("link"));
    l->addWidget(back, 0, Qt::AlignHCenter);
    connect(reset, &QPushButton::clicked, this, &AuthPage::doReset);
    connect(m_rsPass2, &QLineEdit::returnPressed, this, &AuthPage::doReset);
    connect(back, &QPushButton::clicked, this, [this] { m_forms->setCurrentAnimated(m_signInView); });
    return w;
}

void AuthPage::reset()
{
    for (QLineEdit* e : { m_pass, m_suPass, m_suPass2, m_rsCode, m_rsPass, m_rsPass2 })
        e->clear();
    for (QLabel* l : { m_signInError, m_suError, m_rsError })
        l->hide();
    m_forms->setCurrentWidget(m_signInView);
    m_user->setFocus();
}

void AuthPage::showError(QLabel* label, const QString& text)
{
    label->setText(text);
    label->show();
    app().play(Sfx::Error);
    shake();
}

void AuthPage::shake()
{
    if (app().animationFactor() <= 0)
        return;
    auto* group = new QSequentialAnimationGroup(this);
    const QPoint origin = m_card->pos();
    for (int i = 0; i < 6; ++i) {
        auto* a = new QPropertyAnimation(m_card, "pos");
        a->setDuration(45);
        a->setEndValue(origin + QPoint(i % 2 == 0 ? 8 - i : -(8 - i), 0));
        group->addAnimation(a);
    }
    auto* back = new QPropertyAnimation(m_card, "pos");
    back->setDuration(45);
    back->setEndValue(origin);
    group->addAnimation(back);
    group->start(QAbstractAnimation::DeleteWhenStopped);
}

void AuthPage::doSignIn()
{
    m_signInError->hide();
    const QString user = m_user->text().trimmed();
    markInvalid(m_user, user.isEmpty());
    markInvalid(m_pass, m_pass->text().isEmpty());
    if (user.isEmpty() || m_pass->text().isEmpty()) {
        showError(m_signInError, tr("Please enter your username and password."));
        return;
    }
    UserProfile* profile = app().users().authenticate(user, m_pass->text());
    if (!profile) {
        markInvalid(m_pass, true);
        showError(m_signInError, tr("Incorrect username or password."));
        return;
    }
    markInvalid(m_pass, false);
    m_pass->clear();
    app().play(Sfx::Start);
    app().signIn(profile, m_remember->isChecked());
}

void AuthPage::doSignUp()
{
    m_suError->hide();
    for (QLineEdit* e : { m_suName, m_suUser, m_suEmail, m_suPhone, m_suPass, m_suPass2 })
        markInvalid(e, false);
    const QString username = m_suUser->text().trimmed();
    if (!UserStore::isValidUsername(username)) {
        markInvalid(m_suUser, true);
        showError(m_suError, tr("Usernames must be 3-20 characters: letters, digits, '_' or '.', starting with a letter."));
        return;
    }
    if (m_suPass->text().size() < 8) {
        markInvalid(m_suPass, true);
        showError(m_suError, tr("Passwords must be at least 8 characters long."));
        return;
    }
    if (m_suPass->text() != m_suPass2->text()) {
        markInvalid(m_suPass2, true);
        showError(m_suError, tr("The passwords do not match."));
        return;
    }
    QString error;
    const QString code = app().users().registerUser(username, m_suName->text(), m_suEmail->text(), m_suPhone->text(),
                                                    m_suPass->text(), &error);
    if (code.isEmpty()) {
        if (!m_suEmail->text().trimmed().isEmpty() && !UserStore::isValidEmail(m_suEmail->text().trimmed()))
            markInvalid(m_suEmail, true);
        if (!m_suPhone->text().trimmed().isEmpty() && !UserStore::isValidPhone(m_suPhone->text().trimmed()))
            markInvalid(m_suPhone, true);
        showError(m_suError, error);
        return;
    }
    UserProfile* profile = app().users().find(username);
    for (QLineEdit* e : { m_suPass, m_suPass2 })
        e->clear();
    showRecoveryCode(window(), code, [profile] {
        app().play(Sfx::Start);
        app().signIn(profile, true);
    });
}

void AuthPage::doReset()
{
    m_rsError->hide();
    if (m_rsPass->text().size() < 8) {
        showError(m_rsError, tr("Passwords must be at least 8 characters long."));
        return;
    }
    if (m_rsPass->text() != m_rsPass2->text()) {
        showError(m_rsError, tr("The passwords do not match."));
        return;
    }
    QString error;
    if (!app().users().resetPassword(m_rsUser->text().trimmed(), m_rsCode->text(), m_rsPass->text(), &error)) {
        showError(m_rsError, error);
        return;
    }
    m_user->setText(m_rsUser->text().trimmed());
    m_rsCode->clear();
    m_rsPass->clear();
    m_rsPass2->clear();
    Toast::show(window(), tr("Password updated. You can sign in now."), Toast::Success);
    m_forms->setCurrentAnimated(m_signInView);
    m_pass->setFocus();
}

} // namespace plota
