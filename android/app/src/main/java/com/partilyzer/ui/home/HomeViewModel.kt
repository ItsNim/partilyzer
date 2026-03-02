package com.partilyzer.ui.home

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.partilyzer.data.model.Device
import com.partilyzer.data.mqtt.MqttRepository
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch

class HomeViewModel(private val repo: MqttRepository) : ViewModel() {

    val devices: StateFlow<Map<String, Device>> = repo.devices

    init {
        // Periodically mark stale devices offline
        viewModelScope.launch {
            while (true) {
                delay(10_000)
                repo.pruneOffline()
            }
        }
    }
}
