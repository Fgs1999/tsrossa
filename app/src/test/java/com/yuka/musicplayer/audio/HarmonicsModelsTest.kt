package com.yuka.musicplayer.audio

import com.yuka.musicplayer.audio.harmonics.HarmonicsDspState
import com.yuka.musicplayer.audio.harmonics.HarmonicsPreferencesHelper
import com.yuka.musicplayer.audio.harmonics.HarmonicsPresetCodec
import com.yuka.musicplayer.audio.harmonics.HarmonicsPresets
import com.yuka.musicplayer.testing.FakeSharedPreferences
import com.yuka.musicplayer.ui.diagnostics.LiveSignalPathSnapshot
import com.yuka.musicplayer.ui.diagnostics.resolveDspPipelineStatusLabel
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class HarmonicsModelsTest {

    @Test
    fun defaultStateIsBypassedAndClampingKeepsNativeRanges() {
        val fresh = HarmonicsDspState()
        assertFalse(fresh.enabled)
        assertEquals(1.0, fresh.dryWet, 1e-9)
        assertEquals(10.0, fresh.lowCutHz, 1e-9)
        assertEquals(20000.0, fresh.highCutHz, 1e-9)
        assertEquals(5, HarmonicsDspState.DRIVE_LABELS.size)

        val wild = HarmonicsDspState(
            driveType = 99,
            inputGainDb = 120.0,
            drive = 5.0,
            character = -9.0,
            dynamics = 9.0,
            filterPosition = 7,
            lowCutHz = 1.0,
            lowCutPoles = 0,
            highCutHz = 99999.0,
            highCutPoles = 9,
            dryWet = -1.0,
            outputGainDb = -99.0
        ).clamped()
        assertEquals(4, wild.driveType)
        assertEquals(24.0, wild.inputGainDb, 1e-9)
        assertEquals(1.0, wild.drive, 1e-9)
        assertEquals(-1.0, wild.character, 1e-9)
        assertEquals(1.5, wild.dynamics, 1e-9)
        assertEquals(1, wild.filterPosition)
        assertEquals(10.0, wild.lowCutHz, 1e-9)
        assertEquals(1, wild.lowCutPoles)
        assertEquals(20000.0, wild.highCutHz, 1e-9)
        assertEquals(3, wild.highCutPoles)
        assertEquals(0.0, wild.dryWet, 1e-9)
        assertEquals(-24.0, wild.outputGainDb, 1e-9)
    }

    @Test
    fun builtInPresetsAreValidAndWithinRanges() {
        assertEquals(5, HarmonicsPresets.ALL.size)
        assertEquals(setOf(0, 1, 2, 3, 4), HarmonicsPresets.ALL.map { it.state.driveType }.toSet())
        for (preset in HarmonicsPresets.ALL) {
            val s = preset.state
            assertEquals(s, s.clamped())
            assertTrue(preset.name.isNotBlank())
        }
    }

    @Test
    fun sharedPreferencesRoundTripPreservesAllFields() {
        val prefs = FakeSharedPreferences()
        val fresh = HarmonicsPreferencesHelper.load(prefs)
        assertFalse(fresh.enabled)

        val custom = HarmonicsDspState(
            enabled = true,
            driveType = HarmonicsDspState.DRIVE_MODERN,
            inputGainDb = -3.5,
            drive = 0.72,
            character = 0.35,
            dynamicsEnabled = false,
            dynamics = -0.4,
            filterPosition = HarmonicsDspState.FILTER_POST,
            lowCutHz = 55.0,
            lowCutPoles = 3,
            highCutHz = 14500.0,
            highCutPoles = 2,
            dryWet = 0.8,
            outputGainDb = 1.25,
            autoGainCompensation = true
        )
        HarmonicsPreferencesHelper.save(prefs, custom)
        val restored = HarmonicsPreferencesHelper.load(prefs)
        assertEquals(custom.driveType, restored.driveType)
        assertEquals(custom.enabled, restored.enabled)
        assertEquals(custom.dynamicsEnabled, restored.dynamicsEnabled)
        assertEquals(custom.filterPosition, restored.filterPosition)
        assertEquals(custom.autoGainCompensation, restored.autoGainCompensation)
        assertEquals(custom.inputGainDb, restored.inputGainDb, 1e-4)
        assertEquals(custom.drive, restored.drive, 1e-4)
        assertEquals(custom.character, restored.character, 1e-4)
        assertEquals(custom.dynamics, restored.dynamics, 1e-4)
        assertEquals(custom.lowCutHz, restored.lowCutHz, 1e-3)
        assertEquals(custom.lowCutPoles, restored.lowCutPoles)
        assertEquals(custom.highCutHz, restored.highCutHz, 1e-2)
        assertEquals(custom.highCutPoles, restored.highCutPoles)
        assertEquals(custom.dryWet, restored.dryWet, 1e-4)
        assertEquals(custom.outputGainDb, restored.outputGainDb, 1e-4)
    }

    @Test
    fun presetJsonAndShareCodeRoundTripAndRejectForeignJson() {
        val state = HarmonicsPresets.ALL[2].state
        val json = HarmonicsPresetCodec.buildExportJson(state)
        val fromJson = HarmonicsPresetCodec.parseImportText(json)
        assertNotNull(fromJson)
        assertEquals(state.driveType, fromJson!!.driveType)
        assertEquals(state.drive, fromJson.drive, 1e-9)
        assertEquals(state.dynamicsEnabled, fromJson.dynamicsEnabled)

        val share = HarmonicsPresetCodec.exportShareCode(state)
        val fromShare = HarmonicsPresetCodec.parseImportText(share)
        assertNotNull(fromShare)
        assertEquals(state.driveType, fromShare!!.driveType)
        assertEquals(state.character, fromShare.character, 1e-9)

        assertNull(HarmonicsPresetCodec.parseImportText("{\"format\":\"peq\",\"bands\":[]}"))
        assertNull(HarmonicsPresetCodec.parseImportText("not a preset"))
    }

    @Test
    fun signalPathSnapshotDecodesHarmonicsBitAndPipelineLabel() {
        val floats = FloatArray(LiveSignalPathSnapshot.FLOAT_ARRAY_SIZE)
        val ints = IntArray(LiveSignalPathSnapshot.INT_ARRAY_SIZE)
        ints[0] = LiveSignalPathSnapshot.FLAG_HARMONICS_EFFECTIVE or LiveSignalPathSnapshot.FLAG_COMP_EFFECTIVE
        val snap = LiveSignalPathSnapshot.fromRawArrays(floats, ints)
        assertTrue(snap.harmonicsEffective)
        assertTrue(snap.compEffective)
        assertFalse(snap.hypeEffective)

        assertEquals(
            "ACTIVE (64-Bit Harmonics + DTC)",
            resolveDspPipelineStatusLabel(
                isBitPerfectDirectPass = false,
                isPeqEnabled = false,
                isCompressorEnabled = false,
                isHardwareVolumeActive = false,
                isHarmonicsEnabled = true
            )
        )
        assertEquals(
            "ACTIVE (64-Bit PEQ + Harmonics + DTC)",
            resolveDspPipelineStatusLabel(
                isBitPerfectDirectPass = false,
                isPeqEnabled = true,
                isCompressorEnabled = false,
                isHardwareVolumeActive = false,
                isHarmonicsEnabled = true
            )
        )
        assertEquals(
            "BYPASSED (100% Bit-Perfect)",
            resolveDspPipelineStatusLabel(
                isBitPerfectDirectPass = true,
                isPeqEnabled = false,
                isCompressorEnabled = false,
                isHardwareVolumeActive = false,
                isHarmonicsEnabled = false
            )
        )
    }
}
