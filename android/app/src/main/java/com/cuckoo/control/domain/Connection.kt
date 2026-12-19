package com.cuckoo.control.domain

import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

/** 方案 §4.1：三态 + 重连态；状态由单一状态机持有，各 ViewModel 只观察 */
enum class ConnectionState {
    DISCOVERING,
    PROVISIONING,
    RECONNECTING,
    CONNECTED,
    OFFLINE
}

class ConnectionStateMachine {
    private val _state = MutableStateFlow(ConnectionState.DISCOVERING)
    val state: StateFlow<ConnectionState> = _state.asStateFlow()
    var hostname: String = ""

    fun moveTo(next: ConnectionState) {
        _state.value = next
    }
}
