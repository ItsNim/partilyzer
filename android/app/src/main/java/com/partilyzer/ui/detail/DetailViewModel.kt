package com.partilyzer.ui.detail

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.partilyzer.data.model.Device
import com.partilyzer.data.mqtt.MqttRepository
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.stateIn

class DetailViewModel(repo: MqttRepository, private val uuid: String) : ViewModel() {

    val device: StateFlow<Device?> = repo.devices
        .map { it[uuid] }
        .stateIn(viewModelScope, SharingStarted.WhileSubscribed(5_000), null)
}
