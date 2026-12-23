#pragma once

#include "en.h"
#include "ja.h"
#include "zh.h"
#include "ko.h"

namespace stick::lang {

constexpr const Dictionary& dictionary(Language language) {
    switch (language) {
        case Language::Japanese: return Japanese;
        case Language::Chinese:  return Chinese;
        case Language::Korean:   return Korean;
        default:                 return English;
    }
}

}  // namespace stick::lang
