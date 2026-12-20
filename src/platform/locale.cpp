#include "platform/locale.h"

#include <cstdlib>
#include <cstring>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#else
#include <SDL3/SDL_locale.h>
#include <SDL3/SDL_stdinc.h>
#endif

namespace bloomoo::platform {

namespace {

std::string queryLanguageId() {
#ifdef _WIN32
    char buf[256] = {};
    GetLocaleInfoA(LOCALE_SYSTEM_DEFAULT, LOCALE_ILANGUAGE, buf, 0xff);
    return buf;
#else
    // MAKELANGID(primary, SUBLANG_DEFAULT) for the languages a LANGID table needs here; any
    // other language reads like an unlisted windows one
    static const std::pair<const char*, const char*> ids[] = {
        {"cs", "0405"}, {"bg", "0402"}, {"ro", "0418"}, {"ru", "0419"}, {"hu", "040e"},
        {"sk", "041b"}, {"pl", "0415"}, {"uk", "0422"}, {"en", "0409"}, {"de", "0407"},
    };
    int n = 0;
    std::string id;
    if (SDL_Locale** l = SDL_GetPreferredLocales(&n)) {
        if (n > 0 && l[0] && l[0]->language)
            for (auto& [lang, code] : ids)
                if (std::strcmp(l[0]->language, lang) == 0) id = code;
        SDL_free(l);
    }
    return id;
#endif
}

}  // namespace

// the os is asked once per process, as CLanguageOSVer reads it once at startup. this also keeps
// the query (corefoundation on mac, not fork safe) out of forked test children: the first call
// fills it in the parent, before any fork
std::string systemLanguageId() {
    static const std::string os = queryLanguageId();
    if (const char* o = std::getenv("BLOOMOO_LANGID")) return o;
    return os;
}

}
