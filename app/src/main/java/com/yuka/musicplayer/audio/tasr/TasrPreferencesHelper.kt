package com.yuka.musicplayer.audio.tasr

import android.content.SharedPreferences
import com.yuka.musicplayer.audio.AudioEngine

object TasrPreferencesHelper {
    private const val PREF_ENABLED = "tasr_enabled"
    private const val PREF_AMOUNT = "tasr_amount"
    private const val PREF_GMAX_DB = "tasr_gmax_db"
    private const val PREF_ATTACK_MS = "tasr_attack_ms"
    private const val PREF_RELEASE_MS = "tasr_release_ms"
    private const val PREF_TONE_LOWS_DB = "tasr_tone_lows_db"
    private const val PREF_TONE_LO_MIDS_DB = "tasr_tone_lo_mids_db"
    private const val PREF_TONE_HI_MIDS_DB = "tasr_tone_hi_mids_db"
    private const val PREF_TONE_HIGHS_DB = "tasr_tone_highs_db"

    fun load(prefs: SharedPreferences): TasrDspState {
        val d = TasrDspState()
        return TasrDspState(
            enabled = prefs.getBoolean(PREF_ENABLED, d.enabled),
            amount = prefs.getFloat(PREF_AMOUNT, d.amount.toFloat()).toDouble(),
            gmaxDb = prefs.getFloat(PREF_GMAX_DB, d.gmaxDb.toFloat()).toDouble(),
            attackMs = prefs.getFloat(PREF_ATTACK_MS, d.attackMs.toFloat()).toDouble(),
            releaseMs = prefs.getFloat(PREF_RELEASE_MS, d.releaseMs.toFloat()).toDouble(),
            toneLowsDb = prefs.getFloat(PREF_TONE_LOWS_DB, d.toneLowsDb.toFloat()).toDouble(),
            toneLoMidsDb = prefs.getFloat(PREF_TONE_LO_MIDS_DB, d.toneLoMidsDb.toFloat()).toDouble(),
            toneHiMidsDb = prefs.getFloat(PREF_TONE_HI_MIDS_DB, d.toneHiMidsDb.toFloat()).toDouble(),
            toneHighsDb = prefs.getFloat(PREF_TONE_HIGHS_DB, d.toneHighsDb.toFloat()).toDouble()
        ).clamped()
    }

    fun save(prefs: SharedPreferences, state: TasrDspState) {
        val c = state.clamped()
        prefs.edit()
            .putBoolean(PREF_ENABLED, c.enabled)
            .putFloat(PREF_AMOUNT, c.amount.toFloat())
            .putFloat(PREF_GMAX_DB, c.gmaxDb.toFloat())
            .putFloat(PREF_ATTACK_MS, c.attackMs.toFloat())
            .putFloat(PREF_RELEASE_MS, c.releaseMs.toFloat())
            .putFloat(PREF_TONE_LOWS_DB, c.toneLowsDb.toFloat())
            .putFloat(PREF_TONE_LO_MIDS_DB, c.toneLoMidsDb.toFloat())
            .putFloat(PREF_TONE_HI_MIDS_DB, c.toneHiMidsDb.toFloat())
            .putFloat(PREF_TONE_HIGHS_DB, c.toneHighsDb.toFloat())
            .apply()
    }

    fun applyToEngine(engine: AudioEngine, state: TasrDspState) {
        val c = state.clamped()
        // Send parameters first so enabling + prepare() starts from the exact requested targets.
        engine.nativeSetTasrParams(
            c.amount,
            c.gmaxDb,
            c.attackMs,
            c.releaseMs,
            c.toneLowsDb,
            c.toneLoMidsDb,
            c.toneHiMidsDb,
            c.toneHighsDb
        )
        engine.nativeSetTasrEnabled(c.enabled)
    }
}
