package com.yuka.musicplayer.ui.dialogs.hype

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.yuka.musicplayer.audio.AudioEngine
import com.yuka.musicplayer.audio.hype.HypeBandState
import com.yuka.musicplayer.audio.hype.HypeDspState
import com.yuka.musicplayer.ui.components.OtoSegmentedPillRow
import com.yuka.musicplayer.ui.theme.LocalAccentColor
import com.yuka.musicplayer.ui.theme.ModernSansFont
import com.yuka.musicplayer.ui.theme.OtoMonoFont
import com.yuka.musicplayer.ui.theme.m3OnSurface
import com.yuka.musicplayer.ui.theme.m3OnSurfaceVariant
import com.yuka.musicplayer.ui.theme.resolveOnAccentColor
import org.json.JSONArray
import org.json.JSONObject

@Composable
fun HypeTabContent(
    audioEngine: AudioEngine?,
    onExportJsonFileRequest: (String, String) -> Unit = { _, _ -> },
    onImportJsonFileRequest: () -> Unit = {}
) {
    val accent = LocalAccentColor.current
    val onAccent = resolveOnAccentColor(accent)
    val onSurface = m3OnSurface()

    var state by remember(audioEngine) {
        mutableStateOf(HypeDspState(enabled = audioEngine?.isHypeEnabled() ?: false))
    }
    var selectedBand by remember { mutableIntStateOf(0) }

    LaunchedEffect(state) {
        audioEngine?.let { ae ->
            ae.setHypeEnabled(state.enabled)
            if (state.enabled) {
                ae.setHypeGlobal(
                    state.mix, state.target, state.tone, state.autoGain,
                    state.finalClipperMode, state.fc1, state.fc2
                )
                state.bands.forEachIndexed { i, b ->
                    ae.setHypeBand(
                        i, b.compMode, b.body, b.transient, b.maxGain,
                        b.gateThreshold, b.parallelGate, b.harmMode, b.drive,
                        b.intensity, b.widthDry, b.widthWet
                    )
                }
            }
        }
    }

    Column(
        modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = "Multiband Enhancer (HYPE)",
                color = onSurface,
                fontSize = 16.sp,
                fontWeight = FontWeight.Bold,
                fontFamily = ModernSansFont
            )
            Switch(
                checked = state.enabled,
                onCheckedChange = { state = state.copy(enabled = it) },
                colors = SwitchDefaults.colors(
                    checkedThumbColor = onAccent,
                    checkedTrackColor = accent
                )
            )
        }

        if (state.enabled) {
            Text("Global", color = onSurface, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)

            LabeledSlider("Mix", state.mix, 0f..1f) { state = state.copy(mix = it) }
            LabeledSlider("Target (dB)", state.target, -60f..0f) { state = state.copy(target = it) }
            LabeledSlider("Tone", state.tone, -1f..1f) { state = state.copy(tone = it) }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Auto Gain", color = onSurface, fontSize = 12.sp, modifier = Modifier.weight(1f))
                Switch(
                    checked = state.autoGain,
                    onCheckedChange = { state = state.copy(autoGain = it) }
                )
            }
            LabeledSlider("FC1 (Hz)", state.fc1, 20f..2000f) { state = state.copy(fc1 = it) }
            LabeledSlider("FC2 (Hz)", state.fc2, 200f..20000f) { state = state.copy(fc2 = it) }
            LabeledSlider("Clipper Mode", state.finalClipperMode.toFloat(), 0f..2f) {
                state = state.copy(finalClipperMode = it.toInt())
            }

            Spacer(Modifier.height(6.dp))
            Text("Band", color = onSurface, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
            OtoSegmentedPillRow(
                options = listOf("Low", "Mid", "High"),
                selectedIndex = selectedBand,
                onSelect = { selectedBand = it }
            )

            val b = state.bands[selectedBand]
            fun updateBand(transform: (HypeBandState) -> HypeBandState) {
                val newBands = state.bands.toMutableList()
                newBands[selectedBand] = transform(newBands[selectedBand])
                state = state.copy(bands = newBands)
            }

            LabeledSlider("Comp Mode", b.compMode, 0f..4f) { v -> updateBand { it.copy(compMode = v) } }
            LabeledSlider("Body", b.body, 0f..1f) { v -> updateBand { it.copy(body = v) } }
            LabeledSlider("Transient", b.transient, 0f..1f) { v -> updateBand { it.copy(transient = v) } }
            LabeledSlider("Max Gain (dB)", b.maxGain, 0f..12f) { v -> updateBand { it.copy(maxGain = v) } }
            LabeledSlider("Gate (dB)", b.gateThreshold, -80f..0f) { v -> updateBand { it.copy(gateThreshold = v) } }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Parallel Gate", color = onSurface, fontSize = 12.sp, modifier = Modifier.weight(1f))
                Switch(
                    checked = b.parallelGate,
                    onCheckedChange = { v -> updateBand { it.copy(parallelGate = v) } }
                )
            }
            LabeledSlider("Harm Mode", b.harmMode, 0f..2f) { v -> updateBand { it.copy(harmMode = v) } }
            LabeledSlider("Drive", b.drive, 0.1f..5f) { v -> updateBand { it.copy(drive = v) } }
            LabeledSlider("Intensity", b.intensity, 0f..1f) { v -> updateBand { it.copy(intensity = v) } }
            LabeledSlider("Width Dry", b.widthDry, 0f..2f) { v -> updateBand { it.copy(widthDry = v) } }
            LabeledSlider("Width Wet", b.widthWet, 0f..2f) { v -> updateBand { it.copy(widthWet = v) } }

            Spacer(Modifier.height(8.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                androidx.compose.material3.Button(onClick = {
                    val obj = JSONObject()
                    obj.put("enabled", state.enabled)
                    obj.put("mix", state.mix)
                    obj.put("target", state.target)
                    obj.put("tone", state.tone)
                    obj.put("autoGain", state.autoGain)
                    obj.put("finalClipperMode", state.finalClipperMode)
                    obj.put("fc1", state.fc1)
                    obj.put("fc2", state.fc2)
                    val arr = JSONArray()
                    state.bands.forEach { bd ->
                        val bo = JSONObject()
                        bo.put("compMode", bd.compMode)
                        bo.put("body", bd.body)
                        bo.put("transient", bd.transient)
                        bo.put("maxGain", bd.maxGain)
                        bo.put("gateThreshold", bd.gateThreshold)
                        bo.put("parallelGate", bd.parallelGate)
                        bo.put("harmMode", bd.harmMode)
                        bo.put("drive", bd.drive)
                        bo.put("intensity", bd.intensity)
                        bo.put("widthDry", bd.widthDry)
                        bo.put("widthWet", bd.widthWet)
                        arr.put(bo)
                    }
                    obj.put("bands", arr)
                    onExportJsonFileRequest(obj.toString(2), "hype_preset.json")
                }) {
                    Text("Export JSON")
                }
                androidx.compose.material3.OutlinedButton(onClick = onImportJsonFileRequest) {
                    Text("Import JSON")
                }
            }
        }
    }
}

@Composable
private fun LabeledSlider(
    label: String,
    value: Float,
    range: ClosedFloatingPointRange<Float>,
    onValueChange: (Float) -> Unit
) {
    val onSurface = m3OnSurface()
    Column {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Text(label, color = onSurface, fontSize = 11.sp, fontFamily = OtoMonoFont)
            Text(String.format("%.2f", value), color = onSurface, fontSize = 11.sp, fontFamily = OtoMonoFont)
        }
        Slider(value = value, onValueChange = onValueChange, valueRange = range)
    }
}

@Composable
private fun LabeledSlider(
    label: String,
    value: Double,
    range: ClosedFloatingPointRange<Float>,
    onValueChange: (Double) -> Unit
) {
    LabeledSlider(label, value.toFloat(), range) { onValueChange(it.toDouble()) }
}

@Composable
private fun LabeledSlider(
    label: String,
    value: Int,
    range: ClosedFloatingPointRange<Float>,
    onValueChange: (Int) -> Unit
) {
    LabeledSlider(label, value.toFloat(), range) { onValueChange(kotlin.math.round(it).toInt()) }
}
```<|end|><|start|><|start|>assistant<|channel|>analysis<|message|>Wait I used LabeledSlider with Double value passing Float range; okay. But in Comp Mode slider, I wrote weird conversion. Let me clean: use LabeledSlider("Comp Mode", b.compMode, 0f..4f) { updateBand { it.copy(compMode = kotlin.math.round(it).toInt()) } } but LabeledSlider with Int value exists. However value is Int, onValueChange Int. Good. But I called `LabeledSlider("Comp Mode", b.compMode.toFloat(), 0f..4f) { updateBand { it.copy(compMode = it.toInt().let { _ -> kotlin.math.round(it).toInt() }) } }` which is wrong (it refers to HypeBandState? Actually inside updateBand transform param named it; but outer it is Float). Need fix. Let me adjust calls:
- Comp Mode: `LabeledSlider("Comp Mode", b.compMode, 0f..4f) { v -> updateBand { it.copy(compMode = v) } }` using Int overload.
- Harm Mode: `LabeledSlider("Harm Mode", b.harmMode, 0f..2f) { v -> updateBand { it.copy(harmMode = v) } }`.
- Clipper: `LabeledSlider("Clipper Mode", state.finalClipperMode, 0f..2f) { v -> state = state.copy(finalClipperMode = v) }` (Int overload calls round). But LabeledSlider Int overload exists. Good.
- Body etc Double: use Double overload? I created LabeledSlider(label, value: Double,...). Yes. So `LabeledSlider("Body", b.body, 0f..1f) { v -> updateBand { it.copy(body = v) } }` where v is Double. Good. But my code used `LabeledSlider("Body", b.body, 0f..1f) { updateBand { it.copy(body = it.toDouble()) } }` where it is Float (slider value) not band; wrong. Need fix all. This file won't compile as written. Let me rewrite the band slider section properly. I'll use str_replace.<|end|><|start|> fileList: ["/workspace/chats/b497f30c6438299ac9646775/app/src/main/java/com/yuka/musicplayer/ui/dialogs/hype/HypeTabContent.kt"]