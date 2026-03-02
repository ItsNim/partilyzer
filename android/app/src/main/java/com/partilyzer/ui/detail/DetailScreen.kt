package com.partilyzer.ui.detail

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.partilyzer.data.model.Device
import com.partilyzer.data.model.SensorReading
import com.partilyzer.data.model.orDash
import com.partilyzer.ui.theme.*

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DetailScreen(viewModel: DetailViewModel, onBack: () -> Unit) {
    val device by viewModel.device.collectAsStateWithLifecycle()

    Scaffold(
        containerColor = Background,
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text(
                            text = device?.location?.ifEmpty { device?.uuid ?: "Device" } ?: "Device",
                            color = OnSurface,
                            fontWeight = FontWeight.SemiBold,
                        )
                        device?.firmwareVersion?.let { v ->
                            Text("firmware $v", color = OnSurfaceMuted, fontSize = 11.sp)
                        }
                    }
                },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, "Back", tint = OnSurface)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(containerColor = Surface),
            )
        },
    ) { padding ->
        val r = device?.lastReading
        if (r == null) {
            Box(
                Modifier.fillMaxSize().padding(padding),
                contentAlignment = Alignment.Center,
            ) {
                Text("Waiting for readings…", color = OnSurfaceMuted)
            }
        } else {
            Column(
                Modifier
                    .fillMaxSize()
                    .padding(padding)
                    .verticalScroll(rememberScrollState())
                    .padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                device?.let { StatusRow(it) }
                if (device?.capabilities?.ens160 == true || r.aqiEns >= 0) Ens160Section(r)
                if (device?.capabilities?.scd40 == true || r.co2Scd >= 0) Scd40Section(r)
                TempSection(r)
                if (device?.capabilities?.pms5003 == true || r.pm25 >= 0) Pms5003Section(r)
            }
        }
    }
}

@Composable
private fun StatusRow(device: Device) {
    Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
        Surface(
            shape = RoundedCornerShape(50),
            color = if (device.online) ColorOnline else ColorOffline,
            modifier = Modifier.size(10.dp),
        ) {}
        Spacer(Modifier.width(8.dp))
        Text(
            if (device.online) "Online" else "Offline",
            color = if (device.online) ColorOnline else ColorOffline,
            fontSize = 13.sp,
        )
    }
}

// ── Section helpers ───────────────────────────────────────────────────────────

@Composable
private fun SectionCard(title: String, content: @Composable ColumnScope.() -> Unit) {
    Card(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(10.dp),
        colors = CardDefaults.cardColors(containerColor = Surface),
        elevation = CardDefaults.cardElevation(1.dp),
    ) {
        Column(Modifier.padding(14.dp)) {
            Text(title, color = OnSurfaceMuted, fontSize = 11.sp, fontWeight = FontWeight.SemiBold,
                letterSpacing = 1.sp)
            Spacer(Modifier.height(8.dp))
            content()
        }
    }
}

@Composable
private fun DataRow(label: String, value: String, valueColor: androidx.compose.ui.graphics.Color = OnSurface) {
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
        Text(label, color = OnSurfaceMuted, fontSize = 13.sp)
        Text(value, color = valueColor, fontSize = 13.sp, fontWeight = FontWeight.Medium)
    }
}

// ── Sensor sections ───────────────────────────────────────────────────────────

@Composable
private fun Ens160Section(r: SensorReading) {
    SectionCard("AIR QUALITY  ·  ENS160") {
        val aqiLabel = when (r.aqiEns) {
            1 -> "Good"; 2 -> "Fair"; 3 -> "Moderate"; 4 -> "Poor"; 5 -> "Unhealthy"; else -> "—"
        }
        DataRow("AQI", if (r.aqiEns > 0) "${r.aqiEns} · $aqiLabel" else "—",
            valueColor = aqiColor(r.aqiEns))
        DataRow("TVOC", if (r.tvoc >= 0) "${r.tvoc} ppb" else "—")
        DataRow("eCO₂", if (r.eco2 >= 0) "${r.eco2} ppm" else "—")
    }
}

@Composable
private fun Scd40Section(r: SensorReading) {
    SectionCard("CO₂  ·  SCD40") {
        DataRow("CO₂", if (r.co2Scd > 0) "${r.co2Scd} ppm" else "—")
    }
}

@Composable
private fun TempSection(r: SensorReading) {
    SectionCard("TEMPERATURE & HUMIDITY  ·  ${r.tempSrc}") {
        DataRow("Temperature", "${r.temp.orDash()} °C")
        DataRow("Humidity",    "${r.rh.orDash()} %RH")
    }
}

@Composable
private fun Pms5003Section(r: SensorReading) {
    SectionCard("PARTICULATES  ·  PMS5003") {
        DataRow("PM1.0",  "${r.pm1.orDash()} µg/m³")
        DataRow("PM2.5",  "${r.pm25.orDash()} µg/m³")
        DataRow("PM10",   "${r.pm10.orDash()} µg/m³")
        DataRow("AQI",    r.aqiPms.orDash(), valueColor = pmAqiColor(r.aqiPms))
        DataRow("HCHO",   "${r.hcho.orDash()} µg/m³")
        Spacer(Modifier.height(8.dp))
        Text("PARTICLE COUNTS", color = OnSurfaceMuted, fontSize = 11.sp,
            fontWeight = FontWeight.SemiBold, letterSpacing = 1.sp)
        Spacer(Modifier.height(6.dp))
        CountsGrid(r)
    }
}

@Composable
private fun CountsGrid(r: SensorReading) {
    val entries = listOf(
        ">0.3 µm" to r.cnt03um.orDash(),
        ">0.5 µm" to r.cnt05um.orDash(),
        ">1 µm"   to r.cnt10um.orDash(),
        ">2.5 µm" to r.cnt25um.orDash(),
        ">5 µm"   to r.cnt50um.orDash(),
        ">10 µm"  to r.cnt100um.orDash(),
    )
    // Two columns
    entries.chunked(2).forEach { pair ->
        Row(Modifier.fillMaxWidth()) {
            pair.forEach { (label, value) ->
                Column(Modifier.weight(1f)) {
                    Text(label, color = OnSurfaceMuted, fontSize = 11.sp)
                    Text(value, color = OnSurface, fontSize = 13.sp, fontWeight = FontWeight.Medium)
                }
            }
            if (pair.size == 1) Spacer(Modifier.weight(1f))
        }
        Spacer(Modifier.height(4.dp))
    }
}
