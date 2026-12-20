#include "platform/launcher.h"

#include "engine/cmdline.h"
#include "engine/game.h"
#include "objects/system.h"
#include "objects/variable.h"


namespace bloomoo::platform {

// every token against "-" + name, then "/" + name (operator== 0x100fd670 is strcmp)
bool hasToken(const std::vector<std::string>& tokens, const std::string& name) {
    for (const std::string& t : tokens)
        if (t == "-" + name || t == "/" + name) return true;
    return false;
}

LaunchOptions launchOptions(const std::vector<std::string>& tokens) {
    LaunchOptions o;
    // CCommandLine6(char*) and its parse (engine/cmdline.cpp); the size stays 800 x 600
    engine::CommandLine6 cl(tokens);
    o.window = cl.isWindowMode();
    // riu's "pf" (+0x2f, isPageFlippingEnabled 0x1000d6f0); risp's CCommandLine6 has no such flag
    o.pageFlip = !o.window && engine::game().refreshRegions == 2 && cl.isPageFlippingEnabled();
    // riwc: Wehikul.exe's WinMain 0x402540 reads isWindowMode and getResolution only; its CCommandLine6 has no
    // noframe and no delay
    if (!engine::game().commandLine) {
        o.noFrame = cl.isNoFrame();
        o.delay = cl.getDelay();
    }
    // not an exe switch: the rewrite starts windowed, this asks for the exe's fullscreen
    o.fullscreen = hasToken(tokens, "fullscreen") && !o.window;
    return o;
}

std::string windowTitle() {
    std::string t = objects::bloomooIniMain("TITLE");
    if (t.empty()) t = "AidemMedia";
    return t;
}

bool isLButtonDblClk(int button, int clicks) { return button == 0 && clicks >= 2 && clicks % 2 == 0; }

}
