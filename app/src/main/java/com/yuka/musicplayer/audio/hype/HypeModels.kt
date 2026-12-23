package com.yuka.musicplayer.audio.hype

import org.json.JSONObject

data class HypeBandState(
    val compMode: Int = 1,
    val body: Double = 0.5,
    val transient: Double = 0.5,
    val maxGain: Double = 6.0,
    val gateThreshold: Double = -40.0,
    val parallelGate: Boolean = false,
    val harmMode: Int = 0,
    val drive: Double = 1.0,
    val intensity: Double = 0.5,
    val widthDry: Double = 1.0,
    val widthWet: Double = 1.0
) {
    fun clamped(): HypeBandState = copy(
        compMode = compMode.coerceIn(0, 4),
        body = body.coerceIn(0.0, 1.0),
        transient = transient.coerceIn(0.0, 1.0),
        maxGain = maxGain.coerceIn(0.0, 12.0),
        gateThreshold = gateThreshold.coerceIn(-80.0, 0.0),
        harmMode = harmMode.coerceIn(0, 2),
        drive = drive.coerceIn(0.1, 5.0),
        intensity = intensity.coerceIn(0.0, 1.0),
        widthDry = widthDry.coerceIn(0.0, 2.0),
        widthWet = widthWet.coerceIn(0.0, 2.0)
    )
}

data class HypeDspState(
    val enabled: Boolean = false,
    val mix: Double = 0.5,
    val target: Double = -24.0,
    val tone: Double = 0.0,
    val autoGain: Boolean = true,
    val finalClipperMode: Int = 1,
    val fc1: Double = 200.0,
    val fc2: Double = 2000.0,
    val bands: List<HypeBandState> = List(3) { HypeBandState() }
) {
    fun clamped(): HypeDspState {
        val fixed = bands.take(3).toMutableList()
        while (fixed.size < 3) fixed += HypeBandState()
        var out = copy(
            mix = mix.coerceIn(0.0, 1.0),
            target = target.coerceIn(-60.0, 0.0),
            tone = tone.coerceIn(-1.0, 1.0),
            finalClipperMode = finalClipperMode.coerceIn(0, 2),
            fc1 = fc1.coerceIn(20.0, 2000.0),
            fc2 = fc2.coerceIn(200.0, 20000.0),
            bands = fixed.map { it.clamped() }
        )
        if (out.fc2 <= out.fc1) out = out.copy(fc2 = (out.fc1 + 50.0).coerceAtMost(20000.0))
        return out
    }

    companion object {
        fun fromJson(root: JSONObject): HypeDspState? {
            val obj = root.optJSONObject("hype") ?: root
            if (!obj.has("mix") && !obj.has("fc1") && !obj.has("bands")) return null
            val d = HypeDspState()
            val arr = obj.optJSONArray("bands")
            val bands = (0 until 3).map { i ->
                val bo = arr?.optJSONObject(i) ?: return@map d.bands[i]
                HypeBandState(
                    compMode = bo.optInt("compMode", d.bands[i].compMode),
                    body = bo.optDouble("body", d.bands[i].body),
                    transient = bo.optDouble("transient", d.bands[i].transient),
                    maxGain = bo.optDouble("maxGain", d.bands[i].maxGain),
                    gateThreshold = bo.optDouble("gateThreshold", d.bands[i].gateThreshold),
                    parallelGate = bo.optBoolean("parallelGate", d.bands[i].parallelGate),
                    harmMode = bo.optInt("harmMode", d.bands[i].harmMode),
                    drive = bo.optDouble("drive", d.bands[i].drive),
                    intensity = bo.optDouble("intensity", d.bands[i].intensity),
                    widthDry = bo.optDouble("widthDry", d.bands[i].widthDry),
                    widthWet = bo.optDouble("widthWet", d.bands[i].widthWet)
                ).clamped()
            }
            return HypeDspState(
                enabled = obj.optBoolean("enabled", true),
                mix = obj.optDouble("mix", d.mix),
                target = obj.optDouble("target", d.target),
                tone = obj.optDouble("tone", d.tone),
                autoGain = obj.optBoolean("autoGain", d.autoGain),
                finalClipperMode = obj.optInt("finalClipperMode", d.finalClipperMode),
                fc1 = obj.optDouble("fc1", d.fc1),
                fc2 = obj.optDouble("fc2", d.fc2),
                bands = bands
            ).clamped()
        }
    }
}