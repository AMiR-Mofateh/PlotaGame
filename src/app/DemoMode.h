#pragma once

#include <QString>

namespace plota {

// Headless self-test used by CI and the installer checks: builds the UI, lets the
// AI play a few moves of every game and verifies resources (fonts, translations).
int runSmokeTest();

// Renders every screen of the app into PNG files (used for the README and for visual checks).
int runScreenshots(const QString& outputDir, const QString& language = QStringLiteral("en"));

} // namespace plota
