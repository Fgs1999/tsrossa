package com.yuka.musicplayer.ui.dialogs.signalpath

import androidx.compose.foundation.layout.size
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.yuka.musicplayer.audio.peq.PeqConfiguration
import com.yuka.musicplayer.audio.peq.UserPeqPreset
import com.yuka.musicplayer.audio.compressor.CompressorConfig
import com.yuka.musicplayer.audio.harmonics.HarmonicsDspState
import com.yuka.musicplayer.ui.components.glyphs.GlyphDitherSparkle
import com.yuka.musicplayer.ui.components.glyphs.GlyphDynamicsWave
import com.yuka.musicplayer.ui.components.glyphs.GlyphEqualizer
import com.yuka.musicplayer.ui.components.glyphs.GlyphSealCheck
import com.yuka.musicplayer.ui.components.resolveSignalPathAccentColor
import com.yuka.musicplayer.ui.diagnostics.DacTelemetryState
import com.yuka.musicplayer.ui.diagnostics.LiveSignalPathSnapshot
import com.yuka.musicplayer.ui.diagnostics.SignalPathStatus
import com.yuka.musicplayer.ui.diagnostics.formatDbReadout
import com.yuka.musicplayer.ui.theme.AudiophileAmber
import com.yuka.musicplayer.ui.theme.AudiophileCyan
import com.yuka.musicplayer.ui.theme.LocalIsDarkTheme
import com.yuka.musicplayer.ui.theme.OtoMonoFont
import com.yuka.musicplayer.ui.theme.m3OnSurface
import com.yuka.musicplayer.ui.theme.m3OnSurfaceVariant
import java.util.Locale
import kotlin.math.abs

@Composable
internal fun SignalPathProcessingSection(
    telemetry: DacTelemetryState,
    fallbackHwActive: Boolean,
    peqConfig: PeqConfiguration,
    userPeqPresets: List<UserPeqPreset>,
    compressorConfig: CompressorConfig,
    harmonicsConfig: HarmonicsDspState = HarmonicsDspState(),
    hypeEnabled: Boolean = false,
    snapshotProvider: () -> LiveSignalPathSnapshot,
    hasLiveSnapshotProvider: () -> Boolean
) {
    val snap = snapshotProvider()
    val hasLive = hasLiveSnapshotProvider()
    val hwActive = if (hasLive) snap.hwVolumeActive else fallbackHwActive
    val bitPerfect = if (hasLive) snap.bitPerfectDirectPass else telemetry.isBitPerfectDirectPass

    val green = resolveSignalPathAccentColor(SignalPathStatus.BIT_PERFECT)
    val amber = resolveSignalPathAccentColor(SignalPathStatus.HYBRID_UAC_TRIM)
    val cyan = resolveSignalPathAccentColor(SignalPathStatus.UNIVERSAL_DSP)

    when {
        bitPerfect -> {
            SignalPathNodeCard(
                title = "Bit-Perfect Integer Direct Pass",
                titleColor = green,
                icon = { GlyphSealCheck(color = green, modifier = Modifier.size(20.dp)) },
                connectorActive = true,
                connectorColor = green,
                isLast = false
            ) {
                Text(
                    text = "0.0 dBFS Unity • Zero Float Conversion • No Dither",
                    color = m3OnSurface(),
                    fontFamily = OtoMonoFont,
                    fontSize = 11.5.sp,
                    fontWeight = FontWeight.Medium
                )
                Text(
                    text = "SRC: 0% (Native Rate)",
                    color = green,
                    fontFamily = OtoMonoFont,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.SemiBold
                )
                if (peqConfig.enabled && !snap.peqEffective) {
                    Text(
                        text = "PEQ: Flat True-Bypass (All Bands 0.0 dB)",
                        color = m3OnSurfaceVariant(),
                        fontFamily = OtoMonoFont,
                        fontSize = 10.5.sp
                    )
                }
                if (compressorConfig.enabled && !snap.compEffective) {
                    Text(
                        text = "Dynamics: Neutral True-Bypass (1.0:1 / 0.0 dB)",
                        color = m3OnSurfaceVariant(),
                        fontFamily = OtoMonoFont,
                        fontSize = 10.5.sp
                    )
                }
                if (harmonicsConfig.enabled && !snap.harmonicsEffective) {
                    Text(
                        text = "Harmonics + DTC: True Bypass (Threshold Below Noise Floor)",
                        color = m3OnSurfaceVariant(),
                        fontFamily = OtoMonoFont,
                        fontSize = 10.5.sp
                    )
                }
            }
        }

        hwActive -> {
            SignalPathNodeCard(
                title = "Hybrid Fine-Trim (64-Bit Float)",
                titleColor = amber,
                icon = { GlyphDitherSparkle(color = amber, modifier = Modifier.size(20.dp)) },
                connectorActive = true,
                connectorColor = amber,
                isLast = false
            ) {
                Text(
                    text = "Residual Trim: ${formatDbReadout(snap.dspGainDb)} • 15 ms Linear Ramp",
                    color = m3OnSurface(),
                    fontFamily = OtoMonoFont,
                    fontSize = 11.5.sp,
                    fontWeight = FontWeight.Medium
                )
                Text(
                    text = "SplitMix64 8-Ch TPDF Dither • std::llrint",
                    color = m3OnSurfaceVariant(),
                    fontFamily = OtoMonoFont,
                    fontSize = 11.sp
                )
                Text(
                    text = "PEQ & Dynamics: Bypassed (Hardware UAC Mode)",
                    color = m3OnSurfaceVariant(),
                    fontFamily = OtoMonoFont,
                    fontSize = 10.5.sp
                )
            }
        }

        else -> {
            if (peqConfig.enabled) {
                val activeBandCount = peqConfig.bands.count { it.enabled && abs(it.gainDb) >= 0.05f }
                val presetName = resolvePeqPresetLabel(peqConfig, userPeqPresets)
                val preampMode = if (peqConfig.autoPreampEnabled) "Auto" else "Manual"

                SignalPathNodeCard(
                    title = "Parametric EQ (10-Band RBJ)",
                    titleColor = if (snap.peqEffective) cyan else m3OnSurface(),
                    icon = { GlyphEqualizer(color = if (snap.peqEffective) cyan else m3OnSurfaceVariant(), modifier = Modifier.size(20.dp)) },
                    connectorActive = true,
                    connectorColor = cyan,
                    isLast = false
                ) {
                    if (snap.peqEffective) {
                        Text(
                            text = "$activeBandCount/10 Bands Active • Preset: $presetName",
                            color = m3OnSurface(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.5.sp,
                            fontWeight = FontWeight.Medium
                        )
                        Text(
                            text = "Preamp: ${formatDbReadout(peqConfig.effectivePreampDb)} ($preampMode) • 64-bit RBJ TDF-II",
                            color = m3OnSurfaceVariant(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.sp
                        )
                    } else {
                        Text(
                            text = "Enabled — True Bypass (All Bands 0.0 dB)",
                            color = m3OnSurfaceVariant(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.5.sp
                        )
                    }
                }
            }

            if (compressorConfig.enabled) {
                val clamped = compressorConfig.clamped()
                val isDark = LocalIsDarkTheme.current
                val boostColor = if (isDark) AudiophileCyan else Color(0xFF007A8C)
                val grColor = if (isDark) AudiophileAmber else Color(0xFFB27B00)

                SignalPathNodeCard(
                    title = "Dynamics (Upward / Downward)",
                    titleColor = if (snap.compEffective) cyan else m3OnSurface(),
                    icon = { GlyphDynamicsWave(color = if (snap.compEffective) cyan else m3OnSurfaceVariant(), modifier = Modifier.size(20.dp)) },
                    connectorActive = true,
                    connectorColor = cyan,
                    isLast = false,
                    trailingAction = if (snap.compEffective) {
                        {
                            val gainDb = snap.compGainDb
                            val meterText = when {
                                gainDb <= -0.05f -> String.format(Locale.US, "%.1f dB GR", gainDb)
                                gainDb >= 0.05f -> String.format(Locale.US, "+%.1f dB Boost", gainDb)
                                else -> "0.0 dB Unity"
                            }
                            val meterColor = when {
                                gainDb <= -0.05f -> grColor
                                gainDb >= 0.05f -> boostColor
                                else -> m3OnSurfaceVariant()
                            }
                            MicroStatusChip(
                                label = meterText,
                                accentColor = meterColor,
                                highlighted = abs(gainDb) >= 0.05f
                            )
                        }
                    } else null
                ) {
                    if (snap.compEffective) {
                        val regions = buildList {
                            if (clamped.downRatio > 1.001f) {
                                add(
                                    String.format(
                                        Locale.US,
                                        "Down %.1f:1 @ %.0f dB",
                                        clamped.downRatio,
                                        clamped.downThresholdDb
                                    )
                                )
                            }
                            if (clamped.upRatio > 1.001f && clamped.maxUpwardBoostDb > 0.01f) {
                                add(
                                    String.format(
                                        Locale.US,
                                        "Up %.1f:1 @ %.0f dB (Max +%.1f dB)",
                                        clamped.upRatio,
                                        clamped.upThresholdDb,
                                        clamped.maxUpwardBoostDb
                                    )
                                )
                            }
                        }
                        if (regions.isNotEmpty()) {
                            Text(
                                text = regions.joinToString(" • "),
                                color = m3OnSurface(),
                                fontFamily = OtoMonoFont,
                                fontSize = 11.5.sp,
                                fontWeight = FontWeight.Medium
                            )
                        }
                        val detectorLabel = if (clamped.useRmsDetector) "RMS" else "Peak"
                        Text(
                            text = "$detectorLabel Detector • Makeup: ${formatDbReadout(clamped.makeupGainDb)}",
                            color = m3OnSurfaceVariant(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.sp
                        )
                    } else {
                        Text(
                            text = "Enabled — True Bypass (Neutral Ratios)",
                            color = m3OnSurfaceVariant(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.5.sp
                        )
                    }
                }
            }

            if (hypeEnabled) {
                SignalPathNodeCard(
                    title = "Multiband Enhancer (HYPE)",
                    titleColor = if (snap.hypeEffective) cyan else m3OnSurface(),
                    icon = { GlyphEqualizer(color = if (snap.hypeEffective) cyan else m3OnSurfaceVariant(), modifier = Modifier.size(20.dp)) },
                    connectorActive = true,
                    connectorColor = cyan,
                    isLast = false
                ) {
                    if (snap.hypeEffective) {
                        Text(
                            text = "HYPE Active • 3-Band Trajectory ADAA2",
                            color = m3OnSurface(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.5.sp,
                            fontWeight = FontWeight.Medium
                        )
                    } else {
                        Text(
                            text = "Enabled — True Bypass",
                            color = m3OnSurfaceVariant(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.5.sp
                        )
                    }
                }
            }

            if (harmonicsConfig.enabled) {
                val clampedH = harmonicsConfig.clamped()
                val filterMode = if (clampedH.filterPosition == HarmonicsDspState.FILTER_POST) "POST" else "PRE"
                SignalPathNodeCard(
                    title = "Analog Harmonics + DTC (64-bit ADAA2)",
                    titleColor = if (snap.harmonicsEffective) cyan else m3OnSurface(),
                    icon = { GlyphDynamicsWave(color = if (snap.harmonicsEffective) cyan else m3OnSurfaceVariant(), modifier = Modifier.size(20.dp)) },
                    connectorActive = true,
                    connectorColor = cyan,
                    isLast = false
                ) {
                    if (snap.harmonicsEffective) {
                        val dtcLine = if (clampedH.dynamicsEnabled) {
                            String.format(Locale.US, "DTC ON (%+.0f%%)", clampedH.dynamics * 100.0)
                        } else {
                            "DTC OFF"
                        }
                        Text(
                            text = "${HarmonicsDspState.driveLabel(clampedH.driveType)} • Drive ${String.format(Locale.US, "%.0f%%", clampedH.drive * 100.0)} • Character ${String.format(Locale.US, "%+.0f%%", clampedH.character * 100.0)} • $dtcLine",
                            color = m3OnSurface(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.5.sp,
                            fontWeight = FontWeight.Medium
                        )
                        Text(
                            text = String.format(Locale.US, "Dry/Wet %.0f%% • Filters %s • LC %.0f Hz/%dP • HC %.1f kHz/%dP",
                                clampedH.dryWet * 100.0, filterMode, clampedH.lowCutHz, clampedH.lowCutPoles, clampedH.highCutHz / 1000.0, clampedH.highCutPoles),
                            color = m3OnSurfaceVariant(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.sp
                        )
                    } else {
                        Text(
                            text = "Enabled — True Bypass",
                            color = m3OnSurfaceVariant(),
                            fontFamily = OtoMonoFont,
                            fontSize = 11.5.sp
                        )
                    }
                }
            }

            val limiterActive = snap.peqEffective || snap.compEffective || snap.hypeEffective || snap.harmonicsEffective
            SignalPathNodeCard(
                title = if (limiterActive) "Lookahead Limiter & TPDF Quantizer" else "64-Bit Float Gain & TPDF Quantizer",
                titleColor = cyan,
                icon = { GlyphDitherSparkle(color = cyan, modifier = Modifier.size(20.dp)) },
                connectorActive = true,
                connectorColor = cyan,
                isLast = false
            ) {
                if (limiterActive) {
                    val limiterLine = if (snap.limiterGrDb <= -0.05f) {
                        "Stereo-Linked Peak Limiter (-0.10 dBFS • ~1.45 ms) • GR: ${formatDbReadout(snap.limiterGrDb, showPositivePlus = false)}"
                    } else {
                        "Stereo-Linked Peak Limiter (-0.10 dBFS • ~1.45 ms) • Clean"
                    }
                    Text(
                        text = limiterLine,
                        color = m3OnSurface(),
                        fontFamily = OtoMonoFont,
                        fontSize = 11.5.sp,
                        fontWeight = FontWeight.Medium
                    )
                } else {
                    Text(
                        text = "64-Bit IEEE-754 Float Stage • 15 ms Linear Volume Ramp",
                        color = m3OnSurface(),
                        fontFamily = OtoMonoFont,
                        fontSize = 11.5.sp,
                        fontWeight = FontWeight.Medium
                    )
                }
                Text(
                    text = "SplitMix64 8-Ch TPDF Dither (64-Frame Silence Gate) • std::llrint",
                    color = m3OnSurfaceVariant(),
                    fontFamily = OtoMonoFont,
                    fontSize = 11.sp
                )
            }
        }
    }
}

private fun resolvePeqPresetLabel(
    peqConfig: PeqConfiguration,
    userPeqPresets: List<UserPeqPreset>
): String {
    val id = peqConfig.selectedPresetId
    if (id == "flat") return "Flat"
    if (id == "custom") return "Custom"
    return userPeqPresets.firstOrNull { it.id == id }?.name ?: id.replaceFirstChar {
        if (it.isLowerCase()) it.titlecase(Locale.US) else it.toString()
    }
}
