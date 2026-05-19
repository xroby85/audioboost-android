#pragma once
// ═══════════════════════════════════════════════════════════════
// Ambience.h — Schroeder Reverb (Early Reflections + All-Pass)
// Ported from audioboost3.py TrueAmbience
// ═══════════════════════════════════════════════════════════════
#include <cmath>
#include <cstring>
#include <algorithm>
#include "BiquadFilter.h"

class Ambience {
public:
    static constexpr int NUM_ER     = 8;
    static constexpr int NUM_AP     = 4;
    static constexpr int MAX_BUF_MS = 100;

    Ambience() = default;

    void prepare(double sampleRate) {
        mSampleRate = sampleRate;
        int N = static_cast<int>(sampleRate * 0.080) + 512;
        mBufSize = N;

        // Early reflection delays [ms] — asymmetric L/R
        mER_L_ms[0] = 2.1f;  mER_R_ms[0] = 2.9f;  mER_g[0] = 0.40f;
        mER_L_ms[1] = 3.7f;  mER_R_ms[1] = 4.3f;  mER_g[1] = 0.32f;
        mER_L_ms[2] = 5.3f;  mER_R_ms[2] = 6.1f;  mER_g[2] = 0.25f;
        mER_L_ms[3] = 7.9f;  mER_R_ms[3] = 8.7f;  mER_g[3] = 0.19f;
        mER_L_ms[4] = 11.3f; mER_R_ms[4] = 12.1f; mER_g[4] = 0.14f;
        mER_L_ms[5] = 15.1f; mER_R_ms[5] = 16.3f; mER_g[5] = 0.10f;
        mER_L_ms[6] = 19.7f; mER_R_ms[6] = 21.1f; mER_g[6] = 0.07f;
        mER_L_ms[7] = 25.3f; mER_R_ms[7] = 27.7f; mER_g[7] = 0.04f;

        // All-pass delays [ms]
        float ap_ms[NUM_AP] = {6.3f, 10.7f, 18.1f, 30.3f};
        mAPGain = 0.68f;
        for (int k = 0; k < NUM_AP; k++) {
            mAPDelay[k] = std::max(1, static_cast<int>(sampleRate * ap_ms[k] / 1000.0));
        }

        // Allocate buffers
        mBufL = new float[mBufSize]();
        mBufR = new float[mBufSize]();
        for (int k = 0; k < NUM_AP; k++) {
            mAPBufL[k] = new float[mAPDelay[k]]();
            mAPBufR[k] = new float[mAPDelay[k]]();
        }

        // HP 250Hz + LP 8kHz for reverb input
        mHP.prepare(sampleRate);
        mHP.setParameters(BiquadType::HighPass, 250.0, 0.707, 0.0);
        mLP.prepare(sampleRate);
        mLP.setParameters(BiquadType::LowPass, 8000.0, 0.707, 0.0);

        // Damping LP (default off, activated by damp parameter)
        mDampLP.prepare(sampleRate);
        mDampLP.setParameters(BiquadType::LowPass, 14000.0, 0.707, 0.0);

        reset();
    }

    ~Ambience() {
        delete[] mBufL;
        delete[] mBufR;
        for (int k = 0; k < NUM_AP; k++) {
            delete[] mAPBufL[k];
            delete[] mAPBufR[k];
        }
    }

    void reset() {
        if (mBufL) { memset(mBufL, 0, mBufSize * sizeof(float)); memset(mBufR, 0, mBufSize * sizeof(float)); }
        for (int k = 0; k < NUM_AP; k++) {
            if (mAPBufL[k]) { memset(mAPBufL[k], 0, mAPDelay[k] * sizeof(float)); }
            if (mAPBufR[k]) { memset(mAPBufR[k], 0, mAPDelay[k] * sizeof(float)); }
            mAPPos[k] = 0;
        }
        mPos = 0;
        mHP.reset();
        mLP.reset();
        mDampLP.reset();
    }

    // Process interleaved stereo buffer
    // amount: 0.0-1.0, roomSize: 0.1-0.9, damping: 0.0-1.0, preDelayMs: 0-40
    void process(float* buffer, int numFrames,
                 float amount, float roomSize, float damping, float preDelayMs) {
        if (amount < 0.01f) return;

        int n = numFrames;
        int N = mBufSize;

        // Extract L/R channels
        float L[2048], R[2048];
        int nProc = std::min(n, 2048);
        for (int i = 0; i < nProc; i++) {
            L[i] = buffer[i * 2];
            R[i] = buffer[i * 2 + 1];
        }

        // Filter reverb input: HP 250 -> LP 8kHz -> damping LP
        float aL[2048], aR[2048];
        memcpy(aL, L, nProc * sizeof(float));
        memcpy(aR, R, nProc * sizeof(float));
        mHP.processMono(aL, nProc);
        mHP.processMono(aR, nProc);
        mLP.processMono(aL, nProc);
        mLP.processMono(aR, nProc);

        if (damping > 0.05f) {
            float lpFreq = std::max(500.0f, 20000.0f * (1.0f - damping * 0.7f));
            mDampLP.setParameters(BiquadType::LowPass, lpFreq, 0.707, 0.0);
            mDampLP.processMono(aL, nProc);
            mDampLP.processMono(aR, nProc);
        }

        // Write to circular buffer
        int end = mPos + nProc;
        if (end <= N) {
            memcpy(mBufL + mPos, aL, nProc * sizeof(float));
            memcpy(mBufR + mPos, aR, nProc * sizeof(float));
        } else {
            int s = N - mPos;
            memcpy(mBufL + mPos, aL, s * sizeof(float));
            memcpy(mBufL, aL + s, (end - N) * sizeof(float));
            memcpy(mBufR + mPos, aR, s * sizeof(float));
            memcpy(mBufR, aR + s, (end - N) * sizeof(float));
        }

        int preSamp = std::max(0, std::min(static_cast<int>(mSampleRate * preDelayMs / 1000.0), N - nProc - 2));

        // Read early reflections
        float eL[2048] = {}, eR[2048] = {};
        for (int k = 0; k < NUM_ER; k++) {
            float scale = 0.5f + roomSize * 1.0f;
            int dL = std::max(1, static_cast<int>(mSampleRate * mER_L_ms[k] * scale / 1000.0)) + preSamp;
            int dR = std::max(1, static_cast<int>(mSampleRate * mER_R_ms[k] * scale / 1000.0)) + preSamp;
            float g = mER_g[k];

            for (int i = 0; i < nProc; i++) {
                int rL = (mPos - dL + i + N) % N;
                int rR = (mPos - dR + i + N) % N;
                eL[i] += mBufL[rL] * g;
                eR[i] += mBufR[rR] * g;
            }
        }

        // Diffuse tail: 4 all-pass filters in series
        float tL[2048], tR[2048];
        memcpy(tL, eL, nProc * sizeof(float));
        memcpy(tR, eR, nProc * sizeof(float));

        for (int k = 0; k < NUM_AP; k++) {
            int d = mAPDelay[k];
            float g = mAPGain;
            int pos = mAPPos[k];

            for (int i = 0; i < nProc; i++) {
                // Left
                float rL = mAPBufL[k][pos % d];
                float vL = tL[i] - g * rL;
                tL[i] = rL + g * vL;
                mAPBufL[k][pos % d] = vL;

                // Right (use same pos for sync)
                float rR = mAPBufR[k][pos % d];
                float vR = tR[i] - g * rR;
                tR[i] = rR + g * vR;
                mAPBufR[k][pos % d] = vR;

                pos = (pos + 1) % d;
            }
            mAPPos[k] = pos;
        }

        // Mix: 80% early + 20% diffuse
        float wet = std::min(amount * 0.70f, 0.70f);
        for (int i = 0; i < nProc; i++) {
            float revL = eL[i] * 0.80f + tL[i] * 0.20f;
            float revR = eR[i] * 0.80f + tR[i] * 0.20f;
            buffer[i * 2]     += revL * wet;
            buffer[i * 2 + 1] += revR * wet;
        }

        mPos = end % N;
    }

private:
    double mSampleRate = 48000.0;
    int    mBufSize    = 0;
    int    mPos        = 0;

    float* mBufL = nullptr;
    float* mBufR = nullptr;

    // Early reflections
    float mER_L_ms[NUM_ER];
    float mER_R_ms[NUM_ER];
    float mER_g[NUM_ER];

    // All-pass filters
    int   mAPDelay[NUM_AP];
    float mAPGain = 0.68f;
    float* mAPBufL[NUM_AP] = {};
    float* mAPBufR[NUM_AP] = {};
    int   mAPPos[NUM_AP] = {};

    // Input filters
    BiquadFilter mHP, mLP, mDampLP;
};
