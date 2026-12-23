package edu.rtspark.monitor.data

data class DeviceStatus(
    val deviceId: String?, val freshness: String, val receivedAt: String?,
    val temperatureX100: Int?, val humidityX100: Int?, val luxX100: Long?,
    val proximityRaw: Int?, val tiltCdeg: Int?, val moving: Boolean?,
    val environmentStatus: Int?, val lightStatus: Int?, val motionStatus: Int?,
    val bootId: String?, val uptimeMs: Long?, val faultMask: Long?,
)

data class DeviceEvent(
    val id: Long, val type: Int, val name: String?, val value: Int,
    val receivedAt: String?, val acknowledgedAt: String?,
)

data class DevelopmentCryResult(
    val deviceId: String,
    val modelVersion: String,
    val audioSha256: String,
    val score: Double,
    val threshold: Double,
    val prediction: String,
    val cryEventConfirmed: Boolean,
    val receivedAt: String?,
)

data class DashboardData(
    val status: DeviceStatus,
    val events: List<DeviceEvent>,
    val developmentCryResult: DevelopmentCryResult? = null,
)
data class BackendSettings(val host: String, val port: Int, val deviceId: String) {
    val baseUrl: String get() = "http://$host:$port"
}

fun normalizedFreshness(value: String): String = when (value.lowercase()) {
    "online", "stale", "offline" -> value.lowercase()
    else -> "unknown"
}
