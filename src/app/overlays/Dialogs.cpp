#include "Dialogs.h"

#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "widgets/Controls.h"
#include "widgets/GameArt.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace plota {

Overlay* showConfirm(QWidget* host, const QString& title, const QString& message, const QString& acceptText,
                     bool danger, std::function<void()> onAccept, const QString& cancelText)
{
    auto* overlay = new Overlay(host, 440);
    auto* body = overlay->body();
    auto* titleLabel = makeLabel(title, QStringLiteral("h2"));
    auto* text = makeLabel(message, QStringLiteral("dim"));
    text->setWordWrap(true);
    body->addWidget(titleLabel);
    body->addWidget(text);
    body->addSpacing(8);
    auto* row = new QHBoxLayout;
    row->addStretch();
    auto* cancel = makeButton(cancelText.isEmpty() ? QCoreApplication::translate("plota::Dialogs", "Cancel") : cancelText, QStringLiteral("ghost"));
    auto* accept = makeButton(acceptText, danger ? QStringLiteral("danger") : QStringLiteral("primary"));
    row->addWidget(cancel);
    row->addWidget(accept);
    body->addLayout(row);
    QObject::connect(cancel, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(0); });
    QObject::connect(accept, &QPushButton::clicked, overlay, [overlay, onAccept] {
        overlay->dismiss(1);
        if (onAccept)
            onAccept();
    });
    overlay->open();
    accept->setFocus();
    return overlay;
}

Overlay* showMessage(QWidget* host, const QString& title, const QString& message)
{
    auto* overlay = new Overlay(host, 440);
    auto* body = overlay->body();
    body->addWidget(makeLabel(title, QStringLiteral("h2")));
    auto* text = makeLabel(message, QStringLiteral("dim"));
    text->setWordWrap(true);
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    body->addWidget(text);
    auto* row = new QHBoxLayout;
    row->addStretch();
    auto* ok = makeButton(QCoreApplication::translate("plota::Dialogs", "OK"), QStringLiteral("primary"));
    row->addWidget(ok);
    body->addLayout(row);
    QObject::connect(ok, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(1); });
    overlay->open();
    return overlay;
}

Overlay* showRules(QWidget* host, GameKind kind)
{
    const GameInfo& info = gameInfo(kind);
    auto* overlay = new Overlay(host, 560);
    auto* body = overlay->body();
    auto* header = new QHBoxLayout;
    auto* art = new GameArtWidget(kind);
    art->setFixedSize(150, 100);
    header->addWidget(art);
    auto* titles = new QVBoxLayout;
    titles->addWidget(makeLabel(QCoreApplication::translate("plota::Dialogs", "How to play"), QStringLiteral("muted")));
    titles->addWidget(makeLabel(info.name(), QStringLiteral("h1")));
    auto* tagline = makeLabel(info.tagline(), QStringLiteral("dim"));
    tagline->setWordWrap(true);
    titles->addWidget(tagline);
    titles->addStretch();
    header->addLayout(titles, 1);
    body->addLayout(header);
    body->addWidget(makeDivider());
    auto* tabs = new SegmentedControl;
    tabs->addOption(QCoreApplication::translate("plota::Dialogs", "Rules"));
    tabs->addOption(QCoreApplication::translate("plota::Dialogs", "Tips to win"));
    body->addWidget(tabs);
    auto* rules = new QLabel(info.rules());
    rules->setWordWrap(true);
    rules->setTextFormat(Qt::RichText);
    rules->setStyleSheet(QStringLiteral("font-size: 10.5pt; line-height: 140%; color: #CBD5E1;"));
    body->addWidget(rules);
    QObject::connect(tabs, &SegmentedControl::currentIndexChanged, overlay, [rules, info](int index) {
        // The label keeps its size, so the dialog does not jump between the two pages.
        rules->setMinimumHeight(rules->height());
        rules->setAlignment(Qt::AlignTop | Qt::AlignLeading);
        QString tips;
        for (const QString& tip : info.tips())
            tips += QStringLiteral("<p>\u2022 &nbsp;%1</p>").arg(tip.toHtmlEscaped());
        rules->setText(index == 0 ? info.rules() : tips);
    });
    auto* row = new QHBoxLayout;
    row->addStretch();
    auto* ok = makeButton(QCoreApplication::translate("plota::Dialogs", "Got it"), QStringLiteral("primary"));
    row->addWidget(ok);
    body->addLayout(row);
    QObject::connect(ok, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(1); });
    overlay->open();
    return overlay;
}

Overlay* showRecoveryCode(QWidget* host, const QString& code, std::function<void()> onDone)
{
    auto* overlay = new Overlay(host, 480);
    overlay->setDismissible(false);
    auto* body = overlay->body();
    body->addWidget(makeLabel(QCoreApplication::translate("plota::Dialogs", "Save your recovery code"), QStringLiteral("h2")));
    auto* text = makeLabel(QCoreApplication::translate("plota::Dialogs", "If you ever forget your password, this code is the only way to reset it. "
                              "Write it down or store it somewhere safe - it will not be shown again."),
                           QStringLiteral("dim"));
    text->setWordWrap(true);
    body->addWidget(text);
    auto* codeLabel = makeLabel(code, QStringLiteral("code"));
    codeLabel->setAlignment(Qt::AlignCenter);
    codeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    body->addWidget(codeLabel);
    auto* row = new QHBoxLayout;
    auto* copy = makeButton(QCoreApplication::translate("plota::Dialogs", "Copy code"), QString(), icons::Icon::Copy, true);
    auto* done = makeButton(QCoreApplication::translate("plota::Dialogs", "I saved it"), QStringLiteral("primary"));
    row->addWidget(copy);
    row->addStretch();
    row->addWidget(done);
    body->addLayout(row);
    QObject::connect(copy, &QPushButton::clicked, overlay, [copy, code] {
        QApplication::clipboard()->setText(code);
        copy->setText(QCoreApplication::translate("plota::Dialogs", "Copied!"));
    });
    QObject::connect(done, &QPushButton::clicked, overlay, [overlay, onDone] {
        overlay->dismiss(1);
        if (onDone)
            onDone();
    });
    overlay->open();
    return overlay;
}

} // namespace plota
