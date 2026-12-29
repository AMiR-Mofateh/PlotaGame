// Plota - a hub of classic board games with AI opponents and LAN multiplayer.
#include "AppContext.h"
#include "DemoMode.h"
#include "GameTypes.h"
#include "MainWindow.h"
#include "Theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFontDatabase>
#include <QIcon>
#include <QPalette>
#include <QStyleFactory>
#include <QTimer>

#include <cstdio>

namespace {

void loadFonts()
{
    const QDir dir(QStringLiteral(":/fonts"));
    for (const QString& file : dir.entryList({ QStringLiteral("*.ttf") }))
        QFontDatabase::addApplicationFont(dir.filePath(file));
}

QPalette darkPalette()
{
    using namespace plota::theme;
    QPalette p;
    p.setColor(QPalette::Window, kBg1);
    p.setColor(QPalette::WindowText, kText);
    p.setColor(QPalette::Base, QColor(0x12, 0x19, 0x2F));
    p.setColor(QPalette::AlternateBase, kSurface);
    p.setColor(QPalette::Text, kText);
    p.setColor(QPalette::PlaceholderText, kTextMuted);
    p.setColor(QPalette::Button, kSurfaceHi);
    p.setColor(QPalette::ButtonText, kText);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, QColor(0x08, 0x91, 0xB2));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::ToolTipBase, kSurfaceHi);
    p.setColor(QPalette::ToolTipText, kText);
    p.setColor(QPalette::Link, kAccent);
    p.setColor(QPalette::Disabled, QPalette::Text, kTextMuted);
    p.setColor(QPalette::Disabled, QPalette::WindowText, kTextMuted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, kTextMuted);
    return p;
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("PlotaGame"));
    QApplication::setOrganizationName(QStringLiteral("Plota"));
    QApplication::setApplicationDisplayName(QStringLiteral("Plota"));
    QApplication::setApplicationVersion(QStringLiteral(PLOTA_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/plota.png")));
    qRegisterMetaType<plota::Move>();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Plota - classic board games with AI and LAN multiplayer"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption dataDirOption(QStringLiteral("data-dir"), QStringLiteral("Store accounts and settings in <dir>."), QStringLiteral("dir"));
    QCommandLineOption langOption(QStringLiteral("lang"), QStringLiteral("Interface language (en, fa)."), QStringLiteral("code"));
    QCommandLineOption smokeOption(QStringLiteral("smoke-test"), QStringLiteral("Run a quick self-test and exit."));
    QCommandLineOption shotsOption(QStringLiteral("screenshots"), QStringLiteral("Render all screens into <dir> and exit."), QStringLiteral("dir"));
    QCommandLineOption audioOption(QStringLiteral("render-audio"),
                                   QStringLiteral("Write every sound effect and a sample of each music style as WAV files into <dir> and exit."),
                                   QStringLiteral("dir"));
    QCommandLineOption onlyOption(QStringLiteral("only"),
                                  QStringLiteral("With --screenshots: just these groups (home, boards, coach, mines, spades, uno, online, pages)."),
                                  QStringLiteral("groups"));
    QCommandLineOption sizeOption(QStringLiteral("size"), QStringLiteral("With --screenshots: window size, e.g. 1280x800."), QStringLiteral("size"));
    parser.addOptions({ dataDirOption, langOption, smokeOption, shotsOption, onlyOption, sizeOption, audioOption });
    parser.process(application);

    if (parser.isSet(audioOption)) {
        QStringList report;
        const bool ok = plota::SoundEngine::exportSamples(parser.value(audioOption), 40.0, &report);
        for (const QString& line : report)
            std::printf("%s\n", qPrintable(line));
        return ok ? 0 : 1;
    }

    loadFonts();
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setPalette(darkPalette());
    QApplication::setFont(plota::theme::font(10));
    application.setStyleSheet(plota::theme::styleSheet());

    if (parser.isSet(smokeOption) || parser.isSet(shotsOption)) {
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        std::setvbuf(stderr, nullptr, _IONBF, 0);
    }
    // The audio thread must stop while the application object still exists.
    auto finish = [](int code) {
        plota::app().sound().shutdown();
        return code;
    };
    if (parser.isSet(smokeOption)) {
        plota::applyLanguage(QStringLiteral("en"));
        return finish(plota::runSmokeTest());
    }
    if (parser.isSet(shotsOption)) {
        const QString language = parser.value(langOption).isEmpty() ? QStringLiteral("en") : parser.value(langOption);
        plota::applyLanguage(language);
        const QStringList side = parser.value(sizeOption).split(QLatin1Char('x'));
        const QSize size = side.size() == 2 ? QSize(side[0].toInt(), side[1].toInt()) : QSize(1440, 900);
        return finish(plota::runScreenshots(parser.value(shotsOption), language, parser.value(onlyOption), size));
    }

    plota::app().initialize(parser.value(dataDirOption));
    const QString language = parser.isSet(langOption) ? parser.value(langOption) : plota::app().language();
    plota::applyLanguage(language);
    plota::app().tryResumeSession();

    plota::MainWindow window;
    window.show();
    // Open the sound device in the background once the window is up.
    QTimer::singleShot(300, &window, [] { plota::app().sound().prepare(); });
    return finish(application.exec());
}
