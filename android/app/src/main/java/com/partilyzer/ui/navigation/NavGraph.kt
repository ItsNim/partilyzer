package com.partilyzer.ui.navigation

import androidx.compose.runtime.Composable
import androidx.lifecycle.viewmodel.compose.viewModel
import androidx.navigation.NavType
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.rememberNavController
import androidx.navigation.navArgument
import com.partilyzer.PartilyzerApp
import com.partilyzer.ui.detail.DetailScreen
import com.partilyzer.ui.detail.DetailViewModel
import com.partilyzer.ui.home.HomeScreen
import com.partilyzer.ui.home.HomeViewModel
import com.partilyzer.ui.settings.SettingsScreen
import com.partilyzer.ui.settings.SettingsViewModel

@Composable
fun NavGraph(app: PartilyzerApp) {
    val navController = rememberNavController()

    NavHost(navController = navController, startDestination = "home") {

        composable("home") {
            val vm: HomeViewModel = viewModel { HomeViewModel(app.mqttRepository) }
            HomeScreen(
                viewModel        = vm,
                onNavigateDetail = { uuid -> navController.navigate("detail/$uuid") },
                onNavigateSettings = { navController.navigate("settings") },
            )
        }

        composable(
            route = "detail/{uuid}",
            arguments = listOf(navArgument("uuid") { type = NavType.StringType }),
        ) { backStackEntry ->
            val uuid = backStackEntry.arguments?.getString("uuid") ?: return@composable
            val vm: DetailViewModel = viewModel(key = uuid) { DetailViewModel(app.mqttRepository, uuid) }
            DetailScreen(viewModel = vm, onBack = { navController.popBackStack() })
        }

        composable("settings") {
            val vm: SettingsViewModel = viewModel { SettingsViewModel(app.appPreferences, app.mqttRepository) }
            SettingsScreen(viewModel = vm, onBack = { navController.popBackStack() })
        }
    }
}
