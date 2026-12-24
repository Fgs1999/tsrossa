package com.yuka.musicplayer.audio.harmonics

import androidx.compose.runtime.Immutable
import org.json.JSONObject

@Immutable
data class HarmonicsDspState(
    val enabled: Boolean = false,
    val driveType: Int = DRIVE_SOLID,
    val inputGainDb: Double = 0.0,
    val drive: Double = 0.45,
    val character: Double = 0.0,
    val dynamicsEnabled: Boolean = true,
    val dynamics: Double = 0.0,
    val filterPosition: Int = FILTER_PRE,
    val lowCutHz: Double = 10.0,
    val lowCutPoles: Int = 1,
    val highCutHz: Double = 20000.0,
    val highCutPoles: Int = 1,
    val dryWet: Double = 1.0,
    val outputGainDb: Double = 0.0,
    val autoGainCompensation: Boolean = false
) {
    fun clamped(): HarmonicsDspState = copy(
        driveType = driveType.coerceIn(0, 4),
        inputGainDb = inputGainDb.coerceIn(-24.0, 24.0),
        drive = drive.coerceIn(0.0, 1.0),
        character = character.coerceIn(-1.0, 1.0),
        dynamics = dynamics.coerceIn(-1.0, 1.5),
        filterPosition = filterPosition.coerceIn(0, 1),
        lowCutHz = lowCutHz.coerceIn(10.0, 400.0),
        lowCutPoles = lowCutPoles.coerceIn(1, 3),
        highCutHz = highCutHz.coerceIn(200.0, 20000.0),
        highCutPoles = highCutPoles.coerceIn(1, 3),
        dryWet = dryWet.coerceIn(0.0, 1.0),
        outputGainDb = outputGainDb.coerceIn(-24.0, 24.0)
    )

    fun toJson(): JSONObject = JSONObject().apply {
        put("enabled", enabled)
        put("driveType", driveType)
        put("inputGainDb", inputGainDb)
        put("drive", drive)
        put("character", character)
        put("dynamicsEnabled", dynamicsEnabled)
        put("dynamics", dynamics)
        put("filterPosition", filterPosition)
        put("lowCutHz", lowCutHz)
        put("lowCutPoles", lowCutPoles)
        put("highCutHz", highCutHz)
        put("highCutPoles", highCutPoles)
        put("dryWet", dryWet)
        put("outputGainDb", outputGainDb)
        put("autoGainCompensation", autoGainCompensation)
    }

    companion object {
        const val DRIVE_SOLID = 0
        const val DRIVE_TRANSF = 1
        const val DRIVE_MASTER = 2
        const val DRIVE_TUBE = 3
        const val DRIVE_MODERN = 4

        const val FILTER_PRE = 0
        const val FILTER_POST = 1

        val DRIVE_LABELS = listOf("SOLID", "TRANSF", "MASTER", "TUBE", "MODERN")
        val DRIVE_DESCRIPTIONS = listOf(
            "Odd algebraic · solid-state clip",
            "Transformer magnetic flux · odd harmonics",
            "Harmonic morphing · clean to saturated",
            "Triode tube · rich even/odd blend",
            "Modern triode · sine fold hybrid"
        )
        val PIVOT_HZ = listOf(1000.0, 450.0, 1600.0, 700.0, 1200.0)
        val DELTA_GAIN_DB = listOf(6.0, 6.0, 3.5, 6.0, 6.5)

        fun driveLabel(driveType: Int): String =
            DRIVE_LABELS.getOrElse(driveType.coerceIn(0, 4)) { "SOLID" }

        fun driveDescription(driveType: Int): String =
            DRIVE_DESCRIPTIONS.getOrElse(driveType.coerceIn(0, 4)) { DRIVE_DESCRIPTIONS[0] }

        fun fromJson(root: JSONObject): HarmonicsDspState? {
            val obj = root.optJSONObject("harmonics") ?: root
            if (!obj.has("driveType") && !obj.has("drive") && !obj.has("dryWet")) return null
            val d = HarmonicsDspState()
            return HarmonicsDspState(
                enabled = obj.optBoolean("enabled", true),
                driveType = obj.optInt("driveType", d.driveType),
                inputGainDb = obj.optDouble("inputGainDb", d.inputGainDb),
                drive = obj.optDouble("drive", d.drive),
                character = obj.optDouble("character", d.character),
                dynamicsEnabled = obj.optBoolean("dynamicsEnabled", d.dynamicsEnabled),
                dynamics = obj.optDouble("dynamics", d.dynamics),
                filterPosition = obj.optInt("filterPosition", d.filterPosition),
                lowCutHz = obj.optDouble("lowCutHz", d.lowCutHz),
                lowCutPoles = obj.optInt("lowCutPoles", d.lowCutPoles),
                highCutHz = obj.optDouble("highCutHz", d.highCutHz),
                highCutPoles = obj.optInt("highCutPoles", d.highCutPoles),
                dryWet = obj.optDouble("dryWet", d.dryWet),
                outputGainDb = obj.optDouble("outputGainDb", d.outputGainDb),
                autoGainCompensation = obj.optBoolean("autoGainCompensation", d.autoGainCompensation)
            ).clamped()
        }
    }
}

@Immutable
data class HarmonicsPreset(
    val id: String,
    val name: String,
    val subtitle: String,
    val state: HarmonicsDspState
)

object HarmonicsPresets {
    val ALL: List<HarmonicsPreset> = listOf(
        HarmonicsPreset(
            id = "solid",
            name = "Solid State Glue",
            subtitle = "Balanced global analog sheen",
            state = HarmonicsDspState(enabled = true, driveType = HarmonicsDspState.DRIVE_SOLID, drive = 0.42, character = 0.08, dynamicsEnabled = true, dynamics = 0.15)
        ),
        HarmonicsPreset(
            id = "transf",
            name = "Iron Core",
            subtitle = "Transformer weight and odd harmonics",
            state = HarmonicsDspState(enabled = true, driveType = HarmonicsDspState.DRIVE_TRANSF, drive = 0.46, character = 0.12, dynamicsEnabled = true, dynamics = 0.1, lowCutHz = 35.0, lowCutPoles = 2)
        ),
        HarmonicsPreset(
            id = "master",
            name = "Master Bus",
            subtitle = "Gentle harmonic morphing for masters",
            state = HarmonicsDspState(enabled = true, driveType = HarmonicsDspState.DRIVE_MASTER, drive = 0.32, character = 0.0, dynamicsEnabled = true, dynamics = 0.05, outputGainDb = -0.5)
        ),
        HarmonicsPreset(
            id = "tube",
            name = "Triode Warmth",
            subtitle = "Even harmonics and soft tube top",
            state = HarmonicsDspState(enabled = true, driveType = HarmonicsDspState.DRIVE_TUBE, drive = 0.5, character = 0.18, dynamicsEnabled = true, dynamics = 0.2, highCutHz = 16000.0, highCutPoles = 2)
        ),
        HarmonicsPreset(
            id = "modern",
            name = "Modern Edge",
            subtitle = "Focused punch with transient restore",
            state = HarmonicsDspState(enabled = true, driveType = HarmonicsDspState.DRIVE_MODERN, drive = 0.55, character = 0.1, dynamicsEnabled = true, dynamics = 0.35, dryWet = 0.85)
        )
    )
}
