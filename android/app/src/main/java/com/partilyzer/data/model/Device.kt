package com.partilyzer.data.model

data class Device(
    val uuid: String,
    val location: String         = "",
    val firmwareVersion: String  = "",
    val capabilities: Capabilities = Capabilities(),
    val online: Boolean          = false,
    /** System.currentTimeMillis() of last hello or heartbeat received. */
    val lastHeartbeatMs: Long    = 0L,
    /** System.currentTimeMillis() of last sensor reading received. */
    val lastReadingMs: Long      = 0L,
    val lastReading: SensorReading? = null,
)
