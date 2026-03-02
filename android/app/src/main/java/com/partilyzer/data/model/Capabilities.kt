package com.partilyzer.data.model

import kotlinx.serialization.Serializable

@Serializable
data class Capabilities(
    val ens160: Boolean = false,
    val scd40: Boolean  = false,
    val aht: Boolean    = false,
    val pms5003: Boolean = false,
)
