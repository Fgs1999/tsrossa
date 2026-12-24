package com.yuka.musicplayer.ui.dialogs.tasr

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.yuka.musicplayer.audio.tasr.TasrDspState
import com.yuka.musicplayer.ui.components.OtoSegmentedPillRow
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
fun TasrTabContent(
    state: TasrDspState,
    onStateChange: (TasrDspState) -> Unit,
    modifier: Modifier = Modifier
) {
    val accent = LocalAccentColor.current
    val onAccent = resolveOnAccentColor(accent)
    val onSurface = m3OnSurface()
    val onSurfaceVariant = m3OnSurfaceVariant()
    val container = m3SurfaceContainerHigh()

    Column(
        modifier = modifier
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
                    text = "TASR • Adaptive Tone",
                    color = onSurface,
                    fontSize = 16.sp,
                    fontWeight = FontWeight.Bold,
                    fontFamily = ModernSansFont
                )
                Text(
                    text = "8-band TPT-SVF analyzer · slow adaptive balance · 64-bit",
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

        RelativeSliderRow(
            label = "AMOUNT",
            valueText = if (state.amount <= 0.001) {
                "BYPASS"
            } else {
                String.format(Locale.US, "%.1f / 10", state.amount)
            },
            value = state.amount.toFloat(),
            range = 0f..10f,
            accent = accent,
            onChange = { onStateChange(state.copy(amount = it.toDouble())) }
        )

        Text(
            text = "MAX CORRECTION (Gmax)",
            color = onSurfaceVariant,
            fontSize = 10.sp,
            fontFamily = OtoMonoFont,
            fontWeight = FontWeight.Bold,
            letterSpacing = 1.sp
        )
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            TasrDspState.GMAX_OPTIONS_DB.forEachIndexed { index, optionDb ->
                val selected = if (state.gmaxDb >= 4.5) index == 1 else index == 0
                Box(
                    modifier = Modifier
                        .weight(1f)
                        .clip(RoundedCornerShape(50))
                        .background(if (selected) accent else container)
                        .border(
                            1.dp,
                            if (selected) accent else onSurface.copy(alpha = 0.14f),
                            RoundedCornerShape(50)
                        )
                        .clickable { onStateChange(state.copy(gmaxDb = optionDb)) }
                        .padding(horizontal = 12.dp, vertical = 9.dp),
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        text = String.format(Locale.US, "±%.0f dB", optionDb),
                        color = if (selected) onAccent else onSurface,
                        fontSize = 11.5.sp,
                        fontFamily = OtoMonoFont,
                        fontWeight = FontWeight.Bold
                    )
                }
            }
        }

        RelativeSliderRow(
            label = "ATTACK",
            valueText = String.format(Locale.US, "%.0f ms", state.attackMs),
            value = state.attackMs.toFloat(),
            range = 20f..300f,
            accent = accent,
            onChange = { onStateChange(state.copy(attackMs = it.toDouble())) }
        )
        RelativeSliderRow(
            label = "RELEASE",
            valueText = String.format(Locale.US, "%.0f ms", state.releaseMs),
            value = state.releaseMs.toFloat(),
            range = 100f..2000f,
            accent = accent,
            onChange = { onStateChange(state.copy(releaseMs = it.toDouble())) }
        )

        Text(
            text = "TONE TARGET (inside target · symmetric per band pair)",
            color = onSurfaceVariant,
            fontSize = 10.sp,
            fontFamily = OtoMonoFont,
            fontWeight = FontWeight.Bold,
            letterSpacing = 1.sp
        )
        RelativeSliderRow(
            label = "LOWS",
            valueText = String.format(Locale.US, "%+.1f dB", state.toneLowsDb),
            value = state.toneLowsDb.toFloat(),
            range = -6f..6f,
            accent = accent,
            onChange = { onStateChange(state.copy(toneLowsDb = it.toDouble())) }
        )
        RelativeSliderRow(
            label = "LO-MIDS",
            valueText = String.format(Locale.US, "%+.1f dB", state.toneLoMidsDb),
            value = state.toneLoMidsDb.toFloat(),
            range = -6f..6f,
            accent = accent,
            onChange = { onStateChange(state.copy(toneLoMidsDb = it.toDouble())) }
        )
        RelativeSliderRow(
            label = "HI-MIDS",
            valueText = String.format(Locale.US, "%+.1f dB", state.toneHiMidsDb),
            value = state.toneHiMidsDb.toFloat(),
            range = -6f..6f,
            accent = accent,
            onChange = { onStateChange(state.copy(toneHiMidsDb = it.toDouble())) }
        )
        RelativeSliderRow(
            label = "HIGHS",
            valueText = String.format(Locale.US, "%+.1f dB", state.toneHighsDb),
            value = state.toneHighsDb.toFloat(),
            range = -6f..6f,
            accent = accent,
            onChange = { onStateChange(state.copy(toneHighsDb = it.toDouble())) }
        )

        Text(
            text = "Level trim ±3 dB · 2 s constant (0 dB with Amount 0) · 8 ms bypass ramp · 8-band TPT-SVF, no FFT",
            color = onSurfaceVariant,
            fontSize = 10.sp,
            fontFamily = ModernSansFont
        )
        if (state.enabled && state.amount <= 0.001) {
            Text(
                text = "AMOUNT 0 dB → TASR IS OMITTED SAMPLE-BY-SAMPLE (TRUE BYPASS)",
                color = accent,
                fontSize = 10.sp,
                fontFamily = OtoMonoFont,
                fontWeight = FontWeight.SemiBold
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
    val widthState = remember { mutableFloatStateOf(1f) }
    val currentValue by rememberUpdatedState(value)
    val currentOnChange by rememberUpdatedState(onChange)
    val currentSpan by rememberUpdatedState(range.endInclusive - range.start)
    val currentStart by rememberUpdatedState(range.start)
    val currentEnd by rememberUpdatedState(range.endInclusive)
    val fraction = ((value - range.start) / (range.endInclusive - range.start)).coerceIn(0f, 1f)

    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Text(label, color = onSurface, fontSize = 11.sp, fontFamily = OtoMonoFont, fontWeight = FontWeight.SemiBold)
            Text(valueText, color = accent, fontSize = 11.sp, fontFamily = OtoMonoFont, fontWeight = FontWeight.Bold)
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
