package com.audioboost

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.media.projection.MediaProjectionManager
import android.os.Build
import android.os.Bundle
import android.widget.Button
import android.widget.SeekBar
import android.widget.TextView
import android.widget.ToggleButton
import androidx.appcompat.app.AppCompatActivity
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import com.audioboost.native.DSPParameters
import com.audioboost.native.NativeAudioEngine
import com.audioboost.native.PEQBand

class MainActivity : AppCompatActivity() {

    companion object {
        private const val REQUEST_CODE_PERMISSIONS = 1001
        private const val REQUEST_CODE_MP = 1002
    }

    private lateinit var nativeEngine: NativeAudioEngine
    private var currentParams = DSPParameters()

    // UI elements
    private lateinit var btnStart: Button
    private lateinit var tvStatus: TextView

    // Sliders
    private lateinit var slBass: SeekBar
    private lateinit var slTreble: SeekBar
    private lateinit var slPresence: SeekBar
    private lateinit var slExciter: SeekBar
    private lateinit var slCompThresh: SeekBar
    private lateinit var slCompRatio: SeekBar
    private lateinit var slMakeup: SeekBar
    private lateinit var slStereoWidth: SeekBar
    private lateinit var slHaas: SeekBar
    private lateinit var slOutput: SeekBar
    private lateinit var slDeesser: SeekBar
    private lateinit var slUpscale: SeekBar
    private lateinit var slAmbience: SeekBar
    private lateinit var slRoomSize: SeekBar
    private lateinit var slSurround: SeekBar
    private lateinit var slMaster: SeekBar

    // Value labels
    private lateinit var tvBass: TextView
    private lateinit var tvTreble: TextView
    private lateinit var tvPresence: TextView
    private lateinit var tvExciter: TextView
    private lateinit var tvCompThresh: TextView
    private lateinit var tvCompRatio: TextView
    private lateinit var tvMakeup: TextView
    private lateinit var tvStereoWidth: TextView
    private lateinit var tvHaas: TextView
    private lateinit var tvOutput: TextView
    private lateinit var tvDeesser: TextView
    private lateinit var tvUpscale: TextView
    private lateinit var tvAmbience: TextView
    private lateinit var tvRoomSize: TextView
    private lateinit var tvSurround: TextView
    private lateinit var tvMaster: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        nativeEngine = NativeAudioEngine()

        initViews()
        setupSliders()
        requestPermissions()

        btnStart.setOnClickListener {
            if (AudioCaptureService.isRunning) {
                stopCapture()
            } else {
                startCapture()
            }
        }
    }

    override fun onDestroy() {
        super.onDestroy()
    }

    private fun initViews() {
        btnStart = findViewById(R.id.btn_start)
        tvStatus = findViewById(R.id.tv_status)

        slBass = findViewById(R.id.sl_bass)
        slTreble = findViewById(R.id.sl_treble)
        slPresence = findViewById(R.id.sl_presence)
        slExciter = findViewById(R.id.sl_exciter)
        slCompThresh = findViewById(R.id.sl_comp_thresh)
        slCompRatio = findViewById(R.id.sl_comp_ratio)
        slMakeup = findViewById(R.id.sl_makeup)
        slStereoWidth = findViewById(R.id.sl_stereo_width)
        slHaas = findViewById(R.id.sl_haas)
        slOutput = findViewById(R.id.sl_output)
        slDeesser = findViewById(R.id.sl_deesser)
        slUpscale = findViewById(R.id.sl_upscale)
        slAmbience = findViewById(R.id.sl_ambience)
        slRoomSize = findViewById(R.id.sl_room_size)
        slSurround = findViewById(R.id.sl_surround)
        slMaster = findViewById(R.id.sl_master)

        tvBass = findViewById(R.id.tv_bass)
        tvTreble = findViewById(R.id.tv_treble)
        tvPresence = findViewById(R.id.tv_presence)
        tvExciter = findViewById(R.id.tv_exciter)
        tvCompThresh = findViewById(R.id.tv_comp_thresh)
        tvCompRatio = findViewById(R.id.tv_comp_ratio)
        tvMakeup = findViewById(R.id.tv_makeup)
        tvStereoWidth = findViewById(R.id.tv_stereo_width)
        tvHaas = findViewById(R.id.tv_haas)
        tvOutput = findViewById(R.id.tv_output)
        tvDeesser = findViewById(R.id.tv_deesser)
        tvUpscale = findViewById(R.id.tv_upscale)
        tvAmbience = findViewById(R.id.tv_ambience)
        tvRoomSize = findViewById(R.id.tv_room_size)
        tvSurround = findViewById(R.id.tv_surround)
        tvMaster = findViewById(R.id.tv_master)
    }

    private fun setupSliders() {
        // Bass: -3 to +10 dB (default 4)
        setupSlider(slBass, tvBass, -3f, 10f, 4f, "dB") { v ->
            currentParams = currentParams.copy(bassDB = v)
            updateDSP()
        }
        // Treble: -3 to +10 dB (default 3)
        setupSlider(slTreble, tvTreble, -3f, 10f, 3f, "dB") { v ->
            currentParams = currentParams.copy(trebleDB = v)
            updateDSP()
        }
        // Presence: -3 to +10 dB (default 3)
        setupSlider(slPresence, tvPresence, -3f, 10f, 3f, "dB") { v ->
            currentParams = currentParams.copy(presenceDB = v)
            updateDSP()
        }
        // Exciter: 0 to 1 (default 0.30)
        setupSlider(slExciter, tvExciter, 0f, 1f, 0.30f, "") { v ->
            currentParams = currentParams.copy(exciter = v)
            updateDSP()
        }
        // Compressor Threshold: -40 to -6 dB (default -22)
        setupSlider(slCompThresh, tvCompThresh, -40f, -6f, -22f, "dB") { v ->
            currentParams = currentParams.copy(threshDB = v)
            updateDSP()
        }
        // Ratio: 1 to 12 (default 5)
        setupSlider(slCompRatio, tvCompRatio, 1f, 12f, 5f, ":1") { v ->
            currentParams = currentParams.copy(ratio = v)
            updateDSP()
        }
        // Makeup: 0 to 15 dB (default 7)
        setupSlider(slMakeup, tvMakeup, 0f, 15f, 7f, "dB") { v ->
            currentParams = currentParams.copy(makeupDB = v)
            updateDSP()
        }
        // Stereo Width: 1.0 to 3.0 (default 1.5)
        setupSlider(slStereoWidth, tvStereoWidth, 1f, 3f, 1.50f, "x") { v ->
            currentParams = currentParams.copy(stereoWidth = v)
            updateDSP()
        }
        // Haas Delay: 0 to 30 ms (default 12)
        setupSlider(slHaas, tvHaas, 0f, 30f, 12f, "ms") { v ->
            currentParams = currentParams.copy(haasMs = v)
            updateDSP()
        }
        // Output: -6 to +6 dB (default 1)
        setupSlider(slOutput, tvOutput, -6f, 6f, 1f, "dB") { v ->
            currentParams = currentParams.copy(outputDB = v)
            updateDSP()
        }
        // De-esser: 0 to 12 dB (default 0)
        setupSlider(slDeesser, tvDeesser, 0f, 12f, 0f, "dB") { v ->
            currentParams = currentParams.copy(deesserDB = v)
            updateDSP()
        }
        // HF Upscale: 0 to 1 (default 0)
        setupSlider(slUpscale, tvUpscale, 0f, 1f, 0f, "") { v ->
            currentParams = currentParams.copy(upscale = v)
            updateDSP()
        }
        // Ambience: 0 to 1 (default 0)
        setupSlider(slAmbience, tvAmbience, 0f, 1f, 0f, "") { v ->
            currentParams = currentParams.copy(ambienceWet = v)
            updateDSP()
        }
        // Room Size: 0.1 to 0.9 (default 0.5)
        setupSlider(slRoomSize, tvRoomSize, 0.1f, 0.9f, 0.50f, "") { v ->
            currentParams = currentParams.copy(ambienceRoom = v)
            updateDSP()
        }
        // Surround: 0 to 1 (default 0)
        setupSlider(slSurround, tvSurround, 0f, 1f, 0f, "") { v ->
            currentParams = currentParams.copy(surroundStr = v)
            updateDSP()
        }
        // Master: 0 to 200% (default 100)
        setupSlider(slMaster, tvMaster, 0f, 200f, 100f, "%") { v ->
            currentParams = currentParams.copy(masterVol = v / 100f)
            updateDSP()
        }
    }

    private fun setupSlider(
        seekBar: SeekBar, label: TextView,
        min: Float, max: Float, default: Float, unit: String,
        onChange: (Float) -> Unit
    ) {
        val range = max - min
        val progress = ((default - min) / range * 1000).toInt()
        seekBar.max = 1000
        seekBar.progress = progress
        label.text = formatValue(default, unit)

        seekBar.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(sb: SeekBar?, progress: Int, fromUser: Boolean) {
                val value = min + (progress / 1000f) * range
                label.text = formatValue(value, unit)
                if (fromUser) onChange(value)
            }
            override fun onStartTrackingTouch(sb: SeekBar?) {}
            override fun onStopTrackingTouch(sb: SeekBar?) {}
        })
    }

    private fun formatValue(v: Float, unit: String): String {
        return when (unit) {
            "dB" -> String.format("%+.1f dB", v)
            ":1" -> String.format("%.1f:1", v)
            "ms" -> String.format("%.0f ms", v)
            "x"  -> String.format("%.2fx", v)
            "%"  -> String.format("%.0f%%", v)
            else -> String.format("%.2f", v)
        }
    }

    private fun updateDSP() {
        if (AudioCaptureService.isRunning) {
            nativeEngine.updateParams(currentParams)
        }
    }

    private fun startCapture() {
        if (!hasPermissions()) {
            requestPermissions()
            return
        }

        val mpManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        startActivityForResult(mpManager.createScreenCaptureIntent(), REQUEST_CODE_MP)
    }

    private fun stopCapture() {
        val intent = Intent(this, AudioCaptureService::class.java)
        stopService(intent)
        runOnUiThread {
            btnStart.text = "▶  START"
            tvStatus.text = "Stopped"
        }
    }

    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQUEST_CODE_MP && resultCode == Activity.RESULT_OK && data != null) {
            val intent = Intent(this, AudioCaptureService::class.java).apply {
                putExtra(AudioCaptureService.EXTRA_RESULT_CODE, resultCode)
                putExtra(AudioCaptureService.EXTRA_RESULT_DATA, data)
            }
            startForegroundService(intent)

            // Give service time to initialize, then send initial params
            btnStart.postDelayed({
                nativeEngine.nativeInit()
                nativeEngine.updateParams(currentParams)
                nativeEngine.nativeStart()
            }, 500)

            btnStart.text = "⏹  STOP"
            tvStatus.text = "Processing audio..."
        } else {
            tvStatus.text = "Permission denied"
        }
    }

    private fun hasPermissions(): Boolean {
        val perms = mutableListOf(Manifest.permission.RECORD_AUDIO)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            perms.add(Manifest.permission.POST_NOTIFICATIONS)
        }
        return perms.all {
            ContextCompat.checkSelfPermission(this, it) == PackageManager.PERMISSION_GRANTED
        }
    }

    private fun requestPermissions() {
        val perms = mutableListOf(Manifest.permission.RECORD_AUDIO)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            perms.add(Manifest.permission.POST_NOTIFICATIONS)
        }
        ActivityCompat.requestPermissions(this, perms.toTypedArray(), REQUEST_CODE_PERMISSIONS)
    }
}
