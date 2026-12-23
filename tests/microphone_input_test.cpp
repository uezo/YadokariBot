// c++ -std=c++17 -pthread -Itests/host/microphone -Itests/host -Isrc tests/microphone_input_test.cpp src/MicrophoneInput.cpp -o /tmp/microphone_input_test
#include "MicrophoneInput.h"
#include <M5Unified.h>

#include <cassert>

using namespace yadokaribot;

static void testCaptureChanges(MicrophoneInput& mic) {
    int16_t frame[4]{};
    auto restart = [&] {
        mic.setMuted(true);
        mic.setMuted(false);
        assert(mic.startCapture());
        M5.Mic.waitForRequest();
    };

    // The old frame has been copied, but the consumer has not returned it yet.
    M5.Mic.finish(66);
    mic_test::afterReceive = restart;
    assert(!mic.dequeueFrame(frame));
    mic_test::afterReceive = {};

    for (int i = 0; i < 8; ++i) {
        M5.Mic.finish(70 + i);
        M5.Mic.pending.load()[0] = 99;  // The next frame is only partially recorded.
        if (i % 2) {
            restart();
        } else {
            mic.stopCapture();  // Half-duplex switch, without muting.
            assert(!mic.isMuted() && !M5.Mic.running);
            assert(mic.startCapture());
            M5.Mic.waitForRequest();
        }
        assert(!mic.dequeueFrame(frame));
    }
    M5.Mic.failNextRecord = true;
    M5.Mic.finish(100);
    assert(!M5.Mic.failNextRecord.load());
    assert(mic.dequeueFrame(frame));
    for (int16_t sample : frame) assert(sample == 100);
    assert(!mic.dequeueFrame(frame));
}

static void testQueuePressure(MicrophoneInput& mic) {
    constexpr int depth = MicrophoneInput::kQueueDepth;
    int16_t frame[4]{};
    for (int i = 0; i < depth + 3; ++i) M5.Mic.finish(i);
    for (int i = 3; i < depth + 3; ++i) {
        assert(mic.dequeueFrame(frame));
        for (int16_t sample : frame) assert(sample == i);
    }
    assert(!mic.dequeueFrame(frame));

    // The consumer drains the full queue before the producer can discard a frame.
    for (int i = 0; i < depth; ++i) M5.Mic.finish(i);
    mic_test::afterFull = [&] {
        for (int i = 0; i < depth; ++i) assert(mic.dequeueFrame(frame));
    };
    M5.Mic.finish(123);
    mic_test::afterFull = {};
    assert(mic.dequeueFrame(frame));
    for (int16_t sample : frame) assert(sample == 123);
    assert(!mic.dequeueFrame(frame));
}

static void testPushToTalkModes(MicrophoneInput& mic) {
    // A speaker pause leaves continuous input enabled and PTT unavailable.
    assert(mic.mode() == MicrophoneMode::Continuous && !mic.isCapturing());
    assert(!mic.startPushToTalk());
    mic.setMuted(true);
    M5.Mic.failBegin = true;
    assert(!mic.startPushToTalk() && mic.mode() == MicrophoneMode::Muted);
    M5.Mic.failBegin = false;
    mic_test::failTask = true;
    assert(!mic.startPushToTalk() && mic.mode() == MicrophoneMode::Muted);
    assert(!mic.isCapturing() && !M5.Mic.running);
    mic_test::failTask = false;

    assert(mic.startPushToTalk());
    assert(mic.mode() == MicrophoneMode::PushToTalk && mic.isCapturing());
    assert(mic.isMuted() && mic.isPushToTalkActive());
    assert(!mic.startCapture() && !mic.startPushToTalk());
    M5.Mic.waitForRequest();
    M5.Mic.finish(42);
    int16_t frame[4]{};
    assert(!mic.dequeueFrame(frame));
    auto recording = mic.finishPushToTalk();
    assert(recording.samples == 4 && recording.pcm.get()[0] == 42);
    assert(mic.mode() == MicrophoneMode::Muted && !mic.isCapturing());

    for (bool muted : {true, false}) {
        assert(mic.startPushToTalk());
        mic.setMuted(muted);
        assert(mic.mode() == (muted ? MicrophoneMode::Muted : MicrophoneMode::Continuous));
        assert(!mic.isCapturing() && !mic.finishPushToTalk().pcm);
    }
}

int main() {
    MicrophoneInput mic;
    const MicrophoneInput& status = mic;
    assert(!status.isReady() && status.isMuted() && !mic.startCapture());
    mic.configure(0, 0, 0);
    assert(mic.begin() && !mic.isMuted() && mic.startCapture());
    M5.Mic.waitForRequest();
    assert(M5.Mic.config().sample_rate == defaults::kMicSampleRate);
    assert(M5.Mic.config().magnification == defaults::kMicMagnification);
    assert(M5.Mic.samples == defaults::kMicFrameSamples);

    // Reconfiguration retires old buffers and honors the bot's startup mute.
    mic.configure(8000, 7, 4);
    assert(!status.isReady() && !M5.Mic.running && !mic.isCapturing());
    assert(mic.begin(true) && status.isReady() && status.isMuted());
    assert(!mic.startCapture() && !M5.Mic.running);
    mic.setMuted(false);
    assert(!status.isMuted() && !status.isCapturing() && !M5.Mic.running);
    assert(mic.startCapture() && mic.startCapture());
    M5.Mic.waitForRequest();
    assert(M5.Mic.config().sample_rate == 8000 && M5.Mic.config().magnification == 7);
    assert(M5.Mic.samples == 4);
    int16_t frame[4]{};
    assert(!mic.dequeueFrame(frame));
    M5.Mic.finish(12);
    assert(mic.dequeueFrame(frame));
    for (int16_t sample : frame) assert(sample == 12);

    // Leave one queued and one unfinished frame, then mute without completing either.
    M5.Mic.finish(33);
    M5.Mic.pending.load()[0] = 44;
    mic.setMuted(true);
    assert(status.isMuted() && !status.isCapturing() && !M5.Mic.running);
    assert(!mic.dequeueFrame(frame) && !mic.startCapture());
    mic.setMuted(false);
    assert(mic.startCapture());
    M5.Mic.waitForRequest();
    assert(!mic.dequeueFrame(frame));
    M5.Mic.finish(55);
    assert(mic.dequeueFrame(frame));
    for (int16_t sample : frame) assert(sample == 55);
    testCaptureChanges(mic);
    testQueuePressure(mic);
    mic.stopCapture();
    assert(!status.isMuted() && !status.isCapturing() && status.isReady());
    testPushToTalkModes(mic);

    M5.Mic.failBegin = true;
    assert(!mic.startCapture() && !mic.isCapturing());
    M5.Mic.failBegin = false;
    mic_test::failTask = true;
    assert(!mic.startCapture() && !M5.Mic.running && !mic.isCapturing());
    mic_test::failTask = false;
    assert(mic.startCapture());
    mic_test::failQueue = true;
    assert(!mic.begin(false) && !mic.isReady() && mic.isMuted() && !M5.Mic.running);
    mic_test::failQueue = false;
    M5.Mic.enabled = false;
    assert(!mic.begin(false) && mic.isMuted() && !mic.isReady());
    mic_test::worker.join();
}
