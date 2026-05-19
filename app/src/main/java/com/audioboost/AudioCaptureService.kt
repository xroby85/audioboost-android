package com.audioboost

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Context
import android.content.Intent
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioPlaybackCaptureConfiguration
import android.media.AudioRecord
import android.media.AudioTrack
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.IBinder
import android.util.Log
import com.audioboost.native.NativeAudioEngine

/**
 * Foreground service that captures system audio via MediaProjection +
 * AudioPlaybackCapture, and feeds it to the native AudioEngine for
 * DSP processing and Oboe output.
 */
class AudioCaptureService : Service() {

    companion object {
        const val TAG = "AudioCaptureService"
        const val CHANNEL_ID = "audioboost_capture"
        const val NOTIFICATION_ID = 1
        const val EXTRA_RESULT_CODE = "resultCode"
        const val EXTRA_RESULT_DATA = "resultData"

        var isRunning = false
            private set
    }

    private var mediaProjection: MediaProjection? = null
    private var audioRecord: AudioRecord? = null
    private var captureThread: Thread? = null
    @Volatile private var capturing = false

    private val nativeEngine = NativeAudioEngine()

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        createNotificationChannel()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val resultCode = intent?.getIntExtra(EXTRA_RESULT_CODE, -1) ?: -1
        val resultData = intent?.getParcelableExtra<Intent>(EXTRA_RESULT_DATA)

        if (resultCode == -1 || resultData == null) {
            Log.e(TAG, "No MediaProjection data")
            stopSelf()
            return START_NOT_STICKY
        }

        // Start foreground immediately (required before getMediaProjection)
        startForeground(NOTIFICATION_ID, buildNotification())

        // Get MediaProjection
        val mpManager = getSystemService(Context.MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        mediaProjection = mpManager.getMediaProjection(resultCode, resultData)

        if (mediaProjection == null) {
            Log.e(TAG, "Failed to create MediaProjection")
            stopSelf()
            return START_NOT_STICKY
        }

        // Register stop callback
        mediaProjection!!.registerCallback(object : MediaProjection.Callback() {
            override fun onStop() {
                Log.i(TAG, "MediaProjection stopped")
                stopCapture()
            }
        }, null)

        startCapture()
        return START_NOT_STICKY
    }

    override fun onDestroy() {
        stopCapture()
        mediaProjection?.stop()
        mediaProjection = null
        super.onDestroy()
    }

    private fun startCapture() {
        // AudioPlaybackCapture config
        val captureConfig = AudioPlaybackCaptureConfiguration.Builder(mediaProjection!!)
            .addMatchingUsage(AudioAttributes.USAGE_MEDIA)
            .addMatchingUsage(AudioAttributes.USAGE_GAME)
            .addMatchingUsage(AudioAttributes.USAGE_UNKNOWN)
            .build()

        val sampleRate = 44100
        val channels = 2
        val channelMask = AudioFormat.CHANNEL_IN_STEREO
        val encoding = AudioFormat.ENCODING_PCM_FLOAT
        val blockSize = 1024

        val minBufIn = AudioRecord.getMinBufferSize(sampleRate, channelMask, encoding)
        val bufSizeIn = maxOf(blockSize * channels * 4, minBufIn)

        audioRecord = AudioRecord.Builder()
            .setAudioPlaybackCaptureConfig(captureConfig)
            .setAudioFormat(
                AudioFormat.Builder()
                    .setEncoding(encoding)
                    .setSampleRate(sampleRate)
                    .setChannelMask(channelMask)
                    .build()
            )
            .setBufferSizeInBytes(bufSizeIn)
            .build()

        // Initialize native engine
        nativeEngine.nativeInit()
        nativeEngine.nativeStart()

        audioRecord!!.startRecording()
        capturing = true
        isRunning = true

        // Capture thread — reads PCM and feeds to native engine
        captureThread = Thread({
            Log.i(TAG, "Capture thread started: ${sampleRate}Hz, ${channels}ch")
            val buffer = FloatArray(blockSize * channels)
            var errCount = 0

            while (capturing) {
                val read = audioRecord!!.read(buffer, 0, buffer.size, AudioRecord.READ_BLOCKING)
                if (read > 0) {
                    val numFrames = read / channels
                    nativeEngine.nativeFeedCaptureData(buffer, numFrames)
                } else if (read < 0) {
                    errCount++
                    if (errCount <= 5) {
                        Log.e(TAG, "AudioRecord read error: $read")
                    }
                }
            }
            Log.i(TAG, "Capture thread stopped")
        }, "AudioCapture").also { it.start() }

        Log.i(TAG, "Capture started")
    }

    private fun stopCapture() {
        capturing = false
        isRunning = false

        captureThread?.join(2000)
        captureThread = null

        audioRecord?.let {
            try { it.stop() } catch (_: Exception) {}
            try { it.release() } catch (_: Exception) {}
        }
        audioRecord = null

        nativeEngine.nativeStop()
        nativeEngine.nativeDestroy()

        stopForeground(STOP_FOREGROUND_REMOVE)
        stopSelf()
        Log.i(TAG, "Capture stopped")
    }

    private fun createNotificationChannel() {
        val channel = NotificationChannel(
            CHANNEL_ID, "AudioBoost Capture",
            NotificationManager.IMPORTANCE_LOW
        ).apply {
            description = "System audio capture active"
        }
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(channel)
    }

    private fun buildNotification(): Notification {
        return Notification.Builder(this, CHANNEL_ID)
            .setContentTitle("AudioBoost")
            .setContentText("Processing system audio...")
            .setSmallIcon(android.R.drawable.ic_media_play)
            .setOngoing(true)
            .build()
    }
}
