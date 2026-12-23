package edu.rtspark.monitor.data

import android.content.Context
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URLEncoder
import java.net.URL
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

class BackendRepository(context: Context) {
    private val prefs = context.applicationContext.getSharedPreferences("backend", Context.MODE_PRIVATE)

    fun settings() = BackendSettings(prefs.getString("host", "") ?: "",
        prefs.getInt("port", 8000), prefs.getString("device", "rtspark-01") ?: "rtspark-01")

    fun saveSettings(settings: BackendSettings) {
        prefs.edit().putString("host", settings.host.trim()).putInt("port", settings.port)
            .putString("device", settings.deviceId.trim()).apply()
    }

    suspend fun load(settings: BackendSettings): DashboardData = withContext(Dispatchers.IO) {
        require(settings.host.matches(Regex("^[A-Za-z0-9.-]+$")) && settings.port in 1..65535) {
            "Enter a backend IP or host name and a port from 1 to 65535."
        }
        val id = URLEncoder.encode(settings.deviceId, Charsets.UTF_8.name())
        val status = getJson("${settings.baseUrl}/status?device_id=$id")
        val events = getJson("${settings.baseUrl}/events?limit=20&offset=0")
        val cry = getJson("${settings.baseUrl}/development/cry-results/latest?device_id=$id")
        DashboardData(parseStatus(status), parseEvents(events), parseDevelopmentCryResult(cry))
    }

    private fun getJson(url: String): JSONObject {
        val connection = (URL(url).openConnection() as HttpURLConnection).apply {
            requestMethod = "GET"; connectTimeout = 4000; readTimeout = 4000
            setRequestProperty("Accept", "application/json")
        }
        try {
            val code = connection.responseCode
            val stream = if (code in 200..299) connection.inputStream else connection.errorStream
            val body = stream?.bufferedReader()?.use { it.readText() }.orEmpty()
            if (code !in 200..299) throw BackendException("Backend returned HTTP $code" + body.take(160).let { if (it.isBlank()) "" else ": $it" })
            return JSONObject(body)
        } finally { connection.disconnect() }
    }

    private fun parseStatus(root: JSONObject): DeviceStatus {
        val wrapper = root.optJSONObject("telemetry")
        val payload = wrapper?.optJSONObject("payload")
        return DeviceStatus(
            deviceId = root.optString("device_id").takeUnless { it == "null" || it.isBlank() },
            freshness = normalizedFreshness(root.optString("freshness_state", "unknown")),
            receivedAt = wrapper?.optString("received_at_utc")?.takeUnless { it == "null" },
            temperatureX100 = payload?.nullableInt("temperature_x100"),
            humidityX100 = payload?.nullableInt("humidity_x100"),
            luxX100 = payload?.nullableLong("lux_x100"),
            proximityRaw = payload?.nullableInt("proximity_raw"),
            tiltCdeg = payload?.nullableInt("tilt_cdeg"),
            moving = payload?.nullableBoolean("moving"),
            environmentStatus = payload?.nullableInt("environment_status"),
            lightStatus = payload?.nullableInt("light_status"),
            motionStatus = payload?.nullableInt("motion_status"),
            bootId = payload?.optString("boot_id")?.takeUnless { it == "null" },
            uptimeMs = payload?.nullableLong("uptime_ms"),
            faultMask = payload?.nullableLong("fault_mask"),
        )
    }

    private fun parseEvents(root: JSONObject): List<DeviceEvent> {
        val events = root.optJSONArray("events") ?: return emptyList()
        return (0 until events.length()).mapNotNull { index ->
            val item = events.optJSONObject(index) ?: return@mapNotNull null
            DeviceEvent(item.optLong("id"), item.optInt("type"), null, item.optInt("value"),
                item.optString("received_at_utc").takeUnless { it == "null" },
                item.optString("acknowledged_at_utc").takeUnless { it == "null" })
        }.asReversed()
    }

    private fun parseDevelopmentCryResult(root: JSONObject): DevelopmentCryResult? {
        val result = root.optJSONObject("result") ?: return null
        return DevelopmentCryResult(
            deviceId = result.optString("device_id"),
            modelVersion = result.optString("model_version"),
            audioSha256 = result.optString("audio_sha256"),
            score = result.optDouble("score"),
            threshold = result.optDouble("threshold"),
            prediction = result.optString("prediction"),
            cryEventConfirmed = result.optBoolean("cry_event_confirmed"),
            receivedAt = result.optString("received_at_utc").takeUnless { it == "null" },
        )
    }

    private fun JSONObject.nullableInt(key: String) = if (isNull(key) || !has(key)) null else optInt(key)
    private fun JSONObject.nullableLong(key: String) = if (isNull(key) || !has(key)) null else optLong(key)
    private fun JSONObject.nullableBoolean(key: String) = if (isNull(key) || !has(key)) null else optBoolean(key)
}

class BackendException(message: String) : Exception(message)
