#include "FaceController.h"

#include <Arduino.h>
#include <cmath>
#include <strings.h>

namespace yadokaribot {

void FaceController::setExpression(Expression expr, uint32_t durationMs) {
    setExpression(expr, ExpressionSource::Direct, durationMs);
}

void FaceController::setExpression(Expression expr, ExpressionSource source, uint32_t durationMs) {
    std::lock_guard<std::mutex> lock(expressionMutex_);
    // An idle reaction may only borrow the default face.
    if (source == ExpressionSource::Idle &&
        (source_ != ExpressionSource::Direct || expression_ != Expression::Neutral)) return;
    expression_ = expr;
    source_ = source;
    if (durationMs && expr != Expression::Neutral) revertAtMs_ = millis() + durationMs;
    else revertAtMs_.reset();
}

bool FaceController::resolveExpression(const char* name, Expression& out) {
    if (!name || !*name) return false;

    static constexpr struct {
        const char* name;
        Expression expression;
    } faces[] = {
        {"neutral", Expression::Neutral},
        {"happy", Expression::Happy},
        {"surprised", Expression::Surprised},
        {"struggling", Expression::Struggling},
        {"sleepy", Expression::Sleepy},
        {"walking", Expression::Walking},
        {"angry", Expression::Angry},
    };
    for (const auto& face : faces) {
        if (strcasecmp(name, face.name) == 0) {
            out = face.expression;
            return true;
        }
    }
    return false;
}

void FaceController::setConversationExpression(const char* name) {
    Expression expression;
    if (resolveExpression(name, expression)) {
        setExpression(expression, ExpressionSource::Conversation);
    }
}

void FaceController::clearExpression(ExpressionSource source) {
    std::lock_guard<std::mutex> lock(expressionMutex_);
    if (source_ == source) {
        expression_ = Expression::Neutral;
        source_ = ExpressionSource::Direct;
        revertAtMs_.reset();
    }
}

Expression FaceController::expression() const {
    std::lock_guard<std::mutex> lock(expressionMutex_);
    return expression_;
}

void FaceController::setGaze(float x, float y) {
    if (x < -1.0f) x = -1.0f;
    if (x > 1.0f) x = 1.0f;
    if (y < -1.0f) y = -1.0f;
    if (y > 1.0f) y = 1.0f;
    gazeX_ = x;
    gazeY_ = y;
}

void FaceController::setAudioAmplitude(float amplitude) {
    if (amplitude < 0.0f) amplitude = 0.0f;
    if (amplitude > 1.0f) amplitude = 1.0f;
    audioAmplitude_ = amplitude;
}

void FaceController::update(uint32_t nowMs, bool poseActive, bool drawFace) {
    Expression expression;
    {
        std::lock_guard<std::mutex> lock(expressionMutex_);
        if ((source_ == ExpressionSource::ManualPose && !poseActive) ||
            (revertAtMs_ && static_cast<int32_t>(nowMs - *revertAtMs_) >= 0)) {
            revertAtMs_.reset();
            source_ = ExpressionSource::Direct;
            expression_ = Expression::Neutral;
        }
        expression = expression_;
    }

    if (!drawFace) {
        redrawOnResume_ = true;
        return;
    }
    if (!display_ || !display_->isReady()) return;
    if (!redrawOnResume_ && nowMs - lastFrameMs_ < 33) return;  // ~30 FPS
    redrawOnResume_ = false;
    lastFrameMs_ = nowMs;

    bool blinking = false;
    if (expression == Expression::Neutral || expression == Expression::Walking) {
        // Measure the first interval from boot, then from the previous blink.
        if (nowMs - blinkStartedMs_.value_or(0) >= blinkIntervalMs_) {
            blinkStartedMs_ = nowMs;
            blinkIntervalMs_ = 2800 + (nowMs % 2200);
        }
        blinking = blinkStartedMs_ && nowMs - *blinkStartedMs_ < 140;
    }

    render(nowMs, blinking, expression);
}

void FaceController::render(uint32_t nowMs, bool blinking, Expression expression) {
    display_->clear();

    const float t = nowMs * 0.001f;
    const int16_t w = display_->width();
    const int16_t h = display_->height();
    const int16_t lxBase = w / 4 + 2;
    const int16_t rxBase = (w * 3) / 4 - 2;
    const int16_t cyBase = h / 2 - 2;

    if (expression == Expression::Struggling) {
        // Shaking "> <" panic eyes when flipped upside down
        int16_t jitterX = static_cast<int16_t>(std::sin(t * 32.0f) * 3.0f);
        int16_t jitterY = static_cast<int16_t>(std::cos(t * 27.0f) * 2.0f);
        int16_t lx = lxBase + jitterX;
        int16_t rx = rxBase + jitterX;
        int16_t cy = cyBase + jitterY;

        for (int16_t dy = -1; dy <= 1; ++dy) {
            // Left ">"
            display_->drawLine(lx - 12, cy - 12 + dy, lx + 8, cy + dy, true);
            display_->drawLine(lx - 12, cy + 12 + dy, lx + 8, cy + dy, true);
            // Right "<"
            display_->drawLine(rx + 12, cy - 12 + dy, rx - 8, cy + dy, true);
            display_->drawLine(rx + 12, cy + 12 + dy, rx - 8, cy + dy, true);
        }
        display_->flush();
        return;
    }

    if (expression == Expression::Happy) {
        // Cheerful "^ ^" curved eyes
        int16_t bounce = static_cast<int16_t>(std::sin(t * 7.0f) * 3.0f);
        int16_t cy = cyBase + bounce;
        for (int16_t dy = -1; dy <= 1; ++dy) {
            display_->drawLine(lxBase - 14, cy + 6 + dy, lxBase, cy - 8 + dy, true);
            display_->drawLine(lxBase, cy - 8 + dy, lxBase + 14, cy + 6 + dy, true);
            display_->drawLine(rxBase - 14, cy + 6 + dy, rxBase, cy - 8 + dy, true);
            display_->drawLine(rxBase, cy - 8 + dy, rxBase + 14, cy + 6 + dy, true);
        }
        display_->flush();
        return;
    }

    // Autonomous gentle gaze drift when neutral
    float gx = gazeX_;
    float gy = gazeY_;
    if (expression == Expression::Neutral) {
        gx += std::sin(t * 0.9f) * 0.55f;
        gy += std::cos(t * 0.6f) * 0.30f;
    }

    const int16_t eyeW = (expression == Expression::Surprised) ? 32 : 28;
    int16_t eyeH = 34;
    if (blinking) {
        eyeH = 4;
    } else if (expression == Expression::Sleepy) {
        eyeH = 12;
    } else if (expression == Expression::Surprised) {
        eyeH = 42;
    } else {
        eyeH = 34 + static_cast<int16_t>(audioAmplitude_ * 8.0f);
    }

    int16_t lx = lxBase + static_cast<int16_t>(gx * 7.0f);
    int16_t rx = rxBase + static_cast<int16_t>(gx * 7.0f);
    int16_t cy = cyBase + static_cast<int16_t>(gy * 4.0f);

    display_->fillRoundRect(lx - eyeW / 2, cy - eyeH / 2, eyeW, eyeH, 8, true);
    display_->fillRoundRect(rx - eyeW / 2, cy - eyeH / 2, eyeW, eyeH, 8, true);

    if (!blinking && eyeH >= 16) {
        int16_t px = static_cast<int16_t>(gx * 4.0f);
        int16_t py = static_cast<int16_t>(gy * 3.0f);
        int16_t pr = (expression == Expression::Surprised) ? 4 : 6;
        display_->fillCircle(lx + px, cy + py, pr, false);
        display_->fillCircle(rx + px, cy + py, pr, false);
    }

    if (expression == Expression::Angry) {
        // Trim the normal eye silhouettes, from high outside to low at the nose.
        const int16_t top = cy - eyeH / 2;
        for (int16_t column = 0; column < eyeW; ++column) {
            const int16_t cutHeight = 2 + column / 2;
            const int16_t leftX = lx - eyeW / 2 + column;
            const int16_t rightX = rx - eyeW / 2 + (eyeW - 1 - column);
            display_->drawLine(leftX, top, leftX, top + cutHeight - 1, false);
            display_->drawLine(rightX, top, rightX, top + cutHeight - 1, false);
        }
    }

    display_->flush();
}

}  // namespace yadokaribot
