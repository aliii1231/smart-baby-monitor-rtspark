package edu.rtspark.monitor

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class DeviceAlertNotifierTest {
    @Test fun offlineStatusRequestsAnOfflineAlert() {
        assertEquals("offline", activeDeviceAlertKey("offline", 0))
    }

    @Test fun onlineNonzeroFaultMaskRequestsSensorAlert() {
        assertEquals("sensor-fault:16", activeDeviceAlertKey("online", 16))
    }

    @Test fun staleAndOnlineHealthyStatusesDoNotRequestAnAlert() {
        assertNull(activeDeviceAlertKey("stale", 16))
        assertNull(activeDeviceAlertKey("online", 0))
    }

    @Test fun unknownStatusDoesNotRequestAnAlert() {
        assertNull(activeDeviceAlertKey("unknown", 16))
    }
}
