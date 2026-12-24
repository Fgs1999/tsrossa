package com.yuka.musicplayer.audio.basslane

import com.yuka.musicplayer.audio.AudioEngine
import kotlinx.coroutines.flow.MutableStateFlow

object BasslanePreferencesHelper {
    /** Last imported preset, observed by the Basslane tab so its sliders match the sound. */
    val importedState = MutableStateFlow<BasslaneDspState?>(null)

    fun parseImportText(rawText: String): BasslaneDspState? = try {
        BasslaneDspState.fromJson(org.json.JSONObject(rawText))
    } catch (e: Exception) {
        null
    }

    fun applyToEngine(engine: AudioEngine, state: BasslaneDspState) {
        val c = state.clamped()
        engine.nativeSetBasslaneParams(
            c.linearPhase,
            c.subFilterEnabled,
            c.subFreqHz,
            c.subMode,
            c.subSlope,
            c.subBoostAmount,
            c.subPost,
            c.filterType,
            c.freqHz,
            c.lpSlope,
            c.bpWidthMode,
            c.monoMode,
            c.recAmount,
            c.recSpeedMs,
            c.recDelayMs,
            c.harmSource,
            c.harmType,
            c.harmAmount,
            c.harmMidSide,
            c.harmDampen,
            c.harmCompress,
            c.harmLevel,
            c.width,
            c.dynMode,
            c.dynThreshDb,
            c.dynReleaseMs,
            c.dynAmount,
            c.bandGainDb,
            c.inputGainDb,
            c.outputGainDb,
            c.limiterEnabled,
            c.limitThresholdDb,
            c.monitorMode
        )
        engine.nativeSetBasslaneEnabled(c.enabled)
    }
}