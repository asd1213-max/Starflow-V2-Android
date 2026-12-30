package com.example.quotafloat.data.settings

import android.content.Context
import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.floatPreferencesKey
import androidx.datastore.preferences.core.intPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import com.example.quotafloat.data.model.AppSettings
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map

private val Context.settingsDataStore: DataStore<Preferences> by preferencesDataStore(name = "quota_settings")

class SettingsRepository(private val context: Context) {
    val settings: Flow<AppSettings> = context.settingsDataStore.data.map { prefs ->
        AppSettings(
            refreshIntervalMinutes = prefs[Keys.refreshIntervalMinutes] ?: 5,
            alertEnabled = prefs[Keys.alertEnabled] ?: true,
            alertThresholdPercent = prefs[Keys.alertThresholdPercent] ?: 15f,
            english = prefs[Keys.english] ?: true,
            palette = prefs[Keys.palette] ?: 0,
        )
    }

    suspend fun setRefreshIntervalMinutes(minutes: Int) {
        context.settingsDataStore.edit { it[Keys.refreshIntervalMinutes] = minutes.coerceIn(1, 1440) }
    }

    suspend fun setAlertEnabled(enabled: Boolean) {
        context.settingsDataStore.edit { it[Keys.alertEnabled] = enabled }
    }

    suspend fun setAlertThresholdPercent(percent: Float) {
        context.settingsDataStore.edit { it[Keys.alertThresholdPercent] = percent.coerceIn(0f, 100f) }
    }

    suspend fun setEnglish(english: Boolean) {
        context.settingsDataStore.edit { it[Keys.english] = english }
    }

    suspend fun setPalette(palette: Int) {
        context.settingsDataStore.edit { it[Keys.palette] = palette }
    }

    private object Keys {
        val refreshIntervalMinutes = intPreferencesKey("refresh_interval_minutes")
        val alertEnabled = booleanPreferencesKey("alert_enabled")
        val alertThresholdPercent = floatPreferencesKey("alert_threshold_percent")
        val english = booleanPreferencesKey("english")
        val palette = intPreferencesKey("palette")
    }
}
