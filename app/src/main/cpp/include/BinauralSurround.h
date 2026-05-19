#pragma once
// ═══════════════════════════════════════════════════════════════
// BinauralSurround.h — Crossfeed + Head-shadow + Haas delay
// Ported from audioboost3.py BinauralSurround3D
// ═══════════════════════════════════════════════════════════════
#include <cmath>
#include <cstring>
#include <algorithm>
#include "BiquadFilter.h"

class BinauralSurround {
public:
    static constexpr int MAX_HAAS_MS = 50;

    BinauralSurround() = default;

    void prepare(double sampleRate, int blockSize) {
        mSampleRate = sampleRate;
        mBlockSize  = blockSize;

        // Crossfeed LP 700Hz (head shadow)
        mCF_LP.prepare(sampleRate);
        mCF_LP.setParameters(BiquadType::LowPass, 700.0, 0.707, 0.0);

        // Head-shadow LP 3kHz for rear virtualization
        mHS_LP.prepare(sampleRate);
        mHS_LP.setParameters(BiquadType::LowPass, 3000.0, 0.707, 0.0);

        // Haas delay buffer: circular, max 50ms
        mHaasMax = static_cast<int>(sampleRate * 0.050) + blockSize + 4;
        mHaasBuf = new double[mHaasMax]();
        mHaasPos = 0;

        // Crossfeed delay 0.25ms
        mCFDelay = std::max(2, static_cast<int>(sampleRate * 0.00025));
        mCFBufL = new double[mCFDelay + blockSize * 2 + 8]();
        mCFBufR = new double[mCFDelay + blockSize * 2 + 8]();
        mCFPosL = 0;
        mCFPosR = 0;

        // Rear delay 0.55ms
        mRearDelay = std::max(2, static_cast<int>(sampleRate * 0.00055));
        mRearBufL = new double[mRearDelay + blockSize * 2 + 8]();
        mRearBufR = new double[mRearDelay + blockSize * 2 + 8]();
        mRearPosL = 0;
        mRearPosR = 0;

        // Pinna elevation peaking filters
        mPinna1.prepare(sampleRate);
        mPinna1.setParameters(BiquadType::Peaking, 1500.0, 1.5, 3.0);  // +3dB @ 1.5kHz
        mPinna2.prepare(sampleRate);
        mPinna2.setParameters(BiquadType::Peaking, 9000.0, 2.0, -6.0); // -6dB @ 9kHz
    }

    ~BinauralSurround() {
        delete[] mHaasBuf;
        delete[] mCFBufL;
        delete[] mCFBufR;
        delete[] mRearBufL;
        delete[] mRearBufR;
    }

    void reset() {
        mCF_LP.reset();
        mHS_LP.reset();
        mPinna1.reset();
        mPinna2.reset();
        if (mHaasBuf) memset(mHaasBuf, 0, mHaasMax * sizeof(double));
        if (mCFBufL)  memset(mCFBufL, 0, (mCFDelay + mBlockSize * 2 + 8) * sizeof(double));
        if (mCFBufR)  memset(mCFBufR, 0, (mCFDelay + mBlockSize * 2 + 8) * sizeof(double));
        if (mRearBufL) memset(mRearBufL, 0, (mRearDelay + mBlockSize * 2 + 8) * sizeof(double));
        if (mRearBufR) memset(mRearBufR, 0, (mRearDelay + mBlockSize * 2 + 8) * sizeof(double));
        mHaasPos = 0; mCFPosL = 0; mCFPosR = 0; mRearPosL = 0; mRearPosR = 0;
    }

    void setStereoWidth(float width) { mStereoWidth = std::max(1.0f, std::min(width, 3.0f)); }
    void setHaasMs(float ms) { mHaasMs = std::max(0.0f, std::min(ms, 30.0f)); }

    // Process interleaved stereo, strength 0.0-1.0
    void process(float* buffer, int numFrames, float surroundStrength) {
        if (surroundStrength < 0.01f || numFrames < 1) return;

        float s = std::min(1.0f, surroundStrength);
        int n = std::min(numFrames, 2048);

        // Extract L/R
        float L[2048], R[2048];
        for (int i = 0; i < n; i++) {
            L[i] = buffer[i * 2];
            R[i] = buffer[i * 2 + 1];
        }

        // 1. Crossfeed (Bauer): LP 700Hz + ITD 0.25ms
        float Lf[2048], Rf[2048];
        memcpy(Lf, L, n * sizeof(float));
        memcpy(Rf, R, n * sizeof(float));
        mCF_LP.processMono(Lf, n);
        mCF_LP.processMono(Rf, n);

        // Crossfeed delay
        float Lfd[2048], Rfd[2048];
        delayLine(Lf, Lfd, n, mCFBufL, mCFPosL, mCFDelay, mCFDelay + mBlockSize * 2 + 8);
        delayLine(Rf, Rfd, n, mCFBufR, mCFPosR, mCFDelay, mCFDelay + mBlockSize * 2 + 8);

        float cf = 0.22f * s;
        float Lcf[2048], Rcf[2048];
        for (int i = 0; i < n; i++) {
            Lcf[i] = L[i] + Rfd[i] * cf;
            Rcf[i] = R[i] + Lfd[i] * cf;
        }

        // 2. Virtual rear: side component + head-shadow LP 3kHz + ITD 0.55ms
        float side[2048], negSide[2048];
        for (int i = 0; i < n; i++) {
            side[i] = (L[i] - R[i]) * 0.5f;
            negSide[i] = -side[i];
        }
        float sL[2048], sR[2048];
        memcpy(sL, side, n * sizeof(float));
        memcpy(sR, negSide, n * sizeof(float));
        mHS_LP.processMono(sL, n);
        mHS_LP.processMono(sR, n);

        float sLd[2048], sRd[2048];
        int rBufSz = mRearDelay + mBlockSize * 2 + 8;
        delayLine(sL, sLd, n, mRearBufL, mRearPosL, mRearDelay, rBufSz);
        delayLine(sR, sRd, n, mRearBufR, mRearPosR, mRearDelay, rBufSz);

        float rear = 0.28f * s;
        float Lout[2048], Rout[2048];
        for (int i = 0; i < n; i++) {
            Lout[i] = Lcf[i] - sLd[i] * rear;
            Rout[i] = Rcf[i] + sRd[i] * rear;
        }

        // 3. Pinna elevation
        float pe = 0.35f * s;
        float Lp[2048], Rp[2048];
        memcpy(Lp, Lout, n * sizeof(float));
        memcpy(Rp, Rout, n * sizeof(float));
        mPinna1.processMono(Lp, n);
        mPinna2.processMono(Lp, n);
        mPinna1.processMono(Rp, n);
        mPinna2.processMono(Rp, n);

        for (int i = 0; i < n; i++) {
            Lout[i] = Lout[i] * (1.0f - pe) + Lp[i] * pe;
            Rout[i] = Rout[i] * (1.0f - pe) + Rp[i] * pe;
        }

        // 4. Stereo width (M/S)
        float mid, side_ms;
        for (int i = 0; i < n; i++) {
            mid = (Lout[i] + Rout[i]) * 0.5f;
            side_ms = (Lout[i] - Rout[i]) * 0.5f * mStereoWidth;
            Lout[i] = mid + side_ms;
            Rout[i] = mid - side_ms;
        }

        // 5. Haas delay on right channel
        if (mHaasMs > 0.3f) {
            int delaySamp = std::max(1, std::min(static_cast<int>(mSampleRate * mHaasMs / 1000.0),
                                                  mHaasMax - mBlockSize - 2));
            // Apply haas delay to Rout
            for (int i = 0; i < n; i++) {
                mHaasBuf[mHaasPos] = static_cast<double>(Rout[i]);
                int readPos = (mHaasPos - delaySamp + mHaasMax) % mHaasMax;
                Rout[i] = static_cast<float>(mHaasBuf[readPos]);
                mHaasPos = (mHaasPos + 1) % mHaasMax;
            }
        }

        // 6. Mix back with strength
        float norm = 1.0f / (1.0f + s * 0.15f);
        for (int i = 0; i < n; i++) {
            float outL = L[i] * (1.0f - s) + Lout[i] * s;
            float outR = R[i] * (1.0f - s) + Rout[i] * s;
            buffer[i * 2]     = outL * norm;
            buffer[i * 2 + 1] = outR * norm;
        }
    }

private:
    void delayLine(float* in, float* out, int n,
                   double* buf, int& pos, int delay, int bufSize) {
        int m = bufSize;
        for (int i = 0; i < n; i++) {
            buf[pos] = static_cast<double>(in[i]);
            int readPos = (pos - delay + m) % m;
            out[i] = static_cast<float>(buf[readPos]);
            pos = (pos + 1) % m;
        }
    }

    double mSampleRate = 48000.0;
    int    mBlockSize  = 1024;
    float  mStereoWidth = 1.5f;
    float  mHaasMs      = 12.0f;

    BiquadFilter mCF_LP, mHS_LP, mPinna1, mPinna2;

    int     mHaasMax = 0;
    double* mHaasBuf = nullptr;
    int     mHaasPos = 0;

    int     mCFDelay = 0;
    double* mCFBufL  = nullptr;
    double* mCFBufR  = nullptr;
    int     mCFPosL  = 0;
    int     mCFPosR  = 0;

    int     mRearDelay = 0;
    double* mRearBufL  = nullptr;
    double* mRearBufR  = nullptr;
    int     mRearPosL  = 0;
    int     mRearPosR  = 0;
};
