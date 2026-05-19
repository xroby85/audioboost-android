#pragma once
// ═══════════════════════════════════════════════════════════════
// BiquadFilter.h — RBJ Audio EQ Cookbook biquad coefficients
// Supports: LowPass, HighPass, BandPass, Peaking, Notch, AllPass
// Cascade (SOS) for higher-order filters.
// ═══════════════════════════════════════════════════════════════
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

enum class BiquadType {
    LowPass,
    HighPass,
    BandPass,    // constant skirt gain, peak gain = Q
    Peaking,
    Notch,
    AllPass
};

struct BiquadCoeffs {
    double b0, b1, b2, a1, a2;  // a0 normalised to 1.0
};

class BiquadFilter {
public:
    BiquadFilter() = default;

    void prepare(double sampleRate) {
        mSampleRate = sampleRate;
        reset();
    }

    void reset() {
        mZ1 = 0.0;
        mZ2 = 0.0;
    }

    // Calculate RBJ biquad coefficients
    static BiquadCoeffs calculate(BiquadType type, double sampleRate,
                                   double freq, double Q, double gainDB = 0.0) {
        BiquadCoeffs c{};
        double A  = pow(10.0, gainDB / 40.0);
        double w0 = 2.0 * M_PI * freq / sampleRate;
        double sinW = sin(w0);
        double cosW = cos(w0);
        double alpha = sinW / (2.0 * std::max(Q, 0.01));

        double b0, b1, b2, a0, a1, a2;

        switch (type) {
            case BiquadType::LowPass:
                b0 = (1.0 - cosW) / 2.0;
                b1 =  1.0 - cosW;
                b2 = (1.0 - cosW) / 2.0;
                a0 =  1.0 + alpha;
                a1 = -2.0 * cosW;
                a2 =  1.0 - alpha;
                break;

            case BiquadType::HighPass:
                b0 =  (1.0 + cosW) / 2.0;
                b1 = -(1.0 + cosW);
                b2 =  (1.0 + cosW) / 2.0;
                a0 =   1.0 + alpha;
                a1 =  -2.0 * cosW;
                a2 =   1.0 - alpha;
                break;

            case BiquadType::BandPass:
                b0 =  alpha;
                b1 =  0.0;
                b2 = -alpha;
                a0 =  1.0 + alpha;
                a1 = -2.0 * cosW;
                a2 =  1.0 - alpha;
                break;

            case BiquadType::Peaking:
                b0 =  1.0 + alpha * A;
                b1 = -2.0 * cosW;
                b2 =  1.0 - alpha * A;
                a0 =  1.0 + alpha / A;
                a1 = -2.0 * cosW;
                a2 =  1.0 - alpha / A;
                break;

            case BiquadType::Notch:
                b0 =  1.0;
                b1 = -2.0 * cosW;
                b2 =  1.0;
                a0 =  1.0 + alpha;
                a1 = -2.0 * cosW;
                a2 =  1.0 - alpha;
                break;

            case BiquadType::AllPass:
                b0 =  1.0 - alpha;
                b1 = -2.0 * cosW;
                b2 =  1.0 + alpha;
                a0 =  1.0 + alpha;
                a1 = -2.0 * cosW;
                a2 =  1.0 - alpha;
                break;
        }

        c.b0 = b0 / a0;
        c.b1 = b1 / a0;
        c.b2 = b2 / a0;
        c.a1 = a1 / a0;
        c.a2 = a2 / a0;
        return c;
    }

    void setCoefficients(const BiquadCoeffs& c) {
        mCoeffs = c;
    }

    void setParameters(BiquadType type, double freq, double Q, double gainDB = 0.0) {
        mCoeffs = calculate(type, mSampleRate, freq, Q, gainDB);
    }

    // Process single sample (Direct Form II Transposed)
    inline float process(float input) {
        double x = static_cast<double>(input);
        double y = mCoeffs.b0 * x + mZ1;
        mZ1 = mCoeffs.b1 * x - mCoeffs.a1 * y + mZ2;
        mZ2 = mCoeffs.b2 * x - mCoeffs.a2 * y;
        return static_cast<float>(y);
    }

    // Process block of interleaved stereo samples (in-place)
    void processBlock(float* data, int numFrames, int stride) {
        for (int i = 0; i < numFrames; i++) {
            float* sample = data + i * stride;
            *sample = process(*sample);
        }
    }

    // Process a mono buffer
    void processMono(float* buffer, int numSamples) {
        for (int i = 0; i < numSamples; i++) {
            buffer[i] = process(buffer[i]);
        }
    }

private:
    BiquadCoeffs mCoeffs{};
    double mSampleRate = 48000.0;
    double mZ1 = 0.0;
    double mZ2 = 0.0;
};


// ═══════════════════════════════════════════════════════════════
// SOS Cascade — chain of BiquadFilter sections
// Used for Butterworth LP/HP (2 sections), bandpass, etc.
// ═══════════════════════════════════════════════════════════════
class SOSCascade {
public:
    static constexpr int MAX_SECTIONS = 8;

    SOSCascade() = default;

    void prepare(double sampleRate, int numSections) {
        mSampleRate = sampleRate;
        mNumSections = std::min(numSections, MAX_SECTIONS);
        for (int i = 0; i < mNumSections; i++) {
            mFilters[i].prepare(sampleRate);
        }
    }

    void reset() {
        for (int i = 0; i < mNumSections; i++) {
            mFilters[i].reset();
        }
    }

    void setSection(int index, BiquadType type, double freq, double Q, double gainDB = 0.0) {
        if (index >= 0 && index < mNumSections) {
            mFilters[index].setParameters(type, freq, Q, gainDB);
        }
    }

    void setSectionCoeffs(int index, const BiquadCoeffs& c) {
        if (index >= 0 && index < mNumSections) {
            mFilters[index].setCoefficients(c);
        }
    }

    float process(float input) {
        float x = input;
        for (int i = 0; i < mNumSections; i++) {
            x = mFilters[i].process(x);
        }
        return x;
    }

    void processMono(float* buffer, int numSamples) {
        for (int i = 0; i < numSamples; i++) {
            buffer[i] = process(buffer[i]);
        }
    }

    // Process interleaved stereo: applies to one channel with given stride
    void processChannel(float* data, int numFrames, int stride) {
        for (int i = 0; i < numFrames; i++) {
            float* sample = data + i * stride;
            *sample = process(*sample);
        }
    }

private:
    BiquadFilter mFilters[MAX_SECTIONS];
    int mNumSections = 0;
    double mSampleRate = 48000.0;
};
