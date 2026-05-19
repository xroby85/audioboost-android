package com.audioboost.native

/**
 * JNI bridge to the native C++ AudioEngine (Oboe + DSPChain).
 */
class NativeAudioEngine {

    companion object {
        init {
            System.loadLibrary("audioboost")
        }
    }

    // Lifecycle
    external fun nativeInit()
    external fun nativeStart()
    external fun nativeStop()
    external fun nativeDestroy()

    // Feed captured PCM data (interleaved float32 stereo)
    external fun nativeFeedCaptureData(data: FloatArray, numFrames: Int)

    // Update all DSP parameters at once
    external fun nativeSetDSPParams(
        inputDB: Float,
        bassDB: Float,
        trebleDB: Float,
        presenceDB: Float,
        exciter: Float,
        threshDB: Float,
        ratio: Float,
        makeupDB: Float,
        parallelMix: Float,
        stereoWidth: Float,
        haasMs: Float,
        outputDB: Float,
        deesserDB: Float,
        upscale: Float,
        ambienceWet: Float,
        ambienceRoom: Float,
        ambienceDamp: Float,
        ambiencePre: Float,
        surroundStr: Float,
        masterVol: Float
    )

    // Update individual PEQ band
    external fun nativeSetPEQBand(
        bandIdx: Int,
        freq: Float,
        gainDB: Float,
        q: Float,
        enabled: Boolean
    )

    // Check if engine is running
    external fun nativeIsRunning(): Boolean

    /**
     * Helper: update all params from a data class.
     */
    fun updateParams(params: DSPParameters) {
        nativeSetDSPParams(
            params.inputDB, params.bassDB, params.trebleDB, params.presenceDB,
            params.exciter, params.threshDB, params.ratio, params.makeupDB,
            params.parallelMix, params.stereoWidth, params.haasMs,
            params.outputDB, params.deesserDB, params.upscale,
            params.ambienceWet, params.ambienceRoom, params.ambienceDamp,
            params.ambiencePre, params.surroundStr, params.masterVol
        )
        for (i in 0 until 5) {
            val b = params.peq[i]
            nativeSetPEQBand(i, b.freq, b.gainDB, b.Q, b.enabled)
        }
    }
}

/**
 * Data class mirroring the C++ DSPParams struct.
 */
data class DSPParameters(
    val inputDB: Float = 0f,
    val bassDB: Float = 4f,
    val trebleDB: Float = 3f,
    val presenceDB: Float = 3f,
    val exciter: Float = 0.30f,
    val threshDB: Float = -22f,
    val ratio: Float = 5f,
    val makeupDB: Float = 7f,
    val parallelMix: Float = 0.40f,
    val stereoWidth: Float = 1.50f,
    val haasMs: Float = 12f,
    val outputDB: Float = 1f,
    val deesserDB: Float = 0f,
    val upscale: Float = 0f,
    val ambienceWet: Float = 0f,
    val ambienceRoom: Float = 0.50f,
    val ambienceDamp: Float = 0.45f,
    val ambiencePre: Float = 15f,
    val surroundStr: Float = 0f,
    val masterVol: Float = 1f,
    val peq: Array<PEQBand> = arrayOf(
        PEQBand(80f, 0f, 1.4f, false),
        PEQBand(250f, 0f, 1.4f, false),
        PEQBand(1000f, 0f, 1.4f, false),
        PEQBand(4000f, 0f, 1.4f, false),
        PEQBand(12000f, 0f, 1.4f, false)
    )
)

data class PEQBand(
    val freq: Float = 1000f,
    val gainDB: Float = 0f,
    val Q: Float = 1.4f,
    val enabled: Boolean = false
)
