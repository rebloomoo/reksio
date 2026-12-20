#pragma once
// the system language as CLanguageOSVer reads it: GetLocaleInfoA(LOCALE_SYSTEM_DEFAULT,
// LOCALE_ILANGUAGE) gives four hex digits of the LANGID ("0415" for Polish)
#include <string>

namespace bloomoo::platform {

// windows: that call; elsewhere the first preferred locale (SDL) as its primary LANGID with the
// default sublanguage, "" when unknown. BLOOMOO_LANGID overrides (tests, debugging)
std::string systemLanguageId();

}
