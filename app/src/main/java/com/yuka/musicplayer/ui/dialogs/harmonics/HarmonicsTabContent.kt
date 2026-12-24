package com.yuka.musicplayer.ui.dialogs.harmonics

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.yuka.musicplayer.audio.AudioEngine
import com.yuka.musicplayer.audio.harmonics.HarmonicsDspState
import com.yuka.musicplayer.audio.harmonics.HarmonicsPresetCodec
import com.yuka.musicplayer.ui.components.OtoSegmentedPillRow
import com.yuka.musicplayer.ui.components.OtoTonalButton
import com.yuka.musicplayer.ui.theme.LocalAccentColor
import com.yuka.musicplayer.ui.theme.ModernSansFont
import com.yuka.musicplayer.ui.theme.OtoMonoFont
import com.yuka.musicplayer.ui.theme.m3OnSurface
import com.yuka.musicplayer.ui.theme.m3OnSurfaceVariant
import com.yuka.musicplayer.ui.theme.m3SurfaceContainerHigh
import com.yuka.musicplayer.ui.theme.resolveOnAccentColor
import java.util.Locale
import kotlin.math.roundToInt

@Composable
fun HarmonicsTabContent(
    state: HarmonicsDspState,
    onStateChange: (HarmonicsDspState) -> Unit,
    audioEngine: AudioEngine?,
    onExportJsonFileRequest: (String, String) -> Unit,
    onImportJsonFileRequest: () -> Unit
) {
    val accent = LocalAccentColor.current
    val onAccent = resolveOnAccentColor(accent)
    val onSurface = m3OnSurface()
    val onSurfaceVariant = m3OnSurfaceVariant()
    val container = m3SurfaceContainerHigh()

    var meterMode by remember { mutableIntStateOf(0) } // 0 = INPUT, 1 = THD
    var filtersExpanded by remember { mutableStateOf(false) }
    var meters by remember { mutableStateOf(DoubleArray(8)) }

    LaunchedEffect(audioEngine) {
        val engine = audioEngine ?: return@LaunchedEffect
        val buf = DoubleArray(8)
        while (true) {
            engine.nativeGetHarmonicsMeters(buf)
            meters = buf.copyOf()
            kotlinx.coroutines.delay(33L)
        }
    }

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 4.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = "Analog Harmonics + DTC",
                    color = onSurface,
                    fontSize = 16.sp,
                    fontWeight = FontWeight.Bold,
                    fontFamily = ModernSansFont
                )
                Text(
                    text = "64-bit ADAA2 saturator · dynamic transient control",
                    color = onSurfaceVariant,
                    fontSize = 10.5.sp,
                    fontFamily = OtoMonoFont
                )
            }
            Switch(
                checked = state.enabled,
                onCheckedChange = { onStateChange(state.copy(enabled = it)) },
                colors = SwitchDefaults.colors(
                    checkedThumbColor = onAccent,
                    checkedTrackColor = accent
                )
            )
        }

        // ---- Dual VU meters: INPUT dBFS or THD (%) ----
        OtoSegmentedPillRow(
            options = listOf("INPUT VU", "THD (%)"),
            selectedIndex = meterMode,
            onSelect = { meterMode = it }
        )
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(12.dp))
                .background(container)
                .padding(10.dp),
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            if (meterMode == 0) {
                HorizontalVuBar(
                    label = "INPUT L",
                    fraction = dbfsToFraction(meters[0]),
                    readout = formatDbfs(meters[0]),
                    accent = accent,
                    modifier = Modifier.weight(1f)
                )
                HorizontalVuBar(
                    label = "INPUT R",
                    fraction = dbfsToFraction(meters[1]),
                    readout = formatDbfs(meters[1]),
                    accent = accent,
                    modifier = Modifier.weight(1f)
                )
            } else {
                HorizontalVuBar(
                    label = "THD L",
                    fraction = (meters[4] / 50.0).coerceIn(0.0, 1.0),
                    readout = String.format(Locale.US, "%.2f%%", meters[4]),
                    accent = accent,
                    modifier = Modifier.weight(1f)
                )
                HorizontalVuBar(
                    label = "THD R",
                    fraction = (meters[5] / 50.0).coerceIn(0.0, 1.0),
                    readout = String.format(Locale.US, "%.2f%%", meters[5]),
                    accent = accent,
                    modifier = Modifier.weight(1f)
                )
            }
        }
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Text(
                text = "OUT PEAK: ${formatDbfs(maxOf(meters[2], meters[3]))}",
                color = onSurfaceVariant,
                fontSize = 10.sp,
                fontFamily = OtoMonoFont
            )
            Text(
                text = if (state.dynamicsEnabled) {
                    "DTC GAIN: ${String.format(Locale.US, "%+.1f dB", meters[6])}"
                } else {
                    "DTC: OFF"
                },
                color = if (state.dynamicsEnabled) accent else onSurfaceVariant,
                fontSize = 10.sp,
                fontFamily = OtoMonoFont,
                fontWeight = FontWeight.SemiBold
            )
        }

        // ---- 5 circuit buttons ----
        Text(
            text = "CIRCUIT",
            color = onSurfaceVariant,
            fontSize = 10.sp,
            fontFamily = OtoMonoFont,
            fontWeight = FontWeight.Bold,
            letterSpacing = 1.sp
        )
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            HarmonicsDspState.DRIVE_LABELS.forEachIndexed { index, label ->
                val selected = state.driveType == index
                Box(
                    modifier = Modifier
                        .clip(RoundedCornerShape(50))
                        .background(if (selected) accent else container)
                        .border(
                            1.dp,
                            if (selected) accent else onSurface.copy(alpha = 0.14f),
                            RoundedCornerShape(50)
                        )
                        .clickable { onStateChange(state.copy(driveType = index)) }
                        .padding(horizontal = 14.dp, vertical = 9.dp),
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        text = label,
                        color = if (selected) onAccent else onSurface,
                        fontSize = 11.5.sp,
                        fontFamily = OtoMonoFont,
                        fontWeight = FontWeight.Bold
                    )
                }
            }
        }
        Text(
            text = HarmonicsDspState.driveDescription(state.driveType),
            color = onSurfaceVariant,
            fontSize = 10.5.sp,
            fontFamily = ModernSansFont
        )

        // ---- Main relative-drag controls ----
        RelativeSliderRow(
            label = "INPUT GAIN",
            valueText = String.format(Locale.US, "%+.1f dB", state.inputGainDb),
            value = state.inputGainDb.toFloat(),
            range = -24f..24f,
            accent = accent,
            onChange = { onStateChange(state.copy(inputGainDb = it.toDouble())) }
        )
        RelativeSliderRow(
            label = "DRIVE",
            valueText = String.format(Locale.US, "%.0f%%", state.drive * 100.0),
            value = state.drive.toFloat(),
            range = 0f..1f,
            accent = accent,
            onChange = { onStateChange(state.copy(drive = it.toDouble())) }
        )
        RelativeSliderRow(
            label = "CHARACTER",
            valueText = String.format(Locale.US, "%+.0f%%", state.character * 100.0),
            value = state.character.toFloat(),
            range = -1f..1f,
            accent = accent,
            onChange = { onStateChange(state.copy(character = it.toDouble())) }
        )

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = "DYNAMICS (DTC)",
                color = onSurface,
                fontSize = 11.sp,
                fontFamily = OtoMonoFont,
                fontWeight = FontWeight.SemiBold
            )
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(
                    text = if (state.dynamicsEnabled) "ON" else "OFF",
                    color = if (state.dynamicsEnabled) accent else onSurfaceVariant,
                    fontSize = 10.5.sp,
                    fontFamily = OtoMonoFont,
                    fontWeight = FontWeight.Bold
                )
                Switch(
                    checked = state.dynamicsEnabled,
                    onCheckedChange = { onStateChange(state.copy(dynamicsEnabled = it)) },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor = onAccent,
                        checkedTrackColor = accent
                    )
                )
            }
        }
        RelativeSliderRow(
            label = "",
            valueText = String.format(Locale.US, "%+.0f%%", state.dynamics * 100.0),
            value = state.dynamics.toFloat(),
            range = -1f..1.5f,
            accent = accent,
            onChange = { onStateChange(state.copy(dynamics = it.toDouble())) }
        )

        RelativeSliderRow(
            label = "DRY / WET",
            valueText = String.format(Locale.US, "%.0f%%", state.dryWet * 100.0),
            value = state.dryWet.toFloat(),
            range = 0f..1f,
            accent = accent,
            onChange = { onStateChange(state.copy(dryWet = it.toDouble())) }
        )
        RelativeSliderRow(
            label = "OUTPUT GAIN",
            valueText = String.format(Locale.US, "%+.1f dB", state.outputGainDb),
            value = state.outputGainDb.toFloat(),
            range = -24f..24f,
            accent = accent,
            onChange = { onStateChange(state.copy(outputGainDb = it.toDouble())) }
        )

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = "SAFE AUTO-GAIN",
                    color = onSurface,
                    fontSize = 11.sp,
                    fontFamily = OtoMonoFont,
                    fontWeight = FontWeight.SemiBold
                )
                Text(
                    text = "Slow 400 ms RMS matching vs dry · ±12 dB (IEM safe)",
                    color = onSurfaceVariant,
                    fontSize = 10.sp,
                    fontFamily = ModernSansFont
                )
            }
            Switch(
                checked = state.autoGainCompensation,
                onCheckedChange = { onStateChange(state.copy(autoGainCompensation = it)) },
                colors = SwitchDefaults.colors(
                    checkedThumbColor = onAccent,
                    checkedTrackColor = accent
                )
            )
        }

        // ---- Collapsible Pre/Post filters ----
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(12.dp))
                .background(container)
                .clickable { filtersExpanded = !filtersExpanded }
                .padding(horizontal = 12.dp, vertical = 10.dp),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = "FILTERS · ${if (state.filterPosition == HarmonicsDspState.FILTER_POST) "POST" else "PRE"}",
                color = onSurface,
                fontSize = 11.sp,
                fontFamily = OtoMonoFont,
                fontWeight = FontWeight.Bold
            )
            Text(
                text = if (filtersExpanded) "▲" else "▼",
                color = accent,
                fontSize = 12.sp
            )
        }
        if (filtersExpanded) {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                OtoSegmentedPillRow(
                    options = listOf("PRE", "POST"),
                    selectedIndex = state.filterPosition,
                    onSelect = { onStateChange(state.copy(filterPosition = it)) }
                )

                RelativeSliderRow(
                    label = "LOW CUT",
                    valueText = if (state.lowCutHz <= 10.5) "BYPASS" else String.format(Locale.US, "%.0f Hz", state.lowCutHz),
                    value = state.lowCutHz.toFloat(),
                    range = 10f..400f,
                    accent = accent,
                    onChange = { onStateChange(state.copy(lowCutHz = it.toDouble())) }
                )
                OtoSegmentedPillRow(
                    options = listOf("1-POLE", "2-POLE", "3-POLE"),
                    selectedIndex = state.lowCutPoles - 1,
                    onSelect = { onStateChange(state.copy(lowCutPoles = it + 1)) }
                )

                RelativeSliderRow(
                    label = "HIGH CUT",
                    valueText = if (state.highCutHz >= 19950.0) "BYPASS" else String.format(Locale.US, "%.1f kHz", state.highCutHz / 1000.0),
                    value = state.highCutHz.toFloat(),
                    range = 200f..20000f,
                    accent = accent,
                    onChange = { onStateChange(state.copy(highCutHz = it.toDouble())) }
                )
                OtoSegmentedPillRow(
                    options = listOf("1-POLE", "2-POLE", "3-POLE"),
                    selectedIndex = state.highCutPoles - 1,
                    onSelect = { onStateChange(state.copy(highCutPoles = it + 1)) }
                )
            }
        }

        // ---- JSON export / import ----
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            OtoTonalButton(
                text = "Export JSON",
                filled = true,
                height = 42.dp,
                onClick = {
                    onExportJsonFileRequest(
                        HarmonicsPresetCodec.buildExportJson(state),
                        "harmonics_preset.json"
                    )
                },
                modifier = Modifier.weight(1f)
            )
            OtoTonalButton(
                text = "Import JSON",
                height = 42.dp,
                onClick = onImportJsonFileRequest,
                modifier = Modifier.weight(1f)
            )
        }
    }
}

@Composable
private fun HorizontalVuBar(
    label: String,
    fraction: Double,
    readout: String,
    accent: Color,
    modifier: Modifier = Modifier
) {
    val onSurface = m3OnSurface()
    Column(modifier = modifier, verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Text(
                text = label,
                color = m3OnSurfaceVariant(),
                fontSize = 9.5.sp,
                fontFamily = OtoMonoFont,
                fontWeight = FontWeight.Bold
            )
            Text(
                text = readout,
                color = onSurface,
                fontSize = 9.5.sp,
                fontFamily = OtoMonoFont
            )
        }
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(8.dp)
                .clip(RoundedCornerShape(4.dp))
                .background(m3SurfaceContainerHigh())
        ) {
            Box(
                modifier = Modifier
                    .fillMaxWidth(fraction.coerceIn(0.0, 1.0).toFloat())
                    .height(8.dp)
                    .clip(RoundedCornerShape(4.dp))
                    .background(accent)
            )
        }
    }
}

@Composable
private fun RelativeSliderRow(
    label: String,
    valueText: String,
    value: Float,
    range: ClosedFloatingPointRange<Float>,
    accent: Color,
    onChange: (Float) -> Unit
) {
    val onSurface = m3OnSurface()
    val onSurfaceVariant = m3OnSurfaceVariant()
    val widthState = remember { mutableFloatStateOf(1f) }
    val currentValue by rememberUpdatedState(value)
    val currentOnChange by rememberUpdatedState(onChange)
    val currentSpan by rememberUpdatedState(range.endInclusive - range.start)
    val currentStart by rememberUpdatedState(range.start)
    val currentEnd by rememberUpdatedState(range.endInclusive)
    val fraction = ((value - range.start) / (range.endInclusive - range.start)).coerceIn(0f, 1f)

    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
        if (label.isNotEmpty()) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text(label, color = onSurface, fontSize = 11.sp, fontFamily = OtoMonoFont, fontWeight = FontWeight.SemiBold)
                Text(valueText, color = accent, fontSize = 11.sp, fontFamily = OtoMonoFont, fontWeight = FontWeight.Bold)
            }
        } else {
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.End) {
                Text(valueText, color = accent, fontSize = 11.sp, fontFamily = OtoMonoFont, fontWeight = FontWeight.Bold)
            }
        }
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(30.dp)
                .onSizeChanged { widthState.floatValue = it.width.toFloat().coerceAtLeast(1f) }
                .pointerInput(Unit) {
                    detectHorizontalDragGestures { change, dragAmount ->
                        change.consume()
                        val widthPx = widthState.floatValue
                        val span = currentSpan
                        if (widthPx > 1f && span > 0f) {
                            val delta = dragAmount / widthPx * span
                            val next = (currentValue + delta).coerceIn(currentStart, currentEnd)
                            currentOnChange(next)
                        }
                    }
                },
            contentAlignment = Alignment.CenterStart
        ) {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(6.dp)
                    .clip(RoundedCornerShape(3.dp))
                    .background(m3SurfaceContainerHigh())
            )
            Box(
                modifier = Modifier
                    .fillMaxWidth(fraction)
                    .height(6.dp)
                    .clip(RoundedCornerShape(3.dp))
                    .background(accent.copy(alpha = 0.55f))
            )
            Box(
                modifier = Modifier
                    .offset { IntOffset(((widthState.floatValue - 16f) * fraction).roundToInt().coerceAtLeast(0), 0) }
                    .size(width = 16.dp, height = 24.dp)
                    .clip(RoundedCornerShape(8.dp))
                    .background(accent)
            )
        }
    }
}

private fun dbfsToFraction(db: Double): Double {
    if (!db.isFinite() || db <= -60.0) return 0.0
    return ((db + 60.0) / 60.0).coerceIn(0.0, 1.0)
}

private fun formatDbfs(db: Double): String {
    if (!db.isFinite() || db <= -120.0) return "-∞ dB"
    return String.format(Locale.US, "%.1f dB", db)
}
