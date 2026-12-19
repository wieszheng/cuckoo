package com.cuckoo.control

import android.app.Application
import com.cuckoo.control.di.AppContainer

class CuckooApp : Application() {
    override fun onCreate() {
        super.onCreate()
        AppContainer.init(this)
    }
}
