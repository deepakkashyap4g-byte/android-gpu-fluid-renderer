package com.fluidrenderer.app

import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.media.MediaFormat
import android.media.MediaMuxer
import android.os.Build
import android.os.ParcelFileDescriptor
import android.os.SystemClock
import android.view.Surface
import android.util.Log

/** Surface input stays on the phone GPU; the selected codec must be hardware. */
class VideoEncoder(
    width: Int,
    height: Int,
    fps: Int,
    bitrate: Int,
    private val outputFd: ParcelFileDescriptor
) : AutoCloseable {
    private var codec: MediaCodec? = null
    private var muxer: MediaMuxer? = null
    private var surface: Surface? = null
    val inputSurface: Surface get() = checkNotNull(surface)
    var codecName: String = ""
        private set
    var rotationDegrees: Int = 0
        private set
    private var trackIndex = -1
    private var muxerStarted = false
    private var eosSignalled = false
    private var eosReceived = false
    private var closed = false
    private var samplesWritten = 0
    private val bufferInfo = MediaCodec.BufferInfo()

    init {
        try {
            // Vendor capability tables can reject rotated sizes or mislabel MTK codecs.
            // Treat metadata as diagnostics. configure/createInputSurface/start decides support.
            val diagnostics = mutableListOf<String>()
            val candidates = MediaCodecList(MediaCodecList.ALL_CODECS).codecInfos
                .filter { info ->
                    info.isEncoder && info.supportedTypes.any { it.equals(MediaFormat.MIMETYPE_VIDEO_AVC, true) } &&
                        EncoderPlan.hardwareCandidate(info.name,
                            Build.VERSION.SDK_INT >= 29 && info.isSoftwareOnly,
                            Build.VERSION.SDK_INT < 29 || info.isHardwareAccelerated)
                }
                .distinctBy { it.name.lowercase(java.util.Locale.ROOT) }
                .sortedBy { if (Build.VERSION.SDK_INT >= 29 && it.isHardwareAccelerated) 0 else 1 }
            candidateLoop@ for (geometry in EncoderPlan.geometries(width, height)) {
                for (info in candidates) {
                    val caps = runCatching { info.getCapabilitiesForType(MediaFormat.MIMETYPE_VIDEO_AVC) }.getOrNull()
                    val video = caps?.videoCapabilities
                    val advertised = runCatching {
                        video?.areSizeAndRateSupported(geometry.width, geometry.height, fps.toDouble())
                    }.getOrNull()
                    Log.i("VideoEncoder", "Probe ${info.name} ${geometry.width}x${geometry.height} @$fps advertised=$advertised surface=${caps?.colorFormats?.contains(MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)}")
                    // BT.709, vendor defaults, then a conservative AVC baseline/bitrate retry.
                    for (mode in 0..2) {
                        var attempt: MediaCodec? = null
                        var attemptSurface: Surface? = null
                        var started = false
                        try {
                            val requestedBitrate = if (mode == 2) minOf(bitrate, 8_000_000) else bitrate
                            val selectedBitrate = video?.bitrateRange?.let { requestedBitrate.coerceIn(it.lower, it.upper) } ?: requestedBitrate
                            val format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, geometry.width, geometry.height).apply {
                                setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
                                setInteger(MediaFormat.KEY_BIT_RATE, selectedBitrate)
                                setInteger(MediaFormat.KEY_FRAME_RATE, fps)
                                setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1)
                                if (mode == 0) {
                                    setInteger(MediaFormat.KEY_COLOR_STANDARD, MediaFormat.COLOR_STANDARD_BT709)
                                    setInteger(MediaFormat.KEY_COLOR_TRANSFER, MediaFormat.COLOR_TRANSFER_SDR_VIDEO)
                                    setInteger(MediaFormat.KEY_COLOR_RANGE, MediaFormat.COLOR_RANGE_LIMITED)
                                }
                                if (mode == 2) setInteger(MediaFormat.KEY_PROFILE, MediaCodecInfo.CodecProfileLevel.AVCProfileBaseline)
                            }
                            attempt = MediaCodec.createByCodecName(info.name)
                            attempt.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
                            attemptSurface = attempt.createInputSurface()
                            attempt.start()
                            started = true
                            codec = attempt
                            surface = attemptSurface
                            rotationDegrees = geometry.rotation
                            codecName = "${info.name} • ${geometry.width}×${geometry.height}" +
                                if (geometry.rotation != 0) " → portrait" else ""
                            break@candidateLoop
                        } catch (error: Exception) {
                            val detail = "${info.name} ${geometry.width}x${geometry.height} mode=$mode: ${error.javaClass.simpleName}: ${error.message}" +
                                if (error is MediaCodec.CodecException) " [${error.diagnosticInfo}]" else ""
                            diagnostics.add(detail)
                            Log.w("VideoEncoder", detail, error)
                            if (started) runCatching { attempt?.stop() }
                            runCatching { attemptSurface?.release() }
                            runCatching { attempt?.release() }
                        }
                    }
                }
            }
            check(codec != null) {
                "Hardware AVC export failed for $width × $height at $fps FPS on ${Build.MODEL}. " +
                    if (candidates.isEmpty()) "No vendor AVC encoder was listed."
                    else diagnostics.takeLast(6).joinToString(" | ")
            }
            muxer = MediaMuxer(outputFd.fileDescriptor, MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4).apply {
                setOrientationHint(rotationDegrees)
            }
        } catch (error: Throwable) {
            close()
            throw error
        }
    }

    fun drain(endOfStream: Boolean) {
        check(!closed) { "Encoder is closed" }
        val activeCodec = checkNotNull(codec)
        if (endOfStream && !eosSignalled) {
            activeCodec.signalEndOfInputStream()
            eosSignalled = true
        }
        val deadline = SystemClock.elapsedRealtime() + 30_000
        while (!eosReceived) {
            when (val index = activeCodec.dequeueOutputBuffer(bufferInfo, if (endOfStream) 10_000L else 0L)) {
                MediaCodec.INFO_TRY_AGAIN_LATER -> {
                    if (!endOfStream) return
                    check(SystemClock.elapsedRealtime() < deadline) { "Hardware encoder did not finish within 30 seconds" }
                }
                MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                    check(!muxerStarted) { "Encoder output format changed after MP4 track creation" }
                    trackIndex = checkNotNull(muxer).addTrack(activeCodec.outputFormat)
                    checkNotNull(muxer).start()
                    muxerStarted = true
                }
                else -> if (index >= 0) {
                    try {
                        if (bufferInfo.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0 && bufferInfo.size > 0) {
                            check(muxerStarted) { "Encoder produced a frame before its output format" }
                            val buffer = checkNotNull(activeCodec.getOutputBuffer(index)) { "Encoder output buffer is unavailable" }
                            buffer.position(bufferInfo.offset)
                            buffer.limit(bufferInfo.offset + bufferInfo.size)
                            checkNotNull(muxer).writeSampleData(trackIndex, buffer, bufferInfo)
                            samplesWritten++
                        }
                        eosReceived = bufferInfo.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0
                    } finally { activeCodec.releaseOutputBuffer(index, false) }
                }
            }
        }
    }

    /** Completion is reported only after EOS and successful MP4 finalization. */
    fun finish() {
        if (closed) return
        try {
            drain(true)
            check(muxerStarted && samplesWritten > 0) { "The hardware encoder produced no video frames" }
            checkNotNull(muxer).stop()
            muxerStarted = false
        } finally { close() }
    }

    override fun close() {
        if (closed) return
        closed = true
        runCatching { codec?.stop() }
        runCatching { codec?.release() }
        runCatching { surface?.release() }
        runCatching { if (muxerStarted) muxer?.stop() }
        runCatching { muxer?.release() }
        runCatching { outputFd.close() }
        codec = null
        muxer = null
        surface = null
        muxerStarted = false
    }
}
