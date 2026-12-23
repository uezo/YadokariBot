#pragma once

#include <M5Unified.h>
#include "Language.h"
#include "StickFonts.h"

namespace stick {

inline const lgfx::IFont* displayFont(Language language, bool large) {
    switch (language) {
        case Language::Chinese: return large ? &glyphs::zh16 : &glyphs::zh12;
        case Language::Korean:  return large ? &glyphs::ko16 : &glyphs::ko12;
        default:                return large ? &glyphs::ja16 : &glyphs::ja12;
    }
}

}  // namespace stick
