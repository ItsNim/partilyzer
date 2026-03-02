package com.partilyzer.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable

private val DarkColorScheme = darkColorScheme(
    primary          = Primary,
    onPrimary        = OnPrimary,
    background       = Background,
    surface          = Surface,
    surfaceVariant   = SurfaceVar,
    onSurface        = OnSurface,
    onSurfaceVariant = OnSurfaceMuted,
)

@Composable
fun PartilyzerTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = DarkColorScheme,
        content     = content,
    )
}
