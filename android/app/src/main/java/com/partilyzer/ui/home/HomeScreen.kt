package com.partilyzer.ui.home

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Settings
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
fun HomeScreen(
    viewModel: HomeViewModel,
    onNavigateDetail: (String) -> Unit,
    onNavigateSettings: () -> Unit,
) {
    val devices by viewModel.devices.collectAsStateWithLifecycle()

    Scaffold(
        containerColor = Background,
        topBar = {
            TopAppBar(
                title = { Text("Partilyzer", color = OnSurface, fontWeight = FontWeight.Bold) },
                colors = TopAppBarDefaults.topAppBarColors(containerColor = Surface),
                actions = {
                    IconButton(onClick = onNavigateSettings) {
                        Icon(Icons.Default.Settings, contentDescription = "Settings", tint = OnSurface)
                    }
                },
            )
        },
    ) { padding ->
        if (devices.isEmpty()) {
            Box(
                Modifier
                    .fillMaxSize()
                    .padding(padding),
                contentAlignment = Alignment.Center,
            ) {
                Text("Connecting to broker…", color = OnSurfaceMuted)
            }
        } else {
            LazyColumn(
                contentPadding = PaddingValues(
                    start = 16.dp, end = 16.dp,
                    top = padding.calculateTopPadding() + 8.dp, bottom = 16.dp,
                ),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                val sorted = devices.values.sortedBy { it.location.ifEmpty { it.uuid } }
                items(sorted, key = { it.uuid }) { device ->
                    DeviceCard(device = device, onClick = { onNavigateDetail(device.uuid) })
                }
            }
        }
    }
}

@Composable
private fun DeviceCard(device: Device, onClick: () -> Unit) {
    val r = device.lastReading

    Card(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick),
        shape = RoundedCornerShape(12.dp),
        colors = CardDefaults.cardColors(containerColor = Surface),
        elevation = CardDefaults.cardElevation(2.dp),
    ) {
        Column(Modifier.padding(16.dp)) {
            // Header row: status dot + location + AQI badge
            Row(verticalAlignment = Alignment.CenterVertically) {
                Surface(
                    shape = RoundedCornerShape(50),
                    color = if (device.online) ColorOnline else ColorOffline,
                    modifier = Modifier.size(10.dp),
                ) {}
                Spacer(Modifier.width(8.dp))
                Text(
                    text = device.location.ifEmpty { device.uuid },
                    color = OnSurface,
                    fontWeight = FontWeight.SemiBold,
                    fontSize = 16.sp,
                )
                if (r != null && r.aqiEns > 0) {
                    Spacer(Modifier.width(10.dp))
                    Text(
                        text = "AQI ${r.aqiEns}",
                        color = aqiColor(r.aqiEns),
                        fontWeight = FontWeight.SemiBold,
                        fontSize = 12.sp,
                    )
                }
            }

            if (r != null) {
                Spacer(Modifier.height(10.dp))
                SummaryRow(r)
                if (r.pm25 >= 0) {
                    Spacer(Modifier.height(6.dp))
                    ParticlesRow(r)
                }
            } else {
                Spacer(Modifier.height(6.dp))
                Text("No readings yet", color = OnSurfaceMuted, fontSize = 13.sp)
            }
        }
    }
}

@Composable
private fun SummaryRow(r: SensorReading) {
    Row(
        horizontalArrangement = Arrangement.spacedBy(20.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text("ENV", color = OnSurfaceMuted, fontSize = 10.sp)
        // CO2
        MetricChip(label = "CO₂", value = if (r.co2Scd > 0) "${r.co2Scd}" else "—", unit = "ppm")

        // Temp
        MetricChip(label = "T", value = r.temp.orDash(), unit = "°C")

        // RH
        MetricChip(label = "RH", value = r.rh.orDash(), unit = "%")
    }
}

@Composable
private fun MetricChip(label: String, value: String, unit: String) {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        Text(label, color = OnSurfaceMuted, fontSize = 10.sp)
        Text("$value $unit", color = OnSurface, fontSize = 13.sp, fontWeight = FontWeight.Medium)
    }
}

@Composable
private fun ParticlesRow(r: SensorReading) {
    Row(
        horizontalArrangement = Arrangement.spacedBy(16.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text("PM", color = OnSurfaceMuted, fontSize = 10.sp)
        MetricChip(label = "1.0", value = r.pm1.orDash(),  unit = "µg/m³")
        MetricChip(label = "2.5", value = r.pm25.orDash(), unit = "µg/m³")
        MetricChip(label = "10",  value = r.pm10.orDash(), unit = "µg/m³")
        if (r.aqiPms >= 0) {
            MetricChip(label = "AQI", value = r.aqiPms.orDash(), unit = "")
        }
    }
}
