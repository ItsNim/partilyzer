package com.partilyzer.data.prefs

import android.content.Context
import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map

private val Context.dataStore: DataStore<Preferences> by preferencesDataStore(name = "settings")

class AppPreferences(private val context: Context) {

    companion object {
        val KEY_BROKER_HOST = stringPreferencesKey("broker_host")
        const val DEFAULT_BROKER = "192.168.1.183"
    }

    val brokerHost: Flow<String> = context.dataStore.data.map { prefs ->
        prefs[KEY_BROKER_HOST] ?: DEFAULT_BROKER
    }

    suspend fun setBrokerHost(host: String) {
        context.dataStore.edit { prefs ->
            prefs[KEY_BROKER_HOST] = host
        }
    }
}
