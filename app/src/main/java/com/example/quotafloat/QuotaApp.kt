package com.example.quotafloat

import android.app.Application
import com.example.quotafloat.di.AppContainer

class QuotaApp : Application() {
    lateinit var container: AppContainer
        private set

    override fun onCreate() {
        super.onCreate()
        container = AppContainer(this)
    }
}
