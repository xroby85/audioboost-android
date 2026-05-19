// ═══════════════════════════════════════════════════════════════
// AudioEngine.cpp — Oboe output + ring buffer + DSP processing
// ═══════════════════════════════════════════════════════════════
#include "AudioEngine.h"
#include <android/log.h>
#include <cstring>

#define LOG_TAG "AudioBoost"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

AudioEngine::AudioEngine() = default;

AudioEngine::~AudioEngine() {
    stop();
}

void AudioEngine::start() {
    if (mRunning.load()) return;

    oboe::AudioStreamBuilder builder;
    builder.setDirection(oboe::Direction::Output)
           .setPerformanceMode(oboe::PerformanceMode::LowLatency)
           .setSharingMode(oboe::SharingMode::Exclusive)
           .setFormat(oboe::AudioFormat::Float)
           .setChannelCount(oboe::ChannelCount::Stereo)
           .setSampleRate(48000)
           .setFramesPerCallback(DSPChain::BLOCKSIZE)
           .setDataCallback(this)
           .setFormatConversionAllowed(true);

    oboe::Result result = builder.openStream(mStream);
    if (result != oboe::Result::OK) {
        LOGE("Failed to open Oboe stream: %s", oboe::convertToText(result));
        return;
    }

    mSampleRate = mStream->getSampleRate();
    mDSPChain.prepare(mSampleRate);
    mDSPChain.reset();

    // Reset ring buffer
    mWritePos.store(0);
    mReadPos.store(0);

    result = mStream->requestStart();
    if (result != oboe::Result::OK) {
        LOGE("Failed to start Oboe stream: %s", oboe::convertToText(result));
        mStream->close();
        mStream.reset();
        return;
    }

    mRunning.store(true);
    LOGI("AudioEngine started: %d Hz, %d ch, block=%d",
         static_cast<int>(mSampleRate),
         mStream->getChannelCount(),
         DSPChain::BLOCKSIZE);
}

void AudioEngine::stop() {
    if (!mRunning.load()) return;
    mRunning.store(false);

    if (mStream) {
        mStream->stop();
        mStream->close();
        mStream.reset();
    }

    mDSPChain.reset();
    LOGI("AudioEngine stopped");
}

void AudioEngine::feedCaptureData(const float* data, int numFrames) {
    if (!mRunning.load()) return;

    int wPos = mWritePos.load(std::memory_order_relaxed);
    for (int i = 0; i < numFrames; i++) {
        int idx = (wPos + i) & (RING_SIZE - 1);
        mRingBuffer[idx * 2]     = data[i * 2];
        mRingBuffer[idx * 2 + 1] = data[i * 2 + 1];
    }
    mWritePos.store((wPos + numFrames) & (RING_SIZE - 1), std::memory_order_release);
}

void AudioEngine::setDSPParams(const DSPParams& params) {
    mDSPChain.setParams(params);
}

void AudioEngine::setPreferredDevice(int deviceId) {
    if (mStream && deviceId >= 0) {
        mStream->setDeviceId(deviceId);
    }
}

oboe::DataCallbackResult AudioEngine::onAudioReady(
    oboe::AudioStream* stream,
    void* audioData,
    int32_t numFrames) {

    auto* output = static_cast<float*>(audioData);
    int channels = stream->getChannelCount();
    int framesToProcess = std::min(numFrames, DSPChain::BLOCKSIZE);

    // Read from ring buffer
    int rPos = mReadPos.load(std::memory_order_relaxed);
    int wPos = mWritePos.load(std::memory_order_acquire);

    int available = (wPos - rPos + RING_SIZE) & (RING_SIZE - 1);
    int toRead = std::min(framesToProcess, available);

    if (toRead > 0) {
        for (int i = 0; i < toRead; i++) {
            int idx = (rPos + i) & (RING_SIZE - 1);
            output[i * 2]     = mRingBuffer[idx * 2];
            output[i * 2 + 1] = mRingBuffer[idx * 2 + 1];
        }
        mReadPos.store((rPos + toRead) & (RING_SIZE - 1), std::memory_order_release);
    }

    // Fill remaining with silence if underrun
    if (toRead < framesToProcess) {
        memset(output + toRead * 2, 0, (framesToProcess - toRead) * 2 * sizeof(float));
    }

    // Process DSP chain
    mDSPChain.process(output, framesToProcess);

    // If mono output requested, duplicate L to R
    if (channels == 1) {
        for (int i = 0; i < framesToProcess; i++) {
            output[i] = output[i * 2];
        }
    }

    return oboe::DataCallbackResult::Continue;
}

void AudioEngine::onErrorAfterClose(oboe::AudioStream* stream, oboe::Result error) {
    LOGE("Oboe stream error: %s", oboe::convertToText(error));
    mRunning.store(false);
}
