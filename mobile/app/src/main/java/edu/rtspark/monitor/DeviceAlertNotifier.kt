package edu.rtspark.monitor

import android.Manifest
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import edu.rtspark.monitor.data.DeviceStatus

private const val CHANNEL_ID = "device_status"
private const val NOTIFICATION_ID = 4101
private const val PREFS_NAME = "device_alert_state"

/** Returns the alert that should be active for fresh backend data. */
internal fun activeDeviceAlertKey(freshness: String, faultMask: Long?): String? = when {
    freshness.equals("offline", ignoreCase = true) -> "offline"
    freshness.equals("online", ignoreCase = true) && (faultMask ?: 0L) != 0L -> "sensor-fault:${faultMask}"
    else -> null
}

internal class DeviceAlertNotifier(private val context: Context) {
    private val preferences = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
    private val notificationManager = context.getSystemService(NotificationManager::class.java)

    fun update(deviceId: String, status: DeviceStatus) {
        val preferenceKey = "active:$deviceId"
        val newAlertKey = activeDeviceAlertKey(status.freshness, status.faultMask)
        val oldAlertKey = preferences.getString(preferenceKey, null)
        if (newAlertKey == oldAlertKey) return

        if (newAlertKey == null) {
            preferences.edit().remove(preferenceKey).apply()
            notificationManager.cancel(NOTIFICATION_ID)
            return
        }

        if (Build.VERSION.SDK_INT >= 33 &&
            context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) return

        createChannel()
        val title: String
        val body: String
        if (newAlertKey == "offline") {
            title = "RT-Spark device offline"
            body = "$deviceId has been reported offline by the backend. Check the board and network."
        } else {
            title = "RT-Spark sensor fault"
            body = "$deviceId reports fault mask ${status.faultMask ?: 0L}. Check the sensor status in the app."
        }

        val notification = Notification.Builder(context, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.ic_dialog_alert)
            .setContentTitle(title)
            .setContentText(body)
            .setStyle(Notification.BigTextStyle().bigText(body))
            .setCategory(Notification.CATEGORY_STATUS)
            .setAutoCancel(true)
            .build()
        notificationManager.notify(NOTIFICATION_ID, notification)
        preferences.edit().putString(preferenceKey, newAlertKey).apply()
    }

    private fun createChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            notificationManager.createNotificationChannel(
                NotificationChannel(CHANNEL_ID, "Device status", NotificationManager.IMPORTANCE_DEFAULT)
            )
        }
    }
}
