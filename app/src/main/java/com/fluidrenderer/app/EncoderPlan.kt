package com.fluidrenderer.app

/** Render size never changes. Only the storage orientation may be rotated. */
internal data class EncoderGeometry(val width: Int, val height: Int, val rotation: Int = 0)

internal object EncoderPlan {
    fun geometries(width: Int, height: Int): List<EncoderGeometry> {
        require(width > 0 && height > 0 && width % 2 == 0 && height % 2 == 0)
        return if (height > width) listOf(EncoderGeometry(width, height), EncoderGeometry(height, width, 90))
        else listOf(EncoderGeometry(width, height))
    }

    fun hardwareCandidate(name: String, softwareOnly: Boolean, accelerated: Boolean): Boolean {
        val n = name.lowercase(java.util.Locale.ROOT)
        if (n.startsWith("omx.google.") || n.startsWith("c2.android.")) return false
        val mediatek = n.startsWith("c2.mtk.") || n.startsWith("omx.mtk.")
        return mediatek || (!softwareOnly && (accelerated || n.startsWith("omx.") || n.startsWith("c2.")))
    }
}
