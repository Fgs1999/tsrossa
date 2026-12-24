package com.yuka.musicplayer.audio.harmonics

import android.content.SharedPreferences
import com.yuka.musicplayer.audio.AudioEngine

object HarmonicsPreferencesHelper {
    private const val PREF_ENABLED = "harmonics_enabled"
    private const val PREF_DRIVE_TYPE = "harmonics_drive_type"
    private const val PREF_INPUT_GAIN_DB = "harmonics_input_gain_db"
    private const val PREF_DRIVE = "harmonics_drive"
    private const val PREF_CHARACTER = "harmonics_character"
    private const val PREF_DYNAMICS_ENABLED = "harmonics_dynamics_enabled"
    private const val PREF_DYNAMICS = "harmonics_dynamics"
    private const val PREF_FILTER_POSITION = "harmonics_filter_position"
    private const val PREF_LOW_CUT_HZ = "harmonics_low_cut_hz"
    private const val PREF_LOW_CUT_POLES = "harmonics_low_cut_poles"
    private const val PREF_HIGH_CUT_HZ = "harmonics_high_cut_hz"
    private const val PREF_HIGH_CUT_POLES = "harmonics_high_cut_poles"
    private const val PREF_DRY_WET = "harmonics_dry_wet"
    private const val PREF_OUTPUT_GAIN_DB = "harmonics_output_gain_db"
    private const val PREF_AUTO_GAIN = "harmonics_auto_gain"

    fun load(prefs: SharedPreferences): HarmonicsDspState {
        val d = HarmonicsDspState()
        return HarmonicsDspState(
            enabled = prefs.getBoolean(PREF_ENABLED, d.enabled),
            driveType = prefs.getInt(PREF_DRIVE_TYPE, d.driveType),
            inputGainDb = prefs.getFloat(PREF_INPUT_GAIN_DB, d.inputGainDb.toFloat()).toDouble(),
            drive = prefs.getFloat(PREF_DRIVE, d.drive.toFloat()).toDouble(),
            character = prefs.getFloat(PREF_CHARACTER, d.character.toFloat()).toDouble(),
            dynamicsEnabled = prefs.getBoolean(PREF_DYNAMICS_ENABLED, d.dynamicsEnabled),
            dynamics = prefs.getFloat(PREF_DYNAMICS, d.dynamics.toFloat()).toDouble(),
            filterPosition = prefs.getInt(PREF_FILTER_POSITION, d.filterPosition),
            lowCutHz = prefs.getFloat(PREF_LOW_CUT_HZ, d.lowCutHz.toFloat()).toDouble(),
            lowCutPoles = prefs.getInt(PREF_LOW_CUT_POLES, d.lowCutPoles),
            highCutHz = prefs.getFloat(PREF_HIGH_CUT_HZ, d.highCutHz.toFloat()).toDouble(),
            highCutPoles = prefs.getInt(PREF_HIGH_CUT_POLES, d.highCutPoles),
            dryWet = prefs.getFloat(PREF_DRY_WET, d.dryWet.toFloat()).toDouble(),
            outputGainDb = prefs.getFloat(PREF_OUTPUT_GAIN_DB, d.outputGainDb.toFloat()).toDouble(),
            autoGainCompensation = prefs.getBoolean(PREF_AUTO_GAIN, d.autoGainCompensation)
        ).clamped()
    }

    fun save(prefs: SharedPreferences, state: HarmonicsDspState) {
        val c = state.clamped()
        prefs.edit()
            .putBoolean(PREF_ENABLED, c.enabled)
            .putInt(PREF_DRIVE_TYPE, c.driveType)
            .putFloat(PREF_INPUT_GAIN_DB, c.inputGainDb.toFloat())
            .putFloat(PREF_DRIVE, c.drive.toFloat())
            .putFloat(PREF_CHARACTER, c.character.toFloat())
            .putBoolean(PREF_DYNAMICS_ENABLED, c.dynamicsEnabled)
            .putFloat(PREF_DYNAMICS, c.dynamics.toFloat())
            .putInt(PREF_FILTER_POSITION, c.filterPosition)
            .putFloat(PREF_LOW_CUT_HZ, c.lowCutHz.toFloat())
            .putInt(PREF_LOW_CUT_POLES, c.lowCutPoles)
            .putFloat(PREF_HIGH_CUT_HZ, c.highCutHz.toFloat())
            .putInt(PREF_HIGH_CUT_POLES, c.highCutPoles)
            .putFloat(PREF_DRY_WET, c.dryWet.toFloat())
            .putFloat(PREF_OUTPUT_GAIN_DB, c.outputGainDb.toFloat())
            .putBoolean(PREF_AUTO_GAIN, c.autoGainCompensation)
            .apply()
    }

    fun applyToEngine(engine: AudioEngine, state: HarmonicsDspState) {
        val c = state.clamped()
        // Send parameters first so enabling + prepare() starts from the exact requested targets.
        engine.nativeSetHarmonicsParams(
            c.driveType,
            c.inputGainDb,
            c.drive,
            c.character,
            c.dynamicsEnabled,
            c.dynamics,
            c.filterPosition,
            c.lowCutHz,
            c.lowCutPoles,
            c.highCutHz,
            c.highCutPoles,
            c.dryWet,
            c.outputGainDb,
            c.autoGainCompensation
        )
        engine.nativeSetHarmonicsEnabled(c.enabled)
    }

    fun parseImportText(rawText: String): HarmonicsDspState? =
        HarmonicsPresetCodec.parseImportText(rawText)
}
