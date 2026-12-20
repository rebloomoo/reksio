#pragma once
// the unit tests' own save root (tests/main.cpp): set for the whole run before any test, so nothing a test does reaches
// the user's application data (tilemenu.h setDesktopSaveRoot). a test that sets a root of its own puts this one back
#include <string>

namespace bloomoo::tests {
const std::string& testSaveRoot();
}
