package com.partilyzer.ui.theme

import androidx.compose.ui.graphics.Color

val Background  = Color(0xFF121212)
val Surface     = Color(0xFF1E1E1E)
val SurfaceVar  = Color(0xFF2A2A2A)
val OnSurface   = Color(0xFFE0E0E0)
val OnSurfaceMuted = Color(0xFF9E9E9E)
val Primary     = Color(0xFF4FC3F7)   // light blue accent
val OnPrimary   = Color(0xFF003049)

// Online / offline
val ColorOnline  = Color(0xFF66BB6A)
val ColorOffline = Color(0xFFEF5350)

// AQI levels (ENS160: 1–5; PMS: EPA scale)
val AqiGood      = Color(0xFF66BB6A)  // 1 – Good
val AqiFair      = Color(0xFFFFEE58)  // 2 – Fair
val AqiModerate  = Color(0xFFFFA726)  // 3 – Moderate
val AqiPoor      = Color(0xFFEF5350)  // 4 – Poor / Unhealthy for Sensitive
val AqiUnhealthy = Color(0xFFAB47BC)  // 5 – Unhealthy / Very Unhealthy

fun aqiColor(aqi: Int): Color = when (aqi) {
    1    -> AqiGood
    2    -> AqiFair
    3    -> AqiModerate
    4    -> AqiPoor
    5    -> AqiUnhealthy
    else -> OnSurfaceMuted
}

/** Map EPA PM2.5 AQI (0–500) to a color band. */
fun pmAqiColor(aqi: Int): Color = when {
    aqi < 0   -> OnSurfaceMuted
    aqi <= 50  -> AqiGood
    aqi <= 100 -> AqiFair
    aqi <= 150 -> AqiModerate
    aqi <= 200 -> AqiPoor
    else       -> AqiUnhealthy
}
