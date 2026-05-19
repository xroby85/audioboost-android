// ═══════════════════════════════════════════════════════════════
// JniBridge.cpp — JNI bridge between Kotlin and AudioEngine
// ═══════════════════════════════════════════════════════════════
#include <jni.h>
#include <android/log.h>
#include "AudioEngine.h"

#define LOG_TAG "AudioBoost_JNI"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)

static AudioEngine* gEngine = nullptr;

extern "C" {

JNIEXPORT void JNICALL
Java_com_audioboost_native_NativeAudioEngine_nativeInit(JNIEnv* env, jobject thiz) {
    if (!gEngine) {
        gEngine = new AudioEngine();
        LOGI("AudioEngine created");
    }
}

JNIEXPORT void JNICALL
Java_com_audioboost_native_NativeAudioEngine_nativeStart(JNIEnv* env, jobject thiz) {
    if (gEngine) {
        gEngine->start();
    }
}

JNIEXPORT void JNICALL
Java_com_audioboost_native_NativeAudioEngine_nativeStop(JNIEnv* env, jobject thiz) {
    if (gEngine) {
        gEngine->stop();
    }
}

JNIEXPORT void JNICALL
Java_com_audioboost_native_NativeAudioEngine_nativeDestroy(JNIEnv* env, jobject thiz) {
    if (gEngine) {
        delete gEngine;
        gEngine = nullptr;
        LOGI("AudioEngine destroyed");
    }
}

JNIEXPORT void JNICALL
Java_com_audioboost_native_NativeAudioEngine_nativeFeedCaptureData(
        JNIEnv* env, jobject thiz, jfloatArray data, jint numFrames) {
    if (!gEngine) return;
    jfloat* buf = env->GetFloatArrayElements(data, nullptr);
    gEngine->feedCaptureData(buf, numFrames);
    env->ReleaseFloatArrayElements(data, buf, JNI_ABORT);
}

JNIEXPORT void JNICALL
Java_com_audioboost_native_NativeAudioEngine_nativeSetDSPParams(
        JNIEnv* env, jobject thiz,
        jfloat inputDB, jfloat bassDB, jfloat trebleDB, jfloat presenceDB,
        jfloat exciter, jfloat threshDB, jfloat ratio, jfloat makeupDB,
        jfloat parallelMix, jfloat stereoWidth, jfloat haasMs,
        jfloat outputDB, jfloat deesserDB, jfloat upscale,
        jfloat ambienceWet, jfloat ambienceRoom, jfloat ambienceDamp,
        jfloat ambiencePre, jfloat surroundStr, jfloat masterVol) {
    if (!gEngine) return;
    DSPParams p;
    p.inputDB     = inputDB;
    p.bassDB      = bassDB;
    p.trebleDB    = trebleDB;
    p.presenceDB  = presenceDB;
    p.exciter     = exciter;
    p.threshDB    = threshDB;
    p.ratio       = ratio;
    p.makeupDB    = makeupDB;
    p.parallelMix = parallelMix;
    p.stereoWidth = stereoWidth;
    p.haasMs      = haasMs;
    p.outputDB    = outputDB;
    p.deesserDB   = deesserDB;
    p.upscale     = upscale;
    p.ambienceWet = ambienceWet;
    p.ambienceRoom= ambienceRoom;
    p.ambienceDamp= ambienceDamp;
    p.ambiencePre = ambiencePre;
    p.surroundStr = surroundStr;
    p.masterVol   = masterVol;
    gEngine->setDSPParams(p);
}

JNIEXPORT void JNICALL
Java_com_audioboost_native_NativeAudioEngine_nativeSetPEQBand(
        JNIEnv* env, jobject thiz,
        jint bandIdx, jfloat freq, jfloat gainDB, jfloat q, jboolean enabled) {
    // This is handled through nativeSetDSPParams — the PEQ bands are part of DSPParams
    // For individual band updates, we'd need to cache the params
    // For simplicity, use nativeSetDSPParams for all updates
}

JNIEXPORT jboolean JNICALL
Java_com_audioboost_native_NativeAudioEngine_nativeIsRunning(
        JNIEnv* env, jobject thiz) {
    return gEngine ? gEngine->isRunning() : JNI_FALSE;
}

} // extern "C"
