package edu.rtspark.monitor.data

import org.junit.Assert.assertEquals
import org.junit.Test

class FreshnessTest {
    @Test fun recognizesBackendStatesAndDefaultsSafely() {
        assertEquals("online", normalizedFreshness("online"))
        assertEquals("stale", normalizedFreshness("STALE"))
        assertEquals("offline", normalizedFreshness("offline"))
        assertEquals("unknown", normalizedFreshness("invalid"))
        assertEquals("unknown", normalizedFreshness(""))
    }
}
