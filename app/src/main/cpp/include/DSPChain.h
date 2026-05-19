#pragma once
// ═══════════════════════════════════════════════════════════════
// DSPChain.h — Complete AudioBoost DSP processing chain
// Input Trim → 3-Band EQ → 5-Band PEQ → Exciter → De-esser
// → Spectral Upscaler → Compressor → Stereo → Ambience → Limiter
// ═══════════════════════════════════════════════════════════════
#include <cmath>
#include <cstring>
#include <algorithm>
#include <mutex>
#include "BiquadFilter.h"
#include "Compressor.h"
#include "Ambience.h"
#include "BinauralSurround.h"

struct DSPParams {
    float inputDB     = 0.0f;
    float bassDB      = 4.0f;
    float trebleDB    = 3.0f;
    float presenceDB  = 3.0f;
    float exciter     = 0.30f;
    float threshDB    = -22.0f;
    float ratio       = 5.0f;
    float makeupDB    = 7.0f;
    float parallelMix = 0.40f;
    float stereoWidth = 1.50f;
    float haasMs      = 12.0f;
    float outputDB    = 1.0f;
    float deesserDB   = 0.0f;
    float upscale     = 0.0f;
    float ambienceWet = 0.0f;
    float ambienceRoom= 0.50f;
    float ambienceDamp= 0.45f;
    float ambiencePre = 15.0f;
    float surroundStr = 0.0f;
    float masterVol   = 1.0f;

    // 5-band parametric EQ
    struct PEQBand {
        float freq    = 1000.0f;
        float gainDB  = 0.0f;
        float Q       = 1.4f;
        bool  enabled = false;
    };
    PEQBand peq[5] = {
        {80.0f,  0.0f, 1.4f, false},
        {250.0f, 0.0f, 1.4f, false},
        {1000.0f,0.0f, 1.4f, false},
        {4000.0f,0.0f, 1.4f, false},
        {12000.0f,0.0f,1.4f, false}
    };
};

class DSPChain {
public:
    static constexpr int BLOCKSIZE = 1024;
    static constexpr int CHANNELS  = 2;

    DSPChain() = default;

    void prepare(double sampleRate) {
        mSampleRate = sampleRate;
        std::lock_guard<std::mutex> lock(mMutex);

        // 3-band tone
        mBassLP.prepare(sampleRate);
        mBassLP.setParameters(BiquadType::LowPass, 200.0, 0.707, 0.0);
        mTrebleHP.prepare(sampleRate);
        mTrebleHP.setParameters(BiquadType::HighPass, 8000.0, 0.707, 0.0);
        mPresenceBP.prepare(sampleRate);
        mPresenceBP.setParameters(BiquadType::BandPass, 3500.0, 1.0, 0.0);

        // Exciter HP 3500Hz
        mExciterHP.prepare(sampleRate);
        mExciterHP.setParameters(BiquadType::HighPass, 3500.0, 0.707, 0.0);

        // De-esser bandpass 5-9kHz
        mDeesserBP.prepare(sampleRate);
        mDeesserBP.setParameters(BiquadType::BandPass, 6500.0, 1.5, 0.0);

        // Spectral upscaler: source bandpass 12-18kHz
        mUpSrcBP.prepare(sampleRate);
        mUpSrcBP.setParameters(BiquadType::BandPass, 15000.0, 1.0, 0.0);
        // Output HP 16kHz
        mUpHP.prepare(sampleRate);
        mUpHP.setParameters(BiquadType::HighPass, 16000.0, 0.707, 0.0);
        // Presence shimmer source 6-12kHz
        mUpPrsBP.prepare(sampleRate);
        mUpPrsBP.setParameters(BiquadType::BandPass, 8500.0, 1.0, 0.0);
        // Presence shimmer output HP 9kHz
        mUpPrsHP.prepare(sampleRate);
        mUpPrsHP.setParameters(BiquadType::HighPass, 9000.0, 0.707, 0.0);

        // Parametric EQ bands
        for (int i = 0; i < 5; i++) {
            mPEQ[i].prepare(sampleRate);
            mPEQ[i].setParameters(BiquadType::Peaking,
                mParams.peq[i].freq, mParams.peq[i].Q, mParams.peq[i].gainDB);
        }

        // Compressor
        mCompressor.prepare(sampleRate, BLOCKSIZE);
        Compressor::Params cp;
        cp.thresholdDB = mParams.threshDB;
        cp.ratio       = mParams.ratio;
        cp.makeupDB    = mParams.makeupDB;
        cp.parallelMix = mParams.parallelMix;
        mCompressor.setParams(cp);

        // Limiter
        mLimiter.prepare(sampleRate);
        mLimiter.setCeiling(-0.5f); // -0.5dB ceiling

        // Ambience
        mAmbience.prepare(sampleRate);

        // Binaural surround
        mSurround.prepare(sampleRate, BLOCKSIZE);
        mSurround.setStereoWidth(mParams.stereoWidth);
        mSurround.setHaasMs(mParams.haasMs);

        // De-esser envelope
        mDsEnv[0] = mDsEnv[1] = 1e-4f;
        mDsAtk = exp(-1.0 / (sampleRate * 0.003));
        mDsRel = exp(-1.0 / (sampleRate * 0.060));
        mDsThresh = pow(10.0f, -30.0f / 20.0f);
    }

    void reset() {
        std::lock_guard<std::mutex> lock(mMutex);
        mBassLP.reset(); mTrebleHP.reset(); mPresenceBP.reset();
        mExciterHP.reset(); mDeesserBP.reset();
        mUpSrcBP.reset(); mUpHP.reset(); mUpPrsBP.reset(); mUpPrsHP.reset();
        for (auto& f : mPEQ) f.reset();
        mCompressor.reset(); mLimiter.reset();
        mAmbience.reset(); mSurround.reset();
    }

    void setParams(const DSPParams& p) {
        std::lock_guard<std::mutex> lock(mMutex);
        mParams = p;

        // Update compressor
        Compressor::Params cp;
        cp.thresholdDB = p.threshDB;
        cp.ratio       = p.ratio;
        cp.makeupDB    = p.makeupDB;
        cp.parallelMix = p.parallelMix;
        mCompressor.setParams(cp);

        // Update PEQ bands
        for (int i = 0; i < 5; i++) {
            mPEQ[i].setParameters(BiquadType::Peaking,
                p.peq[i].freq, p.peq[i].Q, p.peq[i].gainDB);
        }

        mSurround.setStereoWidth(p.stereoWidth);
        mSurround.setHaasMs(p.haasMs);
    }

    // Process interleaved stereo buffer in-place
    void process(float* buffer, int numFrames) {
        std::lock_guard<std::mutex> lock(mMutex);

        DSPParams p = mParams; // local copy
        int n = std::min(numFrames, BLOCKSIZE);

        // 0. Input trim
        float inGain = dbToLin(p.inputDB);
        if (inGain != 1.0f) {
            for (int i = 0; i < n * 2; i++) buffer[i] *= inGain;
        }

        // 1. 3-band tone (additive EQ)
        applyToneEQ(buffer, n, p.bassDB, p.trebleDB, p.presenceDB);

        // 2. Parametric EQ — 5 bands
        for (int b = 0; b < 5; b++) {
            if (p.peq[b].enabled && fabsf(p.peq[b].gainDB) > 0.05f) {
                for (int ch = 0; ch < 2; ch++) {
                    for (int i = 0; i < n; i++) {
                        buffer[i * 2 + ch] = mPEQ[b].process(buffer[i * 2 + ch]);
                    }
                }
            }
        }

        // 3. Exciter (harmonic saturation)
        if (p.exciter > 0.01f) {
            applyExciter(buffer, n, p.exciter);
        }

        // 4. De-esser
        if (p.deesserDB > 0.1f) {
            applyDeesser(buffer, n, p.deesserDB);
        }

        // 5. Spectral Upscaler (AIR + PRESENCE)
        if (p.upscale > 0.01f) {
            applySpectralUpscale(buffer, n, p.upscale);
        }

        // 6. Compressor
        mCompressor.process(buffer, n);

        // 7. Ambience
        if (p.ambienceWet > 0.01f) {
            mAmbience.process(buffer, n, p.ambienceWet,
                             p.ambienceRoom, p.ambienceDamp, p.ambiencePre);
        }

        // 8. Binaural Surround + Stereo Width + Haas
        if (p.surroundStr > 0.01f) {
            mSurround.process(buffer, n, p.surroundStr);
        } else if (p.stereoWidth != 1.0f || p.haasMs > 0.3f) {
            // Apply just M/S width and Haas even without surround
            applyStereoMS(buffer, n, p.stereoWidth);
            if (p.haasMs > 0.3f) {
                applyHaas(buffer, n, p.haasMs);
            }
        }

        // 9. Output gain
        float outGain = dbToLin(p.outputDB) * p.masterVol;
        if (outGain != 1.0f) {
            for (int i = 0; i < n * 2; i++) buffer[i] *= outGain;
        }

        // 10. Brickwall limiter
        mLimiter.process(buffer, n);
    }

private:
    float dbToLin(float db) { return powf(10.0f, db / 20.0f); }

    void applyToneEQ(float* buf, int n, float bass, float treble, float presence) {
        for (int ch = 0; ch < 2; ch++) {
            // Bass: LP 200Hz, add (bass_gain - 1) * filtered
            if (fabsf(bass) > 0.05f) {
                for (int i = 0; i < n; i++) {
                    float x = buf[i * 2 + ch];
                    float f = mBassLP.process(x);
                    buf[i * 2 + ch] = x + f * (dbToLin(bass) - 1.0f);
                }
            }
            // Treble: HP 8kHz
            if (fabsf(treble) > 0.05f) {
                for (int i = 0; i < n; i++) {
                    float x = buf[i * 2 + ch];
                    float f = mTrebleHP.process(x);
                    buf[i * 2 + ch] = x + f * (dbToLin(treble) - 1.0f);
                }
            }
            // Presence: BP 2-6kHz
            if (fabsf(presence) > 0.05f) {
                for (int i = 0; i < n; i++) {
                    float x = buf[i * 2 + ch];
                    float f = mPresenceBP.process(x);
                    buf[i * 2 + ch] = x + f * (dbToLin(presence) - 1.0f);
                }
            }
        }
    }

    void applyExciter(float* buf, int n, float amount) {
        for (int ch = 0; ch < 2; ch++) {
            float xBuf[2048];
            for (int i = 0; i < n; i++) xBuf[i] = buf[i * 2 + ch];
            mExciterHP.processMono(xBuf, n);

            float rmsIn = 0.0f;
            for (int i = 0; i < n; i++) rmsIn += xBuf[i] * xBuf[i];
            rmsIn = sqrtf(rmsIn / n + 1e-12f);

            float satBuf[2048];
            float rmsSat = 0.0f;
            for (int i = 0; i < n; i++) {
                float x = xBuf[i];
                satBuf[i] = tanhf(x * 2.0f) * 0.60f
                           + tanhf(x * 4.5f) * 0.28f
                           + tanhf(x * 9.0f) * 0.12f;
                rmsSat += satBuf[i] * satBuf[i];
            }
            rmsSat = sqrtf(rmsSat / n + 1e-12f);

            float gain = rmsIn / rmsSat * amount * 0.45f;
            for (int i = 0; i < n; i++) {
                buf[i * 2 + ch] += satBuf[i] * gain;
            }
        }
    }

    void applyDeesser(float* buf, int n, float dB) {
        float dsFloor = dbToLin(-dB);
        for (int ch = 0; ch < 2; ch++) {
            float sibBuf[2048];
            for (int i = 0; i < n; i++) sibBuf[i] = buf[i * 2 + ch];
            mDeesserBP.processMono(sibBuf, n);

            float rmsSib = 0.0f;
            for (int i = 0; i < n; i++) rmsSib += sibBuf[i] * sibBuf[i];
            rmsSib = sqrtf(rmsSib / n + 1e-12f);

            float e = mDsEnv[ch];
            float alpha = (rmsSib > e) ? mDsAtk : mDsRel;
            e = alpha * e + (1.0f - alpha) * rmsSib;
            mDsEnv[ch] = e;

            float gr = 1.0f;
            if (e > mDsThresh) {
                gr = std::max(dsFloor, mDsThresh / (e + 1e-10f));
            }
            for (int i = 0; i < n; i++) {
                buf[i * 2 + ch] -= sibBuf[i] * (1.0f - gr);
            }
        }
    }

    void applySpectralUpscale(float* buf, int n, float amount) {
        for (int ch = 0; ch < 2; ch++) {
            // Layer 1: AIR (12-18kHz → saturate → HP 16kHz)
            float src[2048];
            for (int i = 0; i < n; i++) src[i] = buf[i * 2 + ch];
            mUpSrcBP.processMono(src, n);

            float rmsSrc = 0.0f;
            for (int i = 0; i < n; i++) rmsSrc += src[i] * src[i];
            rmsSrc = sqrtf(rmsSrc / n + 1e-12f);

            float harm[2048];
            for (int i = 0; i < n; i++) {
                float x = src[i];
                harm[i] = tanhf(x * 2.5f) * 0.55f
                         + tanhf(x * 6.0f) * 0.30f
                         + tanhf(x * 12.0f) * 0.15f;
            }
            mUpHP.processMono(harm, n);

            float rmsNew = 0.0f;
            for (int i = 0; i < n; i++) rmsNew += harm[i] * harm[i];
            rmsNew = sqrtf(rmsNew / n + 1e-12f);

            float g1 = rmsSrc / (rmsNew + 1e-10f) * amount * 0.45f;
            for (int i = 0; i < n; i++) buf[i * 2 + ch] += harm[i] * g1;

            // Layer 2: PRESENCE shimmer (6-12kHz → saturate → HP 9kHz)
            float prs[2048];
            for (int i = 0; i < n; i++) prs[i] = buf[i * 2 + ch];
            mUpPrsBP.processMono(prs, n);

            float rmsPrs = 0.0f;
            for (int i = 0; i < n; i++) rmsPrs += prs[i] * prs[i];
            rmsPrs = sqrtf(rmsPrs / n + 1e-12f);

            float ph[2048];
            for (int i = 0; i < n; i++) {
                float x = prs[i];
                ph[i] = tanhf(x * 3.0f) * 0.60f
                       + tanhf(x * 7.0f) * 0.28f
                       + tanhf(x * 14.0f) * 0.12f;
            }
            mUpPrsHP.processMono(ph, n);

            float rmsPnew = 0.0f;
            for (int i = 0; i < n; i++) rmsPnew += ph[i] * ph[i];
            rmsPnew = sqrtf(rmsPnew / n + 1e-12f);

            float g2 = rmsPrs / (rmsPnew + 1e-10f) * amount * 0.22f;
            for (int i = 0; i < n; i++) buf[i * 2 + ch] += ph[i] * g2;
        }
    }

    void applyStereoMS(float* buf, int n, float width) {
        for (int i = 0; i < n; i++) {
            float L = buf[i * 2];
            float R = buf[i * 2 + 1];
            float mid = (L + R) * 0.5f;
            float side = (L - R) * 0.5f * width;
            buf[i * 2]     = mid + side;
            buf[i * 2 + 1] = mid - side;
        }
    }

    void applyHaas(float* buf, int n, float ms) {
        int delaySamp = std::max(1, std::min(static_cast<int>(mSampleRate * ms / 1000.0),
                                              BLOCKSIZE * 2));
        for (int i = 0; i < n; i++) {
            mHaasBuf[mHaasPos] = buf[i * 2 + 1]; // Right channel
            int readPos = (mHaasPos - delaySamp + HAAS_BUF_SZ) % HAAS_BUF_SZ;
            buf[i * 2 + 1] = mHaasBuf[readPos];
            mHaasPos = (mHaasPos + 1) % HAAS_BUF_SZ;
        }
    }

    double mSampleRate = 48000.0;
    std::mutex mMutex;
    DSPParams mParams;

    // Tone EQ
    BiquadFilter mBassLP, mTrebleHP, mPresenceBP;

    // Exciter
    BiquadFilter mExciterHP;

    // De-esser
    BiquadFilter mDeesserBP;
    float mDsEnv[2] = {1e-4f, 1e-4f};
    double mDsAtk = 0.99, mDsRel = 0.99;
    float mDsThresh = 0.03f;

    // Spectral upscaler
    BiquadFilter mUpSrcBP, mUpHP, mUpPrsBP, mUpPrsHP;

    // Parametric EQ
    BiquadFilter mPEQ[5];

    // Dynamics
    Compressor mCompressor;
    BrickwallLimiter mLimiter;

    // Spatial
    Ambience mAmbience;
    BinauralSurround mSurround;

    // Haas buffer
    static constexpr int HAAS_BUF_SZ = 4800 + BLOCKSIZE + 4;
    float mHaasBuf[HAAS_BUF_SZ] = {};
    int mHaasPos = 0;
};
