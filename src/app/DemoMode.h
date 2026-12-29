#pragma once

#include <QSize>
#include <QString>

namespace plota {

// Headless self-test used by CI and the installer checks: builds the UI, lets the
// AI play a few moves of every game and verifies resources (fonts, translations).
int runSmokeTest();

// Renders the screens of the app into PNG files (used for the README and for visual checks).
// `only` limits it to some groups: home, boards, coach, mines, spades, uno, online, pages.
int runScreenshots(const QString& outputDir, const QString& language = QStringLiteral("en"), const QString& only = {},
                   const QSize& size = QSize(1440, 900));

} // namespace plota
