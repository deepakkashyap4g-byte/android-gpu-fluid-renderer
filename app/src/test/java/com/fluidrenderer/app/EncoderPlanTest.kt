package com.fluidrenderer.app

import org.junit.Assert.*
import org.junit.Test

class EncoderPlanTest {
    @Test fun portraitKeepsFullResolutionAndTriesNativeFirst() {
        assertEquals(listOf(EncoderGeometry(1080,1920), EncoderGeometry(1920,1080,90)), EncoderPlan.geometries(1080,1920))
        assertEquals(listOf(EncoderGeometry(720,1280), EncoderGeometry(1280,720,90)), EncoderPlan.geometries(720,1280))
    }
    @Test fun landscapeAndSquareNeedNoRotation() {
        assertEquals(listOf(EncoderGeometry(1920,1080)), EncoderPlan.geometries(1920,1080))
        assertEquals(listOf(EncoderGeometry(1080,1080)), EncoderPlan.geometries(1080,1080))
    }
    @Test fun mediatekMisclassificationDoesNotHideEncoder() {
        assertTrue(EncoderPlan.hardwareCandidate("c2.mtk.avc.encoder",true,false))
        assertTrue(EncoderPlan.hardwareCandidate("OMX.MTK.VIDEO.ENCODER.AVC",true,false))
        assertFalse(EncoderPlan.hardwareCandidate("c2.android.avc.encoder",false,true))
        assertFalse(EncoderPlan.hardwareCandidate("OMX.google.h264.encoder",false,true))
        assertFalse(EncoderPlan.hardwareCandidate("c2.other.sw.encoder",true,false))
        assertTrue(EncoderPlan.hardwareCandidate("c2.vendor.avc.encoder",false,false))
    }
    @Test(expected = IllegalArgumentException::class) fun rejectOddSize() { EncoderPlan.geometries(1081,1920) }
}
