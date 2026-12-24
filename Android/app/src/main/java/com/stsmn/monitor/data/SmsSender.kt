package com.stsmn.monitor.data

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import android.telephony.SmsManager
import androidx.core.content.ContextCompat

class SmsSender(context: Context) {
    private val app = context.applicationContext
    private val prefs = app.getSharedPreferences("stsmn_sms", Context.MODE_PRIVATE)

    fun hasPermission(): Boolean =
        ContextCompat.checkSelfPermission(app, Manifest.permission.SEND_SMS) == PackageManager.PERMISSION_GRANTED

    fun lastSent(key: String): Long = prefs.getLong("last_$key", 0L)

    fun queued() = prefs.getBoolean("episodeQueued", false)
    fun recovered() {
        if (queued()) prefs.edit().remove("episodeQueued").apply()
    }
    fun markQueued(nowMs: Long) {
        prefs.edit().putLong("last_backup", nowMs).putBoolean("episodeQueued", true).apply()
    }

    fun send(phone: String, text: String): String? {
        if (!hasPermission()) return "SMS permission nahi mili"
        return try {
            val sms = if (Build.VERSION.SDK_INT >= 31) app.getSystemService(SmsManager::class.java)
            else @Suppress("DEPRECATION") SmsManager.getDefault()
            if (sms == null) return "Is phone me SMS service nahi hai"
            val parts = sms.divideMessage(text)
            if (parts.size > 1) sms.sendMultipartTextMessage(phone, null, parts, null, null)
            else sms.sendTextMessage(phone, null, text, null, null)
            null
        } catch (e: Exception) {
            e.message ?: e.javaClass.simpleName
        }
    }
}
