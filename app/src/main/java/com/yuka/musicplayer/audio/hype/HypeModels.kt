package com.yuka.musicplayer.audio.hype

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
)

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
)