package com.partilyzer

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import com.partilyzer.ui.navigation.NavGraph
import com.partilyzer.ui.theme.PartilyzerTheme

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        val app = application as PartilyzerApp
        setContent {
            PartilyzerTheme {
                NavGraph(app)
            }
        }
    }
}
