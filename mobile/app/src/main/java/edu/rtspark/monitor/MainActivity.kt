package edu.rtspark.monitor

import android.os.Bundle
import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.compose.setContent
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.repeatOnLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import edu.rtspark.monitor.data.BackendSettings
import edu.rtspark.monitor.ui.DashboardViewModel
import edu.rtspark.monitor.ui.DashboardViewModelFactory
import edu.rtspark.monitor.ui.dashboardConnectionLabel
import edu.rtspark.monitor.ui.retainedReadingsLabel
import edu.rtspark.monitor.ui.developmentCrySummary
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import kotlinx.coroutines.delay

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) { super.onCreate(savedInstanceState); setContent { MaterialTheme { MonitorApp() } } }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable private fun MonitorApp() {
    val context = LocalContext.current.applicationContext as android.app.Application
    val vm: DashboardViewModel = viewModel(factory = remember(context) { DashboardViewModelFactory(context) })
    val state by vm.state.collectAsStateWithLifecycle()
    var notificationsAllowed by remember {
        mutableStateOf(Build.VERSION.SDK_INT < 33 ||
            context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED)
    }
    val permissionLauncher = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
        notificationsAllowed = granted
    }
    LaunchedEffect(Unit) {
        if (Build.VERSION.SDK_INT >= 33 && !notificationsAllowed) {
            permissionLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
    }
    val status = state.data?.status
    val notifier = remember(context) { DeviceAlertNotifier(context) }
    LaunchedEffect(state.loading, state.error, status?.freshness, status?.faultMask, state.settings.deviceId, notificationsAllowed) {
        if (notificationsAllowed && !state.loading && state.error == null && status != null) {
            notifier.update(state.settings.deviceId, status)
        }
    }
    val lifecycleOwner = LocalLifecycleOwner.current
    var settingsOpen by remember { mutableStateOf(false) }
    LaunchedEffect(settingsOpen, lifecycleOwner) {
        lifecycleOwner.lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
            if (!settingsOpen) while (true) { vm.refresh(); delay(10_000) }
        }
    }
    Scaffold(topBar = { TopAppBar(title = { Text("RT-Spark Monitor") }, actions = {
        TextButton(onClick = { vm.refresh() }) { Text(if (state.loading) "Refreshing…" else "Refresh") }
        TextButton(onClick = { settingsOpen = !settingsOpen }) { Text(if (settingsOpen) "Done" else "Settings") }
    }) }) { padding ->
        if (settingsOpen) SettingsScreen(state.settings, { vm.save(it); settingsOpen = false; vm.refresh() }, Modifier.padding(padding))
        else DashboardScreen(state, Modifier.padding(padding))
    }
}

@Composable private fun DashboardScreen(state: edu.rtspark.monitor.ui.DashboardUiState, modifier: Modifier = Modifier) {
    val status = state.data?.status
    LazyColumn(modifier.fillMaxSize().padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        item { Text("Device: ${status?.deviceId ?: state.settings.deviceId}", style = MaterialTheme.typography.titleMedium) }
        item { Text("${dashboardConnectionLabel(state.error, status?.freshness)}  •  Last update: ${formatTime(status?.receivedAt)}") }
        state.error?.let { error -> item { Text("Connection error: $error", color = MaterialTheme.colorScheme.error) } }
        if (status == null) item { Text("No telemetry received yet.") }
        else {
            retainedReadingsLabel(state.error, hasReadings = true)?.let { label -> item { Text(label, style = MaterialTheme.typography.titleMedium) } }
            item { SensorCard("Temperature", status.temperatureX100?.let { "${it / 100.0} °C" }, status.environmentStatus) }
            item { SensorCard("Humidity", status.humidityX100?.let { "${it / 100.0} %" }, status.environmentStatus) }
            item { SensorCard("Ambient light", status.luxX100?.let { "${it / 100.0} lux" }, status.lightStatus) }
            item { SensorCard("Proximity", status.proximityRaw?.toString(), status.lightStatus) }
            item { SensorCard("Board tilt", status.tiltCdeg?.let { "${it / 100.0}°" }, status.motionStatus) }
            item { SensorCard("Board movement", status.moving?.let { if (it) "Moving" else "Still" }, status.motionStatus) }
            item { Text("Boot ${status.bootId ?: "—"}   Fault mask ${status.faultMask ?: "—"}") }
        }
        item { Text("Cry alerts: DISABLED", style = MaterialTheme.typography.titleMedium) }
        item { Text("Device notifications are checked while this dashboard is open.") }
        item { Text("Development cry inference only · ${developmentCrySummary(state.data?.developmentCryResult)}") }
        state.data?.developmentCryResult?.let { result ->
            item { Text("Model ${result.modelVersion} · saved ${formatTime(result.receivedAt)}") }
        }
        item { Text("Recent events", style = MaterialTheme.typography.titleLarge) }
        if (state.data?.events.isNullOrEmpty()) item { Text("No events stored.") }
        items(state.data?.events.orEmpty()) { event -> Text("${formatTime(event.receivedAt)}   ${eventName(event.type)}   value ${event.value}") }
    }
}

@Composable private fun SensorCard(label: String, value: String?, status: Int?) {
    ElevatedCard(Modifier.fillMaxWidth()) { Column(Modifier.padding(14.dp)) {
        Text(label, style = MaterialTheme.typography.labelLarge)
        Text(value ?: "Unavailable", style = MaterialTheme.typography.titleLarge)
        if (status != null && status != 0) Text("Sensor status $status or reading stale")
    } }
}

@Composable private fun SettingsScreen(current: BackendSettings, onSave: (BackendSettings) -> Unit, modifier: Modifier = Modifier) {
    var host by remember(current) { mutableStateOf(current.host) }
    var port by remember(current) { mutableStateOf(current.port.toString()) }
    var device by remember(current) { mutableStateOf(current.deviceId) }
    var validationError by remember { mutableStateOf<String?>(null) }
    Column(modifier.fillMaxSize().padding(18.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Text("Backend connection", style = MaterialTheme.typography.titleLarge)
        OutlinedTextField(host, { host = it }, label = { Text("Backend IP or host") }, placeholder = { Text("e.g. 192.168.1.20") }, singleLine = true)
        OutlinedTextField(port, { port = it.filter(Char::isDigit).take(5) }, label = { Text("Port") }, singleLine = true)
        OutlinedTextField(device, { device = it }, label = { Text("Device ID") }, singleLine = true)
        Button(onClick = {
            val parsedPort = port.toIntOrNull()
            validationError = when {
                !host.trim().matches(Regex("^[A-Za-z0-9.-]+$")) -> "Enter a valid backend IP or host name."
                parsedPort == null || parsedPort !in 1..65535 -> "Port must be between 1 and 65535."
                device.isBlank() -> "Enter the configured device ID."
                else -> null
            }
            if (validationError == null) onSave(BackendSettings(host.trim(), parsedPort!!, device.trim()))
        }) { Text("Save and connect") }
        validationError?.let { Text(it, color = MaterialTheme.colorScheme.error) }
        Text("Use the laptop’s private LAN address and port 8000.")
    }
}

private fun eventName(type: Int): String = when (type) {
    1 -> "AHT21 status"; 2 -> "ICM20608 status"; 3 -> "AP3216C status"
    4 -> "Audio state"; 5 -> "Audio overrun"; 6 -> "Wi-Fi state"
    else -> "Event type $type"
}

private fun formatTime(value: String?): String = try {
    if (value == null) "—" else DateTimeFormatter.ofPattern("MMM d, HH:mm:ss")
        .withZone(ZoneId.systemDefault()).format(Instant.parse(value))
} catch (_: Exception) { value ?: "—" }
