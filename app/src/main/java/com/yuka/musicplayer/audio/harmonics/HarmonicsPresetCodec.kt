package com.yuka.musicplayer.audio.harmonics

import org.json.JSONObject
import java.util.Base64

object HarmonicsPresetCodec {
    const val SHARE_CODE_PREFIX = "TSROSSA-HARM1:"
    const val JSON_FORMAT = "harmonics"

    fun buildExportJson(state: HarmonicsDspState, prettyPrint: Boolean = true): String {
        val root = JSONObject().apply {
            put("app", "TSROSSA")
            put("format", JSON_FORMAT)
            put("formatVersion", 1)
            put("exportedAt", System.currentTimeMillis())
            put("harmonics", state.clamped().toJson())
        }
        return if (prettyPrint) root.toString(2) else root.toString()
    }

    fun exportShareCode(state: HarmonicsDspState, includeHeader: Boolean = true): String {
        val payload = JSONObject().apply {
            put("harmonics", state.clamped().toJson())
        }
        val b64 = Base64.getUrlEncoder().withoutPadding()
            .encodeToString(payload.toString().toByteArray(Charsets.UTF_8))
        val code = "$SHARE_CODE_PREFIX$b64"
        return if (includeHeader) {
            "🎛️ TSROSSA Harmonics Preset (${HarmonicsDspState.driveLabel(state.driveType)})\n$code"
        } else {
            code
        }
    }

    fun parseImportText(rawText: String): HarmonicsDspState? {
        val trimmed = rawText.trim()
        if (trimmed.isEmpty()) return null

        val codeRegex = Regex("${Regex.escape(SHARE_CODE_PREFIX)}([A-Za-z0-9+/=_-]+)")
        codeRegex.find(trimmed)?.let { match ->
            val payload = match.groupValues[1]
            try {
                val bytes = try {
                    Base64.getUrlDecoder().decode(payload)
                } catch (_: Exception) {
                    Base64.getDecoder().decode(payload)
                }
                val obj = JSONObject(String(bytes, Charsets.UTF_8))
                return HarmonicsDspState.fromJson(obj)
            } catch (_: Exception) {
                return null
            }
        }

        if (!trimmed.startsWith("{")) return null
        return try {
            val root = JSONObject(trimmed)
            val format = root.optString("format", "")
            if (format.isNotEmpty() && format != JSON_FORMAT && !root.has("harmonics")) return null
            HarmonicsDspState.fromJson(root)
        } catch (_: Exception) {
            null
        }
    }
}
