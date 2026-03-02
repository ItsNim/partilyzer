package com.partilyzer.data.model

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

/** All fields use sentinel values when unavailable: -1 for ints, -999.0 for doubles. */
@Serializable
data class SensorReading(
    // ENS160
    @SerialName("aqi_ens") val aqiEns: Int    = -1,
    val tvoc: Int                              = -1,
    val eco2: Int                              = -1,
    // SCD40
    @SerialName("co2_scd") val co2Scd: Int    = -1,
    // Temperature / humidity
    val temp: Double                           = -999.0,
    val rh: Double                             = -999.0,
    @SerialName("temp_src") val tempSrc: String = "---",
    // PMS5003
    val pm1: Int                               = -1,
    val pm25: Int                              = -1,
    val pm10: Int                              = -1,
    @SerialName("aqi_pms") val aqiPms: Int    = -1,
    val hcho: Int                              = -1,
    // Particle counts
    @SerialName("cnt_03um") val cnt03um: Int   = -1,
    @SerialName("cnt_05um") val cnt05um: Int   = -1,
    @SerialName("cnt_10um") val cnt10um: Int   = -1,
    @SerialName("cnt_25um") val cnt25um: Int   = -1,
    @SerialName("cnt_50um") val cnt50um: Int   = -1,
    @SerialName("cnt_100um") val cnt100um: Int = -1,
)

fun Int.orDash()    = if (this < 0) "—" else this.toString()
fun Double.orDash() = if (this < -900) "—" else "%.2f".format(this)
