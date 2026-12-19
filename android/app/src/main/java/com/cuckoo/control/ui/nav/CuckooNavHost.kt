package com.cuckoo.control.ui.nav

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.currentBackStackEntryAsState
import androidx.navigation.compose.rememberNavController
import com.cuckoo.control.ui.feature.apps.AppDetailScreen
import com.cuckoo.control.ui.feature.apps.AppsScreen
import com.cuckoo.control.ui.feature.content.ContentScreen
import com.cuckoo.control.ui.feature.display.DisplayScreen
import com.cuckoo.control.ui.feature.home.HomeScreen
import com.cuckoo.control.ui.feature.provision.DiscoveryScreen
import com.cuckoo.control.ui.feature.provision.ProvisionWizard
import com.cuckoo.control.ui.feature.settings.SettingsScreen
import com.cuckoo.control.ui.kit.CapsuleTabBar

sealed class Route(val route: String) {
    object Home : Route("home")
    object Display : Route("display")
    object Apps : Route("apps")
    object AppDetail : Route("app_detail")
    object Content : Route("content")
    object Settings : Route("settings")
    object Discovery : Route("discovery")
    object Provision : Route("provision")
}

private val tabRoutes = listOf(
    Route.Home.route, Route.Display.route, Route.Apps.route, Route.Content.route
)

@Composable
fun CuckooRoot() {
    val nav = rememberNavController()
    val entry by nav.currentBackStackEntryAsState()
    val current = entry?.destination?.route
    // W01~W05 与二级页隐藏 Tab Bar；各页由 ScreenScaffold 自行做状态栏与底部留白适配
    val showTabs = current in tabRoutes
    val selected = when (current) {
        Route.Display.route -> 1
        Route.Apps.route -> 2
        Route.Content.route -> 3
        else -> 0
    }
    // 统一的设置入口：所有页面右上角齿轮都可见且可点（不做隐藏处理）。
    // 已在设置页时点击则退回上一页，避免出现「点了没反应」的死按钮。
    val openSettings: () -> Unit = {
        if (current == Route.Settings.route) {
            nav.popBackStack()
        } else {
            nav.navigate(Route.Settings.route) { launchSingleTop = true }
        }
    }

    Box(Modifier.fillMaxSize()) {
        NavHost(
            navController = nav,
            startDestination = Route.Home.route,
            modifier = Modifier.fillMaxSize()
        ) {
            composable(Route.Home.route) {
                HomeScreen(
                    onSettings = openSettings,
                    onDiscover = { nav.navigate(Route.Discovery.route) },
                    onContent = { nav.navigate(Route.Content.route) }
                )
            }
            composable(Route.Display.route) {
                DisplayScreen(onSettings = openSettings)
            }
            composable(Route.Apps.route) {
                AppsScreen(
                    onSettings = openSettings,
                    onDetail = { nav.navigate(Route.AppDetail.route) }
                )
            }
            composable(Route.AppDetail.route) {
                AppDetailScreen(
                    onBack = { nav.popBackStack() },
                    onSettings = openSettings
                )
            }
            composable(Route.Content.route) {
                ContentScreen(onSettings = openSettings)
            }
            composable(Route.Settings.route) {
                SettingsScreen(
                    onBack = { nav.popBackStack() },
                    onSettings = openSettings,
                    onDiscovery = { nav.navigate(Route.Discovery.route) },
                    onProvision = { nav.navigate(Route.Provision.route) }
                )
            }
            composable(Route.Discovery.route) {
                DiscoveryScreen(
                    onBack = { nav.popBackStack() },
                    onSettings = openSettings,
                    onProvision = { nav.navigate(Route.Provision.route) }
                )
            }
            composable(Route.Provision.route) {
                ProvisionWizard(
                    onBack = { nav.popBackStack() },
                    onSettings = openSettings,
                    onDone = {
                        nav.navigate(Route.Home.route) {
                            popUpTo(Route.Home.route) { inclusive = true }
                            launchSingleTop = true
                        }
                    }
                )
            }
        }

        if (showTabs) {
            // 原型：left/right 20dp、bottom 20dp 的绝对定位胶囊；额外避开系统手势条
            Box(
                Modifier
                    .align(Alignment.BottomCenter)
                    .fillMaxWidth()
                    .navigationBarsPadding()
                    .padding(start = 20.dp, end = 20.dp, bottom = 20.dp)
            ) {
                CapsuleTabBar(selected = selected) { index ->
                    nav.navigate(tabRoutes[index]) {
                        popUpTo(Route.Home.route) { saveState = true }
                        launchSingleTop = true
                        restoreState = true
                    }
                }
            }
        }
    }
}
