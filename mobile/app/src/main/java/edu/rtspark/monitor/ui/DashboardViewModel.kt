package edu.rtspark.monitor.ui

import android.app.Application
import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.viewModelScope
import edu.rtspark.monitor.data.BackendRepository
import edu.rtspark.monitor.data.BackendSettings
import edu.rtspark.monitor.data.DashboardData
import edu.rtspark.monitor.data.DevelopmentCryResult
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch

data class DashboardUiState(val settings: BackendSettings, val data: DashboardData? = null,
                            val loading: Boolean = false, val error: String? = null)

fun dashboardConnectionLabel(error: String?, freshness: String?): String =
    if (error != null) "Backend unreachable" else freshness?.uppercase() ?: "UNKNOWN"

fun retainedReadingsLabel(error: String?, hasReadings: Boolean): String? =
    if (error != null && hasReadings) "Last known values" else null

fun developmentCrySummary(result: DevelopmentCryResult?): String = if (result == null) {
    "No development inference result stored."
} else {
    "Prediction ${result.prediction} · score ${"%.4f".format(result.score)} " +
        "(threshold ${"%.4f".format(result.threshold)})"
}

class DashboardViewModel(private val repository: BackendRepository) : ViewModel() {
    private val _state = MutableStateFlow(DashboardUiState(repository.settings()))
    val state: StateFlow<DashboardUiState> = _state.asStateFlow()

    fun refresh() {
        if (_state.value.loading) return
        val settings = _state.value.settings
        _state.value = _state.value.copy(loading = true, error = null)
        viewModelScope.launch {
            try { _state.value = _state.value.copy(data = repository.load(settings), loading = false, error = null) }
            catch (error: Exception) { _state.value = _state.value.copy(loading = false, error = error.message ?: "Connection failed") }
        }
    }

    fun save(settings: BackendSettings) {
        repository.saveSettings(settings)
        _state.value = _state.value.copy(settings = settings, data = null, error = null)
    }
}

class DashboardViewModelFactory(application: Application) : ViewModelProvider.Factory {
    private val repository = BackendRepository(application)
    @Suppress("UNCHECKED_CAST")
    override fun <T : ViewModel> create(modelClass: Class<T>): T = DashboardViewModel(repository) as T
}
