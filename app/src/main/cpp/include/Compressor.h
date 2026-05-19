#pragma once
// ═══════════════════════════════════════════════════════════════
// Compressor.h — RMS Compressor + Brickwall Limiter
// Based on audioboost3.py RadioDSP compressor chain
// ═══════════════════════════════════════════════════════════════
#include <cmath>
#include <algorithm>
#include "BiquadFilter.h"

class Compressor {
public:
    struct Params {
        float thresholdDB = -22.0f;   // dB
        float ratio       = 5.0f;     // :1
        float makeupDB    = 7.0f;     // dB
        float attackMs    = 5.0f;     // ms (RMS smoothing)
        float releaseMs   = 120.0f;   // ms
        float parallelMix = 0.40f;    // 0=dry, 1=full compressed
    };

    Compressor() = default;

    void prepare(double sampleRate, int blockSize) {
        mSampleRate = sampleRate;
        mBlockSize  = blockSize;

        // Detection filter: highpass 80Hz for bass-invariant detection
        mDetectFilter.prepare(sampleRate);
        mDetectFilter.setParameters(BiquadType::HighPass, 80.0, 0.707, 0.0);

        // Envelope coefficients (per-block)
        double spb = sampleRate / static_cast<double>(blockSize);
        mAlphaAttack  = exp(-1.0 / (spb * mParams.attackMs / 1000.0 + 1e-9));
        mAlphaRelease = exp(-1.0 / (spb * mParams.releaseMs / 1000.0 + 1e-9));

        reset();
    }

    void reset() {
        for (int ch = 0; ch < MAX_CH; ch++) {
            mEnvRMS[ch]  = 1e-4;
            mEnvGain[ch] = 1.0;
        }
        mDetectFilter.reset();
    }

    void setParams(const Params& p) {
        mParams = p;
        // Recalculate envelope coefficients
        double spb = mSampleRate / static_cast<double>(mBlockSize);
        mAlphaAttack  = exp(-1.0 / (spb * p.attackMs / 1000.0 + 1e-9));
        mAlphaRelease = exp(-1.0 / (spb * p.releaseMs / 1000.0 + 1e-9));
    }

    // Process interleaved stereo buffer (numFrames * 2 samples)
    void process(float* buffer, int numFrames) {
        constexpr int ch = 2;
        float thrLin = dbToLin(mParams.thresholdDB);
        float mkup   = dbToLin(mParams.makeupDB);
        float rat    = mParams.ratio;
        float pmix   = mParams.parallelMix;

        // 1. Compute RMS of detection signal (highpassed)
        float rmsVal[ch] = {1e-10f, 1e-10f};
        {
            // Temporary mono detection buffers
            float detL[2048], detR[2048];
            int n = std::min(numFrames, 2048);
            for (int i = 0; i < n; i++) {
                detL[i] = buffer[i * 2];
                detR[i] = buffer[i * 2 + 1];
            }
            mDetectFilter.processMono(detL, n);
            // Note: detection filter state is shared, which is acceptable
            // since L/R are correlated. We use L channel for detection.
            float sum = 0.0f;
            for (int i = 0; i < n; i++) {
                sum += detL[i] * detL[i];
            }
            rmsVal[0] = sqrtf(sum / n + 1e-10f);
            rmsVal[1] = rmsVal[0]; // Use same detection for both channels
        }

        // 2. Save dry signal for parallel compression
        float dryBuf[4096 * 2]; // Max 4096 frames
        int nCopy = std::min(numFrames, 4096);
        if (pmix > 0.01f) {
            memcpy(dryBuf, buffer, nCopy * ch * sizeof(float));
        }

        // 3. Per-channel gain computation and application
        for (int c = 0; c < ch; c++) {
            float r = rmsVal[c];
            float e = mEnvRMS[c];
            float alpha = (r > e) ? mAlphaAttack : mAlphaRelease;
            e = alpha * e + (1.0f - alpha) * r;
            mEnvRMS[c] = e;

            float gr = 1.0f;
            if (e > thrLin) {
                // Gain reduction: 1 / (1 + (e/thr - 1) * (ratio-1)/ratio)
                gr = 1.0f / (1.0f + (e / thrLin - 1.0f) * (rat - 1.0f) / rat);
            }
            float gTarget = gr * mkup;
            // Smooth gain (82% previous, 18% target)
            float gSmooth = mEnvGain[c] * 0.82f + gTarget * 0.18f;
            mEnvGain[c] = gSmooth;

            // Apply gain to channel
            for (int i = 0; i < numFrames; i++) {
                buffer[i * 2 + c] *= gSmooth;
            }
        }

        // 4. Parallel compression mix
        if (pmix > 0.01f) {
            for (int i = 0; i < nCopy; i++) {
                for (int c = 0; c < ch; c++) {
                    int idx = i * 2 + c;
                    buffer[idx] = buffer[idx] * (1.0f - pmix) + dryBuf[idx] * mkup * pmix;
                }
            }
        }
    }

private:
    static constexpr int MAX_CH = 2;

    float dbToLin(float db) { return powf(10.0f, db / 20.0f); }

    Params mParams;
    double mSampleRate = 48000.0;
    int    mBlockSize  = 1024;

    BiquadFilter mDetectFilter;

    double mAlphaAttack  = 0.99;
    double mAlphaRelease = 0.99;

    float mEnvRMS[MAX_CH]  = {1e-4f, 1e-4f};
    float mEnvGain[MAX_CH] = {1.0f, 1.0f};
};


// ═══════════════════════════════════════════════════════════════
// BrickwallLimiter — instant-attack, exponential release
// Vectorized envelope (one gain scalar per block)
// ═══════════════════════════════════════════════════════════════
class BrickwallLimiter {
public:
    void prepare(double sampleRate) {
        mSampleRate = sampleRate;
        mAtkCoeff = exp(-1.0 / (sampleRate * 0.0005)); // 0.5ms attack
        mRelCoeff = exp(-1.0 / (sampleRate * 0.080));  // 80ms release
        mGain = 1.0f;
    }

    void setCeiling(float ceilingDB) {
        mCeiling = powf(10.0f, ceilingDB / 20.0f);
    }

    void reset() { mGain = 1.0f; }

    // Process interleaved stereo buffer
    void process(float* buffer, int numFrames) {
        // Find peak across both channels
        float peak = 0.0f;
        for (int i = 0; i < numFrames * 2; i++) {
            float absVal = fabsf(buffer[i]);
            if (absVal > peak) peak = absVal;
        }

        float g = mGain;
        if (peak * g > mCeiling) {
            // Attack: reduce gain immediately
            float gTarget = mCeiling / (peak + 1e-10f);
            for (int i = 0; i < numFrames; i++) {
                g = gTarget + (g - gTarget) * mAtkCoeff;
            }
        } else {
            // Release: rise toward 1.0
            float gTarget = fminf(1.0f, mCeiling / (peak + 1e-10f));
            for (int i = 0; i < numFrames; i++) {
                g = gTarget + (g - gTarget) * mRelCoeff;
            }
        }
        mGain = g;

        // Apply uniform gain (single scalar per block — sufficient for 1024 frames)
        float gainScalar = g;
        for (int i = 0; i < numFrames * 2; i++) {
            buffer[i] *= gainScalar;
        }
    }

private:
    double mSampleRate = 48000.0;
    float  mCeiling = 0.96f;
    float  mGain    = 1.0f;
    double mAtkCoeff = 0.99;
    double mRelCoeff = 0.99;
};
