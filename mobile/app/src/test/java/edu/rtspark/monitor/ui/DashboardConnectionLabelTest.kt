package edu.rtspark.monitor.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import edu.rtspark.monitor.data.DevelopmentCryResult

class DashboardConnectionLabelTest {
    @Test fun backendFailureOverridesCachedFreshness() {
        assertEquals("Backend unreachable", dashboardConnectionLabel("connection refused", "online"))
        assertEquals("Backend unreachable", dashboardConnectionLabel("timeout", "stale"))
        assertEquals("Backend unreachable", dashboardConnectionLabel("timeout", "offline"))
        assertEquals("ONLINE", dashboardConnectionLabel(null, "online"))
        assertEquals("UNKNOWN", dashboardConnectionLabel(null, null))
    }

    @Test fun cachedValuesAreLabelledUntilARequestSucceeds() {
        assertEquals("Last known values", retainedReadingsLabel("connection refused", true))
        assertNull(retainedReadingsLabel(null, true))
        assertNull(retainedReadingsLabel("connection refused", false))
    }

    @Test fun developmentCryResultIsDistinctFromDisabledProductionAlerts() {
        val result = DevelopmentCryResult("rtspark-01", "step2a-seed2026-epoch31-hash",
            "a".repeat(64), 0.31234, 0.256767, "CRY", true, "2026-12-23T00:00:00Z")
        assertEquals("Prediction CRY · score 0.3123 (threshold 0.2568)", developmentCrySummary(result))
        assertEquals("No development inference result stored.", developmentCrySummary(null))
    }
}
