package com.partilyzer.data.mqtt

import android.util.Log
import com.hivemq.client.mqtt.datatypes.MqttQos
import com.hivemq.client.mqtt.mqtt3.Mqtt3Client
import com.hivemq.client.mqtt.mqtt3.Mqtt3AsyncClient
import com.partilyzer.data.model.Capabilities
import com.partilyzer.data.model.Device
import com.partilyzer.data.model.SensorReading
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import java.util.UUID

private val json = Json { ignoreUnknownKeys = true; isLenient = true }

// ── Private payload shapes ────────────────────────────────────────────────────

@Serializable
private data class HelloPayload(
    val uuid: String = "",
    @SerialName("firmware_version") val firmwareVersion: String = "",
    val capabilities: Capabilities = Capabilities(),
)

@Serializable
private data class ConfigPayload(
    val location: String? = null,
)

@Serializable
private data class HeartbeatPayload(
    @SerialName("uptime_ms") val uptimeMs: Long = 0L,
)

// ── Repository ────────────────────────────────────────────────────────────────

class MqttRepository {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    private val _devices = MutableStateFlow<Map<String, Device>>(emptyMap())
    val devices: StateFlow<Map<String, Device>> = _devices.asStateFlow()

    @Volatile private var client: Mqtt3AsyncClient? = null

    companion object {
        private const val TAG = "MqttRepo"
        private const val OFFLINE_THRESHOLD_MS = 90_000L
        private const val TOPIC = "esp32/#"
    }

    fun connect(host: String) {
        Log.d(TAG, "connect() → $host:1883")
        client?.disconnect()
        val newClient = Mqtt3Client.builder()
            .identifier("partilyzer-android-${UUID.randomUUID()}")
            .serverHost(host)
            .serverPort(1883)
            .buildAsync()
        client = newClient

        newClient.connectWith()
            .cleanSession(true)
            .keepAlive(60)
            .send()
            .whenComplete { _, throwable ->
                if (throwable != null) {
                    Log.e(TAG, "Connection failed: $throwable")
                    return@whenComplete
                }
                Log.d(TAG, "Connected — subscribing to $TOPIC")
                newClient.subscribeWith()
                    .topicFilter(TOPIC)
                    .qos(MqttQos.AT_LEAST_ONCE)
                    .callback { msg ->
                        val topic   = msg.topic.toString()
                        val payload = String(msg.payloadAsBytes, Charsets.UTF_8)
                        Log.v(TAG, "msg: $topic  payload=${payload.take(80)}")
                        scope.launch { route(topic, payload) }
                    }
                    .send()
                    .whenComplete { subAck, subErr ->
                        if (subErr != null) Log.e(TAG, "Subscribe failed: $subErr")
                        else Log.d(TAG, "Subscribed OK: $subAck")
                    }
            }
    }

    fun disconnect() {
        client?.disconnect()
        client = null
    }

    /** Mark devices with no heartbeat for >90 s as offline. Called periodically by ViewModel. */
    fun pruneOffline() {
        val now = System.currentTimeMillis()
        _devices.update { map ->
            map.mapValues { (_, d) ->
                if (d.online && now - d.lastHeartbeatMs > OFFLINE_THRESHOLD_MS)
                    d.copy(online = false)
                else d
            }
        }
    }

    // ── Routing ───────────────────────────────────────────────────────────────

    private fun route(topic: String, payload: String) {
        val parts = topic.split("/")
        when {
            parts.size == 4 && parts[0] == "esp32" && parts[1] == "devices" && parts[3] == "hello" ->
                handleHello(parts[2], payload)

            parts.size == 4 && parts[0] == "esp32" && parts[1] == "devices" && parts[3] == "config" ->
                handleConfig(parts[2], payload)

            parts.size == 4 && parts[0] == "esp32" && parts[1] == "devices" && parts[3] == "heartbeat" ->
                handleHeartbeat(parts[2], payload)

            parts.size == 3 && parts[0] == "esp32" && parts[1] == "env_sensor" ->
                handleReading(parts[2], payload)
        }
    }

    // ── Handlers ──────────────────────────────────────────────────────────────

    private fun handleHello(uuid: String, payload: String) {
        val hello = runCatching { json.decodeFromString<HelloPayload>(payload) }.getOrElse { Log.e(TAG, "hello parse fail", it); return }
        Log.d(TAG, "hello uuid=$uuid fw=${hello.firmwareVersion}")
        _devices.update { map ->
            val existing = map[uuid] ?: Device(uuid)
            map + (uuid to existing.copy(
                uuid            = uuid,
                firmwareVersion = hello.firmwareVersion,
                capabilities    = hello.capabilities,
                online          = true,
                lastHeartbeatMs = System.currentTimeMillis(),
            ))
        }
    }

    private fun handleConfig(uuid: String, payload: String) {
        val config = runCatching { json.decodeFromString<ConfigPayload>(payload) }.getOrNull() ?: return
        Log.d(TAG, "handleConfig uuid=$uuid location=${config.location}")
        val location = config.location ?: return
        _devices.update { map ->
            val existing = map[uuid] ?: Device(uuid)
            map + (uuid to existing.copy(location = location))
        }
    }

    private fun handleHeartbeat(uuid: String, payload: String) {
        _devices.update { map ->
            val existing = map[uuid] ?: Device(uuid)
            map + (uuid to existing.copy(
                online          = true,
                lastHeartbeatMs = System.currentTimeMillis(),
            ))
        }
    }

    private fun handleReading(location: String, payload: String) {
        val reading = runCatching { json.decodeFromString<SensorReading>(payload) }.getOrElse { Log.e(TAG, "reading parse fail loc=$location", it); return }
        Log.d(TAG, "reading loc=$location pm25=${reading.pm25} co2=${reading.co2Scd}")
        val now = System.currentTimeMillis()
        // Update the device whose current location matches, or create a placeholder keyed by location
        _devices.update { map ->
            val uuid = map.entries.firstOrNull { it.value.location == location }?.key ?: location
            val existing = map[uuid] ?: Device(uuid, location = location)
            map + (uuid to existing.copy(
                online          = true,
                lastHeartbeatMs = now,
                lastReadingMs   = now,
                lastReading     = reading,
            ))
        }
    }
}
