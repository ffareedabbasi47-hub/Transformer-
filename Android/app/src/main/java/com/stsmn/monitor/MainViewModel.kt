package com.stsmn.monitor

import android.app.Application
import androidx.lifecycle.AndroidViewModel
import com.stsmn.monitor.config.AppConfig
import com.stsmn.monitor.data.AppSettings
import com.stsmn.monitor.data.BleClient
import com.stsmn.monitor.data.EspClient
import com.stsmn.monitor.data.EventStore
import com.stsmn.monitor.data.KeystoreCodec
import com.stsmn.monitor.data.SettingsStore
import com.stsmn.monitor.data.StsmnRepository
import com.stsmn.monitor.data.WifiNetworkBinder
import com.stsmn.monitor.data.FetchResult
import com.stsmn.monitor.data.WhatsAppSender
import com.stsmn.monitor.data.SmsSender
import com.stsmn.monitor.domain.SmsAlert
import com.stsmn.monitor.domain.AlertContact
import com.stsmn.monitor.domain.FlameLive
import com.stsmn.monitor.domain.FlameTuning
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import android.os.SystemClock
import androidx.lifecycle.viewModelScope
import com.stsmn.monitor.data.FleetRepository
import com.stsmn.monitor.domain.ConnectionState
import com.stsmn.monitor.domain.LocationSource
import com.stsmn.monitor.domain.FleetLink
import com.stsmn.monitor.domain.SystemStatus
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.launch
import java.io.File

class MainViewModel(app: Application) : AndroidViewModel(app) {
    private val settingsStore = SettingsStore(app, KeystoreCodec())
    private val eventStore = EventStore(File(app.filesDir, AppConfig.HISTORY_FILE_NAME))
    private val binder = WifiNetworkBinder(app)
    private val ble = BleClient(app)
    private val repository = StsmnRepository(EspClient(binder), binder, eventStore, settingsStore.settings, ble)

    val settings = settingsStore.settings
    val live = repository.snapshot
    val events = eventStore.events
    private val fleetRepository = FleetRepository()
    val fleet = fleetRepository.state
    private var lastPublishedSeq = -1L
    private val notifier = AlertNotifier(app)
    private val whatsApp = WhatsAppSender(app)
    private val smsSender = SmsSender(app)
    private val smsRetryAfter = mutableMapOf<String, Long>()
    private val _smsStatus = MutableStateFlow<String?>(null)
    val smsStatus: StateFlow<String?> = _smsStatus.asStateFlow()
    private val _contactStatus = MutableStateFlow<String?>(null)
    val contactStatus: StateFlow<String?> = _contactStatus.asStateFlow()
    private val _whatsappStatus = MutableStateFlow<String?>(null)
    val whatsappStatus: StateFlow<String?> = _whatsappStatus.asStateFlow()
    private val _flameTuning = MutableStateFlow<FlameTuning?>(null)
    val flameTuning: StateFlow<FlameTuning?> = _flameTuning.asStateFlow()
    private val _flameLive = MutableStateFlow<FlameLive?>(null)
    val flameLive: StateFlow<FlameLive?> = _flameLive.asStateFlow()
    private val _flameStatus = MutableStateFlow<String?>(null)
    val flameStatus: StateFlow<String?> = _flameStatus.asStateFlow()

    suspend fun inspectChannel(name: String): String {
        if (!live.value.isLive || live.value.viaBluetooth) return "Connect to device Wi-Fi"
        return when (val r = repository.sensor(name)) {
            is FetchResult.Failure -> r.message
            is FetchResult.Body -> try {
                val o = org.json.JSONObject(r.text)
                require(o.getString("name") == name)
                val state = o.getString("state").replace('_', ' ')
                val value = if (o.isNull("value")) "N/A" else "${o.getDouble("value")} ${o.getString("unit")}"
                val age = if (o.isNull("ageMs")) "" else " · ${o.getLong("ageMs")} ms old at request"
                "$name · $state · $value$age · frame #${o.getLong("seq")}"
            } catch (_: Exception) { "Invalid sensor response" }
        }
    }

    fun refreshFlame() {
        viewModelScope.launch {
            when (val r = repository.flameGet()) {
                is FetchResult.Body -> FlameTuning.parse(r.text)?.let { (t, l) ->
                    _flameTuning.value = t
                    _flameLive.value = l
                    _flameStatus.value = null
                } ?: run { _flameStatus.value = "ESP32 ka flame jawab padha nahi ja saka" }
                is FetchResult.Failure -> _flameStatus.value = if (r.message.contains("404") || r.message.contains("405")) "ESP32 ka sketch purana hai: sliders chalane ke liye naya .ino upload karo" else "Flame settings: ${r.message}"
            }
        }
    }

    fun pushFlame(t: FlameTuning, relearn: Boolean = false) {
        if (!live.value.isLive || live.value.status?.flameWritable != true) return
        _flameTuning.value = t.clamped()
        viewModelScope.launch {
            when (val r = repository.flamePost(t.toForm(relearn))) {
                is FetchResult.Body -> { FlameTuning.parse(r.text)?.let { (nt, l) -> _flameTuning.value = nt; _flameLive.value = l }; _flameStatus.value = "ESP32 par lag gaya (save hai, power band hone par bhi rahega)" }
                is FetchResult.Failure -> _flameStatus.value = "Nahi laga: ${r.message}"
            }
        }
    }

    private val alertLevels = mutableMapOf<String, SystemStatus>()

    private var wantConnected = false
    private var foreground = false

    init {
        if (settings.value.autoConnect) { wantConnected = true; repository.start() }

        viewModelScope.launch { settings.collect { fleetRepository.configure(it) } }

        viewModelScope.launch {
            combine(live, fleet) { l, f ->
                buildMap<String, Triple<SystemStatus, Int?, Boolean?>> {
                    val st = l.status
                    if (l.connection == ConnectionState.LIVE && st != null) put(st.deviceId.removePrefix("STSMN-").uppercase(), Triple(st.status, st.risk, !st.relay))
                    f.devices.filter { it.link == FleetLink.LIVE && it.status != null }.forEach { putIfAbsent(it.id, Triple(it.status!!, it.risk, it.relay?.not())) }
                }
            }.collect { now ->
                now.forEach { (id, v) ->
                    val prev = alertLevels[id]
                    val level = v.first
                    // Fleet notifications are separate from local phone SMS.
                    if (level == prev) return@forEach
                    alertLevels[id] = level
                    when (level) {
                        SystemStatus.EMERGENCY -> {
                            val cfg = settings.value
                            val st = live.value.status
                            val localId = st?.deviceId?.removePrefix("STSMN-")?.uppercase()
                            val phone = cfg.alertPhone
                            val text = if (st != null && id == localId) AlertContact.message(st) else "STSMN ALERT $id: EMERGENCY. Risk ${v.second ?: "?"}/100."
                            notifier.clearWarning(id)
                            notifier.emergency(id, v.second, v.third)
                            if (phone.isNotEmpty() && cfg.whatsappKey.isNotEmpty()) launch { sendWhatsAppWithRetry(id, phone, text, cfg.whatsappKey) }
                        }
                        SystemStatus.WARNING -> { notifier.clearEmergency(id); notifier.warning(id, v.second) }
                        else -> notifier.clearAll(id)
                    }
                }
            }
        }

        viewModelScope.launch {
            live.collect { l ->
                val st = l.status ?: return@collect
                if (l.connection != ConnectionState.LIVE || st.seq == lastPublishedSeq) return@collect
                lastPublishedSeq = st.seq
                if (foreground && (st.status == SystemStatus.SAFE || st.status == SystemStatus.WARNING)) smsSender.recovered()
                if (st.status == SystemStatus.EMERGENCY) sendSmsIfDue(st)
                val cfg = settings.value
                if (cfg.cloudEnabled && cfg.cloudDeviceId.isNotEmpty()) {
                    fleetRepository.publish(st, cfg.siteLat, cfg.siteLng, cfg.siteSource == LocationSource.DEMO)
                }
            }
        }
    }

    fun saveDeviceContact(rawPhone: String): String? {
        val snapshot = live.value
        if (!snapshot.isLive || snapshot.viaBluetooth || snapshot.host != settings.value.deviceHost)
            return "Connect to the device over Wi-Fi first."
        if (settings.value.espToken.isBlank()) return "Save the ESP32 API token first."
        val phone = if (rawPhone.isBlank()) "" else AlertContact.normalize(rawPhone.trim())
            ?: return "Enter a valid mobile number."
        _contactStatus.value = "Updating device contact..."
        viewModelScope.launch {
            _contactStatus.value = when (val result = repository.sendAlertPhone(phone)) {
                is FetchResult.Failure -> "Device update failed · ${result.message}"
                is FetchResult.Body -> {
                    val ok = runCatching {
                        val o = org.json.JSONObject(result.text)
                        o.getBoolean("ok") && o.getBoolean("smsEnabled") == phone.isNotBlank()
                    }.getOrDefault(false)
                    when {
                        !ok -> "Device did not confirm the change."
                        phone.isEmpty() -> "Device SMS disabled. Phone settings unchanged."
                        else -> "Device saved ${AlertContact.mask(phone)}. SMS delivery unverified."
                    }
                }
            }
        }
        return null
    }

    fun saveAlertContact(rawPhone: String, whatsappKey: String): String? {
        val trimmed = rawPhone.trim()
        val phone = if (trimmed.isEmpty()) "" else AlertContact.normalize(trimmed)
            ?: return "Enter a valid mobile number with country code."
        updateSettings { it.copy(smsEnabled = it.smsEnabled && phone == it.alertPhone, alertPhone = phone, whatsappKey = whatsappKey.trim()) }
        _contactStatus.value = if (phone.isEmpty()) "Phone contact removed. ESP32 settings unchanged."
            else "Number save ho gaya: ${AlertContact.mask(phone)}. Choose phone backup or ESP32 modem below."
        val key = whatsappKey.trim()
        if (phone.isNotEmpty() && key.isNotEmpty()) viewModelScope.launch {
            val err = whatsApp.send(phone, "STSMN: automatic WhatsApp alerts are connected to this number.", key)
            _whatsappStatus.value = if (err == null) "WhatsApp jud gaya: ek confirmation message bhej diya." else "WhatsApp key save ho gayi, par confirmation nahi gaya: $err"
        }
        return null
    }

    private suspend fun sendWhatsAppWithRetry(id: String, phone: String, text: String, key: String) {
        repeat(6) {
            val err = whatsApp.send(phone, text, key)
            if (err == null) { _whatsappStatus.value = "WhatsApp alert apne aap bhej diya ($id)"; return }
            _whatsappStatus.value = "WhatsApp alert abhi nahi gaya: $err. Dobara koshish kar rahe hain..."
            if (alertLevels[id] != SystemStatus.EMERGENCY) return
            delay(30_000L)
        }
        _whatsappStatus.value = "WhatsApp alert nahi bhej paye (internet aur key check karo)."
    }

    private fun sendSmsIfDue(st: com.stsmn.monitor.domain.StsmnStatus) {
        val cfg = settings.value
        val now = System.currentTimeMillis()
        val snapshot = live.value
        if (cfg.alertPhone.isBlank() || !SmsAlert.backupDue(cfg.smsEnabled, foreground,
                snapshot.isLive && snapshot.status == st, st.status, smsSender.queued(),
                smsSender.lastSent("backup"), now, cfg.smsCooldownMs)) return
        val tick = SystemClock.elapsedRealtime()
        if (tick < (smsRetryAfter["backup"] ?: 0L)) return
        val id = SmsAlert.shortId(st.deviceId).filter { it in 'A'..'Z' || it in '0'..'9' || it == '-' }.take(24)
        val text = SmsAlert.basicMessage(id, st.status, st.risk, !st.relay) + " Via phone backup."
        val err = smsSender.send(cfg.alertPhone, text)
        if (err == null) {
            smsSender.markQueued(now)
            smsRetryAfter.clear()
            _smsStatus.value = "Emergency SMS submitted to Android for ${AlertContact.mask(cfg.alertPhone)}. Delivery unconfirmed."
        } else {
            smsRetryAfter["backup"] = tick + AppConfig.SMS_RETRY_BACKOFF_MS
            _smsStatus.value = "Phone SMS unavailable: $err"
        }
    }

    fun sendTestSms() {
        val cfg = settings.value
        if (cfg.alertPhone.isEmpty()) { _smsStatus.value = "Pehle mobile number save karo."; return }
        if (!cfg.smsEnabled) return
        val err = smsSender.send(cfg.alertPhone, "STSMN phone backup test. No emergency.")
        _smsStatus.value = if (err == null) "Test submitted to Android. Delivery unconfirmed: ${AlertContact.mask(cfg.alertPhone)}" else "Test SMS nahi gaya: $err"
    }

    fun connect() { wantConnected = true; repository.start() }
    fun disconnect() { wantConnected = false; repository.stop() }

    fun onForeground(isForeground: Boolean) {
        foreground = isForeground
        if (isForeground) { if (wantConnected) repository.resume() } else repository.pause()
    }
    fun clearHistory() = eventStore.clear()
    fun updateSettings(transform: (AppSettings) -> AppSettings) = settingsStore.update(transform)

    override fun onCleared() {
        repository.close()
        fleetRepository.close()
    }
}
