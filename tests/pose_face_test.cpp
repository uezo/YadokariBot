// c++ -std=c++17 -Itests/host -Isrc tests/pose_face_test.cpp src/{FaceController,MotionController,CrawlGait}.cpp -o /tmp/pose_face_test
#include "FaceController.h"
#include "MotionController.h"
#include "NameMap.h"

#include <array>
#include <cassert>
#include <initializer_list>

using namespace yadokaribot;

static uint32_t clockMs = 0;
unsigned long millis() { return clockMs; }

class EyeDisplay : public DisplayAdapter {
public:
    bool begin() override { return true; }
    bool isReady() const override { return true; }
    int16_t width() const override { return 128; }
    int16_t height() const override { return 64; }
    void clear() override {
        eyes = pupils = litLines = 0;
        cutDepth.fill(0);
    }
    void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, bool lit) override {
        assert(lit && eyes < 2);
        eyeX[eyes] = x;
        eyeTop = y;
        eyeWidth = w;
        eyeHeight = h;
        cornerRadius = r;
        ++eyes;
    }
    void fillCircle(int16_t, int16_t, int16_t r, bool lit) override {
        assert(!lit);
        pupilRadius = r;
        ++pupils;
    }
    void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, bool lit) override {
        if (lit) {
            ++litLines;
        } else {
            assert(x0 == x1 && x0 >= 0 && x0 < width());
            assert(y0 <= eyeTop && y1 >= eyeTop);
            cutDepth[x0] = y1 - eyeTop + 1;
        }
    }
    void drawText(int16_t, int16_t, const char*, bool) override {}
    void flush() override {}

    int eyes = 0, pupils = 0, litLines = 0;
    int eyeX[2] = {}, eyeTop = 0, eyeWidth = 0, eyeHeight = 0, cornerRadius = 0, pupilRadius = 0;
    std::array<int, 128> cutDepth{};
};

static void checkAngryAndNeutral() {
    FaceController face;
    EyeDisplay display;
    face.attachDisplay(&display);
    clockMs = 100;
    face.setExpression(Expression::Angry, 4000);
    face.clearExpression(ExpressionSource::ManualPose);
    face.update(clockMs, false);
    assert(face.expression() == Expression::Angry);
    assert(display.eyes == 2 && display.pupils == 2 && display.litLines == 0);
    assert(display.eyeWidth == 28 && display.eyeHeight == 34 && display.cornerRadius == 8 && display.pupilRadius == 6);
    // The top cut grows deeper towards the nose and mirrors across the face.
    const int left = display.eyeX[0];
    const int rightEdge = display.eyeX[1] + display.eyeWidth - 1;
    for (int dx = 0; dx < display.eyeWidth; ++dx) {
        assert(display.cutDepth[left + dx] == display.cutDepth[rightEdge - dx]);
        if (dx > 0) assert(display.cutDepth[left + dx] >= display.cutDepth[left + dx - 1]);
    }
    assert(display.cutDepth[left + display.eyeWidth - 1] > display.cutDepth[left] + 5);
    const int angryHeight = display.eyeHeight;

    face.setExpression(Expression::Neutral);
    face.update(clockMs = 500, true);
    assert(face.expression() == Expression::Neutral);
    for (const int depth : display.cutDepth) assert(depth == 0);
    assert(display.litLines == 0 && display.eyeHeight == angryHeight && display.pupilRadius == 6);
    const int openEyeX = display.eyeX[0];
    face.update(clockMs = 1800, true);
    assert(display.eyeX[0] != openEyeX);
    face.update(clockMs = 2500, true);
    assert(display.pupils == 0 && display.eyeHeight < angryHeight);
    face.update(clockMs = 2700, true);
    assert(display.pupils == 2 && display.eyeHeight == angryHeight);
    face.setExpression(Expression::Angry, 4000);
    face.update(clockMs += 4000, true);
    assert(face.expression() == Expression::Neutral);
}

static void checkBlinkRollover() {
    EyeDisplay display;
    FaceController face;
    face.attachDisplay(&display);
    face.update(40);
    assert(display.pupils == 2);  // No blink during the first 140 ms of uptime.

    // The 140 ms blink ends exactly when millis() wraps to zero.
    face.update(UINT32_MAX - 139);
    assert(display.pupils == 0);
    face.update(UINT32_MAX - 39);
    assert(display.pupils == 0);
    face.update(0);
    assert(display.pupils == 2);
    face.update(1000);
    assert(display.pupils == 2);

    // Miss the next scheduled blink while another screen or expression is visible.
    for (bool overlay : {true, false}) {
        FaceController hidden;
        hidden.attachDisplay(&display);
        hidden.update(UINT32_MAX - 6000);
        hidden.update(UINT32_MAX - 5500);
        assert(display.pupils == 2);
        if (!overlay) hidden.setExpression(Expression::Happy);
        hidden.update(UINT32_MAX - 5000, true, !overlay);
        hidden.update(100, true, !overlay);
        hidden.setExpression(Expression::Walking);
        hidden.update(200);
        assert(display.pupils == 0);
        hidden.update(340);
        assert(display.pupils == 2);
    }
}

static void checkConversationExpressions() {
    NameMap<Expression> names(FaceController::resolveExpression);
    Expression result = Expression::Neutral;
    assert(!names.add(nullptr, "happy") && !names.add("joy", nullptr));
    assert(!names.add("", "happy") && !names.add("joy", "unknown"));
    assert(names.add("joy", "Happy"));
    assert(names.add("sorrow", "struggling"));
    assert(names.add("relaxed", "sleepy"));
    assert(names.add("fun", "happy"));
    assert(names.resolve("JOY", result) && result == Expression::Happy);
    assert(names.resolve("sorrow", result) && result == Expression::Struggling);
    assert(names.resolve("relaxed", result) && result == Expression::Sleepy);
    assert(names.resolve("fun", result) && result == Expression::Happy);
    assert(names.resolve("SURPRISED", result) && result == Expression::Surprised);
    assert(!names.resolve("unknown", result) && result == Expression::Surprised);
    // An explicit alias takes precedence over an identical native name.
    assert(names.add("angry", "happy") && names.resolve("ANGRY", result) && result == Expression::Happy);
    assert(names.add("Angry", "sleepy") && names.resolve("angry", result) && result == Expression::Sleepy);

    FaceController face;
    EyeDisplay display;
    face.attachDisplay(&display);
    face.setConversationExpression("HaPpY");
    assert(face.expression() == Expression::Happy);
    face.setConversationExpression("neutral");
    assert(face.expression() == Expression::Neutral);
    face.setConversationExpression("angry");
    assert(face.expression() == Expression::Angry);
    face.setConversationExpression("walking");
    assert(face.expression() == Expression::Walking);
    face.setConversationExpression("sleepy");
    assert(face.expression() == Expression::Sleepy);
    face.setConversationExpression("surprised");
    assert(face.expression() == Expression::Surprised);
    face.setConversationExpression("Struggling");
    assert(face.expression() == Expression::Struggling);
    face.update(clockMs);
    assert(display.eyes == 0 && display.litLines == 12);  // Three strokes per segment of ><
    face.setConversationExpression(nullptr);
    face.setConversationExpression("");
    assert(face.expression() == Expression::Struggling);
    face.clearExpression(ExpressionSource::Conversation);
    assert(face.expression() == Expression::Neutral);

    // Unknown names and server-specific aliases must leave ownership and expiry intact.
    face.setExpression(Expression::Walking, 500);
    for (const char* name : {"unknown", "Joy", "sorrow", "relaxed", "fun"}) {
        Expression result = Expression::Angry;
        assert(!FaceController::resolveExpression(name, result));
        assert(result == Expression::Angry);
        face.setConversationExpression(name);
        face.clearExpression(ExpressionSource::Conversation);
        assert(face.expression() == Expression::Walking);
    }
    face.update(clockMs += 500);
    assert(face.expression() == Expression::Neutral);

    // A connection smile can expire exactly at the clock rollover.
    clockMs = UINT32_MAX - 1199;
    face.setExpression(Expression::Happy, ExpressionSource::Connection, 1200);
    face.clearExpression(ExpressionSource::Conversation);
    face.update(clockMs += 1199);
    assert(face.expression() == Expression::Happy);
    face.update(++clockMs);
    assert(face.expression() == Expression::Neutral);
}

int main() {
    checkAngryAndNeutral();
    checkBlinkRollover();
    checkConversationExpressions();
    MotionController motion;
    FaceController face;
    motion.standNeutral(MotionPriority::Autonomous);

    auto advance = [&](uint32_t ms) {
        clockMs += ms;
        motion.update(clockMs);
        face.update(clockMs, motion.hasManualRequest());
    };

    struct Pose {
        void (MotionController::*start)(float, MotionPriority);
        MotionAction action;
        Expression expression;
    };
    const Pose poses[] = {
        {&MotionController::crouch, MotionAction::Crouch, Expression::Sleepy},
        {&MotionController::dance, MotionAction::Dance, Expression::Happy},
        {&MotionController::wiggle, MotionAction::Wiggle, Expression::Happy},
    };
    for (uint32_t manualTimeout : {3000u, 0u}) {
        motion.configure(manualTimeout, 20);
        for (const auto& pose : poses) {
            (motion.*pose.start)(1, MotionPriority::ManualControl);
            face.setExpression(pose.expression, ExpressionSource::ManualPose);
            advance(9980);
            assert(motion.activeAction() == pose.action && face.expression() == pose.expression);
            advance(20);
            assert(!motion.hasManualRequest());
            assert(motion.activeAction() == MotionAction::Neutral && face.expression() == Expression::Neutral);
        }
    }

    motion.configure(3000, 20);
    motion.dance();
    face.setExpression(Expression::Happy, ExpressionSource::ManualPose);
    advance(9000);
    motion.wiggle(1, MotionPriority::ManualControl);
    face.setExpression(Expression::Happy, ExpressionSource::ManualPose);
    advance(8000);
    assert(motion.activeAction() == MotionAction::Wiggle && face.expression() == Expression::Happy);
    // A later face button can select the same eyes. It keeps its own duration.
    face.setExpression(Expression::Happy, 4000);
    advance(2000);
    assert(!motion.hasManualRequest() && face.expression() == Expression::Happy);
    advance(2000);
    assert(face.expression() == Expression::Neutral);

    motion.crouch();
    face.setExpression(Expression::Sleepy, ExpressionSource::ManualPose);
    advance(4000);
    motion.standNeutral(MotionPriority::ManualControl);
    face.setExpression(Expression::Neutral);
    advance(20);
    assert(motion.activeAction() == MotionAction::Neutral && face.expression() == Expression::Neutral);
    advance(6000);
    assert(motion.activeAction() == MotionAction::Neutral && face.expression() == Expression::Neutral);

    motion.walkForward();
    face.setExpression(Expression::Walking, ExpressionSource::ManualPose);
    advance(2980);
    assert(motion.activeAction() == MotionAction::Move && face.expression() == Expression::Walking);
    advance(20);
    assert(motion.activeAction() == MotionAction::Neutral && face.expression() == Expression::Neutral);

    motion.configure(0, 20);
    // The Wi-Fi remote sends calibrated joint angles for crouch; its sliders latch.
    const float crouchAngles[] = {50, 130, 50, 130};
    motion.setJointAngles(crouchAngles, 4, MotionPriority::ManualControl, MotionController::kManualPoseDurationMs);
    advance(9980);
    assert(motion.activeAction() == MotionAction::DirectJoints);
    advance(20);
    assert(motion.activeAction() == MotionAction::Neutral);
    motion.setJointAngles(crouchAngles, 4, MotionPriority::ManualControl, MotionController::kManualPoseDurationMs);
    advance(4000);
    motion.setJointAngle(0, 70);
    advance(12000);
    assert(motion.hasManualRequest() && motion.activeAction() == MotionAction::DirectJoints);

    motion.walkForward();
    face.setExpression(Expression::Walking, ExpressionSource::ManualPose);
    face.clearExpression(ExpressionSource::Conversation);
    advance(12000);
    assert(motion.hasManualRequest() && face.expression() == Expression::Walking);
    face.setExpression(Expression::Happy, ExpressionSource::Conversation);
    motion.clearPriority(MotionPriority::ManualControl);
    advance(20);
    assert(face.expression() == Expression::Happy);
    face.setExpression(Expression::Struggling, ExpressionSource::Posture);
    face.clearExpression(ExpressionSource::Conversation);
    advance(20);
    assert(face.expression() == Expression::Struggling);
    face.setExpression(Expression::Sleepy, ExpressionSource::Idle, 500);
    assert(face.expression() == Expression::Struggling);
    face.clearExpression(ExpressionSource::Posture);
    assert(face.expression() == Expression::Neutral);
    face.setExpression(Expression::Surprised, ExpressionSource::Idle, 500);
    assert(face.expression() == Expression::Surprised);
    face.setExpression(Expression::Happy, ExpressionSource::Conversation);
    face.clearExpression(ExpressionSource::Idle);
    advance(500);
    assert(face.expression() == Expression::Happy);

    motion.wiggle(0.5f, MotionPriority::Autonomous);
    motion.dance(1, MotionPriority::Conversation);
    advance(12000);
    assert(motion.activeAction() == MotionAction::Dance);
    motion.clearPriority(MotionPriority::Conversation);
    advance(20);
    assert(motion.activeAction() == MotionAction::Wiggle);
}
