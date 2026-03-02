package com.partilyzer

import android.app.Application
import com.partilyzer.data.mqtt.MqttRepository
import com.partilyzer.data.prefs.AppPreferences
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch

class PartilyzerApp : Application() {

    val appPreferences: AppPreferences by lazy { AppPreferences(this) }
    val mqttRepository: MqttRepository by lazy { MqttRepository() }

    private val appScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    override fun onCreate() {
        super.onCreate()
        // Connect with the saved broker host; reconnect automatically when it changes.
        appScope.launch {
            appPreferences.brokerHost.collect { host ->
                mqttRepository.connect(host)
            }
        }
    }
}
