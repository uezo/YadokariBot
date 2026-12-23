#pragma once

#include "DisplayAdapter.h"

#include <cstdint>
#include <mutex>
#include <optional>

namespace yadokaribot {

enum class Expression : uint8_t {
    Neutral = 0,
    Happy,
    Surprised,
    Struggling,
    Sleepy,
    Walking,
    Angry
};

enum class ExpressionSource : uint8_t { Direct, ManualPose, Conversation, Posture, Connection, Idle };

class FaceController {
public:
    FaceController() = default;

    void attachDisplay(DisplayAdapter* display) { display_ = display; }

    void setExpression(Expression expr, uint32_t durationMs = 0);
    void setExpression(Expression expr, ExpressionSource source, uint32_t durationMs = 0);
    // Native names only. An unknown name leaves the output and current face unchanged.
    static bool resolveExpression(const char* name, Expression& out);
    void setConversationExpression(const char* name);
    void clearExpression(ExpressionSource source);
    Expression expression() const;

    void setGaze(float x, float y);
    void setAudioAmplitude(float amplitude);

    void update(uint32_t nowMs, bool poseActive = true, bool drawFace = true);

private:
    void render(uint32_t nowMs, bool blinking, Expression expression);

    DisplayAdapter* display_ = nullptr;
    mutable std::mutex expressionMutex_;
    Expression expression_ = Expression::Neutral;
    ExpressionSource source_ = ExpressionSource::Direct;
    float gazeX_ = 0.0f;
    float gazeY_ = 0.0f;
    float audioAmplitude_ = 0.0f;

    uint32_t lastFrameMs_ = 0;
    bool redrawOnResume_ = false;
    std::optional<uint32_t> blinkStartedMs_;
    uint32_t blinkIntervalMs_ = 2500;
    std::optional<uint32_t> revertAtMs_;
};

}  // namespace yadokaribot
