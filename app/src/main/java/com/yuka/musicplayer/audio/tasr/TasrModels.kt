package com.yuka.musicplayer.audio.tasr

import androidx.compose.runtime.Immutable

@Immutable
data class TasrDspState(
    val enabled: Boolean = false,
    val amount: Double = 3.5,
    val gmaxDb: Double = 3.0,
    val attackMs: Double = 80.0,
    val releaseMs: Double = 600.0,
    val toneLowsDb: Double = 0.0,
    val toneLoMidsDb: Double = 0.0,
    val toneHiMidsDb: Double = 0.0,
    val toneHighsDb: Double = 0.0
) {
    fun clamped(): TasrDspState = copy(
        amount = amount.coerceIn(0.0, 10.0),
        gmaxDb = if (gmaxDb >= 4.5) 6.0 else 3.0,
        attackMs = attackMs.coerceIn(20.0, 300.0),
        releaseMs = releaseMs.coerceIn(100.0, 2000.0),
        toneLowsDb = toneLowsDb.coerceIn(-6.0, 6.0),
        toneLoMidsDb = toneLoMidsDb.coerceIn(-6.0, 6.0),
        toneHiMidsDb = toneHiMidsDb.coerceIn(-6.0, 6.0),
        toneHighsDb = toneHighsDb.coerceIn(-6.0, 6.0)
    )

    companion object {
        const val DEFAULT_AMOUNT = 3.5
        const val DEFAULT_GMAX_DB = 3.0
        const val DEFAULT_ATTACK_MS = 80.0
        const val DEFAULT_RELEASE_MS = 600.0
        const val LEVEL_TRIM_MAX_DB = 3.0
        const val LEVEL_TRIM_TAU_SEC = 2.0
        const val BYPASS_RAMP_SEC = 0.008
        val GMAX_OPTIONS_DB = listOf(3.0, 6.0)
    }
}
