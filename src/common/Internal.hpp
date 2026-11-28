#pragma once

#include "sgl/Init.hpp"

namespace sgl::detail {

struct InitHintsState {
    Platform platform = Platform::Any;
    bool joystickHatButtons = true;
    bool cocoaChdirResources = true;
    bool cocoaMenubar = true;
    bool waylandLibdecor = true;
    AnglePlatformType anglePlatformType = AnglePlatformType::None;
};

InitHintsState& GetInitHints();
bool IsInitialized();
void ResetTimeBase();

// Globaler Eingabezustand (Definition in Input.cpp).
void BeginInputFrame();
void EndInputFrame();
void ResetInputStats();
void PushKeyPressed(i32 key);
void PushCharPressed(u32 codepoint);

} // namespace sgl::detail
