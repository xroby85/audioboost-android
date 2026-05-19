#pragma once
// ═══════════════════════════════════════════════════════════════
// AudioEngine.h — Oboe audio output + JNI PCM input
// ═══════════════════════════════════════════════════════════════
#include <oboe/Oboe.h>
#include <atomic>
#include <mutex>
#include "DSPChain.h"

class AudioEngine : public oboe::AudioStreamDataCallback {
public:
    AudioEngine();
    ~AudioEngine();

    void start();
    void stop();
    bool isRunning() const { return mRunning.load(); }

    // Called from JNI to feed captured PCM (interleaved float32 stereo)
    void feedCaptureData(const float* data, int numFrames);

    // Update DSP parameters from Kotlin
    void setDSPParams(const DSPParams& params);

    // Set output device
    void setPreferredDevice(int deviceId);

private:
    oboe::DataCallbackResult onAudioReady(
        oboe::AudioStream* stream,
        void* audioData,
        int32_t numFrames) override;

    void onErrorAfterClose(oboe::AudioStream* stream, oboe::Result error) override;

    std::shared_ptr<oboe::AudioStream> mStream;
    DSPChain mDSPChain;

    // Ring buffer for captured audio
    static constexpr int RING_SIZE = 16384; // Must be power of 2
    float mRingBuffer[RING_SIZE * 2] = {};  // Interleaved stereo
    std::atomic<int> mWritePos{0};
    std::atomic<int> mReadPos{0};

    std::atomic<bool> mRunning{false};
    std::mutex mMutex;

    double mSampleRate = 48000.0;
};
