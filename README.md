# AudioBoost v5 — Native Android DSP (Kotlin + C++/Oboe)

Zero-latency system-wide audio processing for Android using native C++ DSP and Google Oboe.

## Architecture

```
AudioPlaybackCapture (Kotlin) → JNI → C++ DSPChain → Oboe Output
```

### Capture Layer (Kotlin)
- `AudioCaptureService` — Foreground service with MediaProjection
- `AudioPlaybackCapture` — Captures system audio (Spotify, YouTube, games)
- `MainActivity` — UI with sliders for all DSP parameters

### Processing Layer (C++)
- `BiquadFilter.h` — RBJ Audio EQ Cookbook biquad (LP, HP, BP, Peaking, Notch, AllPass)
- `Compressor.h` — RMS compressor with envelope follower + Brickwall limiter
- `Ambience.h` — Schroeder reverb (8 early reflections + 4 all-pass diffuse tail)
- `BinauralSurround.h` — Crossfeed + head-shadow + pinna elevation + Haas delay + M/S stereo
- `DSPChain.h` — Complete processing chain:
  1. Input Trim & 3-Band Tone (Bass, Treble, Presence)
  2. 5-Band Parametric EQ (Freq, Gain, Q per band)
  3. Harmonic Exciter (multi-drive tanh saturation)
  4. Dynamic De-esser (5-9kHz bandpass + envelope follower)
  5. Spectral Upscaler / AIR (12-18kHz → saturate → HP 16kHz)
  6. RMS Compressor (Threshold, Ratio, Makeup, Parallel Mix)
  7. Schroeder Ambience (Early reflections + all-pass diffuse tail)
  8. Binaural 3D Surround (Crossfeed + virtual rear + pinna)
  9. M/S Stereo Width + Haas Delay
  10. Brickwall Limiter
- `AudioEngine.cpp` — Oboe stream + ring buffer + DSP callback

### JNI Bridge
- `JniBridge.cpp` — Connects Kotlin to C++ AudioEngine
- `NativeAudioEngine.kt` — Kotlin JNI wrapper

## Build

```bash
# Open in Android Studio
# Build → Build APK

# Or command line:
./gradlew assembleDebug
```

## Requirements
- Android SDK 34 (compileSdk)
- Min SDK 29 (Android 10)
- NDK with CMake 3.22.1+
- Google Oboe 1.8.0 (auto-fetched via CMake)

## DSP Parameters

| Parameter     | Range      | Default | Description                    |
|---------------|------------|---------|--------------------------------|
| Bass          | -3..+10 dB | +4 dB   | Low shelf @ 200Hz              |
| Treble        | -3..+10 dB | +3 dB   | High shelf @ 8kHz              |
| Presence      | -3..+10 dB | +3 dB   | Bandpass 2-6kHz                |
| Exciter       | 0..1       | 0.30    | Harmonic saturation            |
| Comp Threshold| -40..-6 dB | -22 dB  | Compressor threshold           |
| Ratio         | 1:1..12:1  | 5:1     | Compressor ratio               |
| Makeup        | 0..+15 dB  | +7 dB   | Post-compressor gain           |
| Stereo Width  | 1.0..3.0   | 1.50x   | M/S side amplification         |
| Haas Delay    | 0..30 ms   | 12 ms   | Right channel delay            |
| De-esser      | 0..12 dB   | 0 dB    | Sibilance attenuation          |
| HF AIR        | 0..1       | 0.00    | Spectral upscaler intensity    |
| Ambience      | 0..1       | 0.00    | Schroeder reverb wet mix       |
| Room Size     | 0.1..0.9   | 0.50    | Reverb room scale              |
| 3D Surround   | 0..1       | 0.00    | Binaural surround strength     |
| Output        | -6..+6 dB  | +1 dB   | Final output gain              |
| Master        | 0..200%    | 100%    | Master volume                  |

## License
MIT
