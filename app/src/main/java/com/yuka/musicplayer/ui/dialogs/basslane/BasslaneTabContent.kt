package com.yuka.musicplayer.ui.dialogs.basslane

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.yuka.musicplayer.audio.AudioEngine
import com.yuka.musicplayer.audio.basslane.BasslaneDspState
import com.yuka.musicplayer.audio.basslane.BasslanePreferencesHelper
import com.yuka.musicplayer.ui.theme.LocalAccentColor
import com.yuka.musicplayer.ui.theme.ModernSansFont
import com.yuka.musicplayer.ui.theme.OtoMonoFont
import com.yuka.musicplayer.ui.theme.m3OnSurface
import com.yuka.musicplayer.ui.theme.resolveOnAccentColor
import org.json.JSONObject

@Composable
fun BasslaneTabContent(
    audioEngine: AudioEngine?,
    onExportJsonFileRequest: (String, String) -> Unit = { _, _ -> },
    onImportJsonFileRequest: () -> Unit = {}
) {
    val accent = LocalAccentColor.current
    val onAccent = resolveOnAccentColor(accent)
    val onSurface = m3OnSurface()

    var state by remember(audioEngine) {
        mutableStateOf(BasslaneDspState(enabled = audioEngine?.isBasslaneEnabled() ?: false))
    }

    val importedState by BasslanePreferencesHelper.importedState.collectAsState()
    LaunchedEffect(importedState) {
        importedState?.let { state = it }
    }

    LaunchedEffect(state) {
        audioEngine?.let { ae ->
            BasslanePreferencesHelper.applyToEngine(ae, state)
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
                text = "Basslane Pro 64",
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
            LabeledSlider("Sub Freq (Hz)", state.subFreqHz, 20f..200f) { state = state.copy(subFreqHz = it) }
            LabeledSlider("Filter Freq (Hz)", state.freqHz, 20f..20000f) { state = state.copy(freqHz = it) }
            LabeledSlider("Width", state.width, 0f..2f) { state = state.copy(width = it) }
            LabeledSlider("Harm Amount", state.harmAmount, 0f..1f) { state = state.copy(harmAmount = it) }
            LabeledSlider("Harm Level", state.harmLevel, 0f..1f) { state = state.copy(harmLevel = it) }
            LabeledSlider("Dyn Thresh (dB)", state.dynThreshDb, -60f..0f) { state = state.copy(dynThreshDb = it) }
            LabeledSlider("Dyn Amount", state.dynAmount, 0f..1f) { state = state.copy(dynAmount = it) }
            LabeledSlider("Band Gain (dB)", state.bandGainDb, -12f..12f) { state = state.copy(bandGainDb = it) }
            LabeledSlider("Input Gain (dB)", state.inputGainDb, -12f..12f) { state = state.copy(inputGainDb = it) }
            LabeledSlider("Output Gain (dB)", state.outputGainDb, -12f..12f) { state = state.copy(outputGainDb = it) }
            LabeledSlider("Limit Thresh (dB)", state.limitThresholdDb, -12f..0f) { state = state.copy(limitThresholdDb = it) }

            Spacer(Modifier.height(8.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(onClick = {
                    val obj = JSONObject()
                    obj.put("enabled", state.enabled)
                    obj.put("linearPhase", state.linearPhase)
                    obj.put("subFilterEnabled", state.subFilterEnabled)
                    obj.put("subFreqHz", state.subFreqHz)
                    obj.put("subMode", state.subMode)
                    obj.put("subSlope", state.subSlope)
                    obj.put("subBoostAmount", state.subBoostAmount)
                    obj.put("subPost", state.subPost)
                    obj.put("filterType", state.filterType)
                    obj.put("freqHz", state.freqHz)
                    obj.put("lpSlope", state.lpSlope)
                    obj.put("bpWidthMode", state.bpWidthMode)
                    obj.put("monoMode", state.monoMode)
                    obj.put("recAmount", state.recAmount)
                    obj.put("recSpeedMs", state.recSpeedMs)
                    obj.put("recDelayMs", state.recDelayMs)
                    obj.put("harmSource", state.harmSource)
                    obj.put("harmType", state.harmType)
                    obj.put("harmAmount", state.harmAmount)
                    obj.put("harmMidSide", state.harmMidSide)
                    obj.put("harmDampen", state.harmDampen)
                    obj.put("harmCompress", state.harmCompress)
                    obj.put("harmLevel", state.harmLevel)
                    obj.put("width", state.width)
                    obj.put("dynMode", state.dynMode)
                    obj.put("dynThreshDb", state.dynThreshDb)
                    obj.put("dynReleaseMs", state.dynReleaseMs)
                    obj.put("dynAmount", state.dynAmount)
                    obj.put("bandGainDb", state.bandGainDb)
                    obj.put("inputGainDb", state.inputGainDb)
                    obj.put("outputGainDb", state.outputGainDb)
                    obj.put("limiterEnabled", state.limiterEnabled)
                    obj.put("limitThresholdDb", state.limitThresholdDb)
                    obj.put("monitorMode", state.monitorMode)
                    onExportJsonFileRequest(obj.toString(2), "basslane_preset.json")
                }) {
                    Text("Export JSON")
                }
                OutlinedButton(onClick = onImportJsonFileRequest) {
                    Text("Import JSON")
                }
            }
        }
    }
}

@Composable
private fun LabeledSlider(
    label: String,
    value: Double,
    range: ClosedFloatingPointRange<Float>,
    onValueChange: (Double) -> Unit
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
        Slider(value = value.toFloat(), onValueChange = { onValueChange(it.toDouble()) }, valueRange = range)
    }
}
