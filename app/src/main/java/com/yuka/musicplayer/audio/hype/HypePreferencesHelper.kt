package com.yuka.musicplayer.audio.hype

import com.yuka.musicplayer.audio.AudioEngine
import kotlinx.coroutines.flow.MutableStateFlow

object HypePreferencesHelper {
    /** Last imported preset, observed by the HYPE tab so its sliders match the sound. */
    val importedState = MutableStateFlow<HypeDspState?>(null)

    fun parseImportText(rawText: String): HypeDspState? = try {
        HypeDspState.fromJson(org.json.JSONObject(rawText))
    } catch (e: Exception) {
        null
    }

    fun applyToEngine(engine: AudioEngine, state: HypeDspState) {
        val c = state.clamped()
        engine.setHypeGlobal(
            c.mix, c.target, c.tone, c.autoGain, c.finalClipperMode, c.fc1, c.fc2
        )
        c.bands.forEachIndexed { i, b ->
            engine.setHypeBand(
                i, b.compMode, b.body, b.transient, b.maxGain, b.gateThreshold,
                b.parallelGate, b.harmMode, b.drive, b.intensity, b.widthDry, b.widthWet
            )
        }
        engine.setHypeEnabled(c.enabled)
    }
}
