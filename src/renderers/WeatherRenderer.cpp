#include "WeatherRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace yadokaribot::renderers {
namespace {

constexpr int kIconSize = 16;
constexpr uint8_t kSun[] = {
    0x01,0x00, 0x01,0x00, 0x20,0x08, 0x13,0x90, 0x07,0xc0, 0x0f,0xe0, 0x0f,0xe0, 0x6f,0xec,
    0x0f,0xe0, 0x0f,0xe0, 0x07,0xc0, 0x13,0x90, 0x20,0x08, 0x01,0x00, 0x01,0x00, 0x00,0x00
};
constexpr uint8_t kCloud[] = {
    0x00,0x00, 0x00,0x00, 0x03,0xc0, 0x07,0xe0, 0x0f,0xf0, 0x3f,0xf0, 0x7f,0xfc, 0x7f,0xfe,
    0x7f,0xfe, 0x7f,0xfe, 0x3f,0xfc, 0x00,0x00, 0x00,0x00, 0x00,0x00, 0x00,0x00, 0x00,0x00
};
constexpr uint8_t kRain[] = {
    0x00,0x00, 0x03,0xc0, 0x07,0xe0, 0x0f,0xf0, 0x3f,0xf0, 0x7f,0xfc, 0x7f,0xfe, 0x7f,0xfe,
    0x3f,0xfc, 0x00,0x00, 0x08,0x88, 0x11,0x10, 0x00,0x00, 0x04,0x44, 0x08,0x88, 0x00,0x00
};
constexpr uint8_t kSnow[] = {
    0x01,0x00, 0x05,0x40, 0x03,0x80, 0x21,0x08, 0x11,0x10, 0x29,0x28, 0x07,0xc0, 0x7f,0xfc,
    0x07,0xc0, 0x29,0x28, 0x11,0x10, 0x21,0x08, 0x03,0x80, 0x05,0x40, 0x01,0x00, 0x00,0x00
};

const uint8_t* findWeatherIcon(const char* condition) {
    if (!condition) return nullptr;
    if (!std::strcmp(condition, "sunny") || !std::strcmp(condition, "clear")) return kSun;
    if (!std::strcmp(condition, "cloudy") || !std::strcmp(condition, "overcast")) return kCloud;
    if (!std::strcmp(condition, "rain") || !std::strcmp(condition, "rainy")) return kRain;
    if (!std::strcmp(condition, "snow") || !std::strcmp(condition, "snowy")) return kSnow;
    return nullptr;
}

void drawWeatherIcon(DisplayCanvas& canvas, int x, int y, const uint8_t* icon, int scale) {
    for (int row = 0; row < kIconSize; ++row) {
        for (int col = 0; col < kIconSize; ++col) {
            if (icon[row * (kIconSize / 8) + col / 8] & (0x80 >> (col % 8))) {
                canvas.fillRect(x + col * scale, y + row * scale, scale, scale, TFT_WHITE);
            }
        }
    }
}

}  // namespace

bool renderWeather(JsonObjectConst content, DisplayCanvas& canvas) {
    const int width = canvas.width(), height = canvas.height();
    const uint8_t* icon = width >= kIconSize && height >= kIconSize
        ? findWeatherIcon(content["condition"].as<const char*>()) : nullptr;
    const int iconScale = width >= 64 && height >= 64 ? 2 : 1;
    const int iconSize = kIconSize * iconScale;
    const JsonVariantConst value = content["temperature_c"];
    const float temperatureC = value.is<float>() ? value.as<float>() : NAN;
    if (!std::isfinite(temperatureC)) {
        if (!icon) return false;
        drawWeatherIcon(canvas, (width - iconSize) / 2, (height - iconSize) / 2, icon, iconScale);
        return true;
    }

    char temperature[20];
    std::snprintf(temperature, sizeof(temperature), "%.4g C", static_cast<double>(temperatureC));
    const int labelWidth = std::strlen(temperature) * 6;
    const int iconSpace = iconSize + iconSize / 4;
    const bool beside = icon && width >= height && width >= iconSpace + labelWidth;
    const bool above = icon && !beside && height >= iconSpace + 8;
    const int availableWidth = width - (beside ? iconSpace : 0);
    const int availableHeight = height - (above ? iconSpace : 0);
    const int fit = std::min(availableWidth / labelWidth, availableHeight / 8);
    const int scale = std::max(1, std::min(3, fit));
    const int textWidth = labelWidth * scale;
    int textX = std::max(0, (availableWidth - textWidth) / 2);
    int textY = std::max(0, (availableHeight - 8 * scale) / 2);
    if (beside) {
        drawWeatherIcon(canvas, textX, (height - iconSize) / 2, icon, iconScale);
        textX += iconSpace;
    } else if (above) {
        drawWeatherIcon(canvas, (width - iconSize) / 2, textY, icon, iconScale);
        textY += iconSpace;
    }
    canvas.setTextSize(scale);
    canvas.drawString(temperature, textX, textY);

    // The default 6x8 font uses CP437, so draw the degree ring in the blank cell.
    const int degreeX = textX + textWidth - 10 * scale;
    const int degreeY = textY + 2 * scale - 1;
    if (degreeX + scale < width && degreeY + scale < height) {
        canvas.fillCircle(degreeX, degreeY, scale, TFT_WHITE);
        canvas.fillCircle(degreeX, degreeY, scale / 2, TFT_BLACK);
    }
    return true;
}

}  // namespace yadokaribot::renderers
