#pragma once
// sdl scancodes -> DirectInput DIK_ codes the engine and scripts use
#include <SDL3/SDL_scancode.h>

namespace bloomoo::platform {

int dikFromSdl(SDL_Scancode sc);

}
