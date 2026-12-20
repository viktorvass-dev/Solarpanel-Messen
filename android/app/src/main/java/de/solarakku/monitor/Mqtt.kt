package de.solarakku.monitor

import android.content.Context
import org.eclipse.paho.client.mqttv3.IMqttDeliveryToken
import org.eclipse.paho.client.mqttv3.MqttAsyncClient
import org.eclipse.paho.client.mqttv3.MqttCallbackExtended
import org.eclipse.paho.client.mqttv3.MqttConnectOptions
import org.eclipse.paho.client.mqttv3.MqttMessage
import org.eclipse.paho.client.mqttv3.persist.MemoryPersistence
import org.json.JSONObject
import java.util.UUID

/** Verbindungsdaten, gespeichert in den SharedPreferences. */
data class Einstellungen(
    val host: String = "",
    val port: Int = 8883,
    val benutzer: String = "",
    val passwort: String = "",
    val topic: String = "solarakku/kamera1",
) {
    val vollstaendig get() = host.isNotBlank() && benutzer.isNotBlank() && topic.isNotBlank()

    fun speichern(ctx: Context) {
        ctx.getSharedPreferences("einstellungen", Context.MODE_PRIVATE).edit()
            .putString("host", host.trim())
            .putInt("port", port)
            .putString("benutzer", benutzer.trim())
            .putString("passwort", passwort)
            .putString("topic", topic.trim().trimEnd('/'))
            .apply()
    }

    companion object {
        fun laden(ctx: Context): Einstellungen {
            val p = ctx.getSharedPreferences("einstellungen", Context.MODE_PRIVATE)
            return Einstellungen(
                host = p.getString("host", "") ?: "",
                port = p.getInt("port", 8883),
                benutzer = p.getString("benutzer", "") ?: "",
                passwort = p.getString("passwort", "") ?: "",
                topic = p.getString("topic", "solarakku/kamera1") ?: "solarakku/kamera1",
            )
        }
    }
}

/** Ein Messwert vom ESP32, so wie er per JSON ankommt. Felder fehlen je nach Modus. */
data class Messwert(
    val modus: String,            // "zelle" oder "ausgang"
    val soc: Double?,             // Ladestand % (nur Modus "zelle")
    val mah: Double?,
    val kap: Double?,
    val spannung: Double,
    val strom: Double,            // mA
    val stromMittel: Double,      // mA, Mittel über ~30 min
    val leistung: Double,         // W
    val heuteRein: Double?,
    val heuteRaus: Double?,
    val heuteWh: Double?,
    val gesamtWh: Double?,
    val seitResetWh: Double?,
    val seitResetMah: Double?,
    val seitVoll: Double?,
    val kalibriert: Boolean,
    val rssi: Int?,
    val laufzeitS: Long,
    val zeitstempel: Long,        // Unix-Sekunden vom ESP32, 0 = unbekannt
    val fehler: String?,
    val empfangenUm: Long = System.currentTimeMillis(),
) {
    companion object {
        fun ausJson(text: String): Messwert {
            val j = JSONObject(text)
            fun d(k: String) = if (j.has(k) && !j.isNull(k)) j.optDouble(k) else null
            return Messwert(
                modus = j.optString("modus", "ausgang"),
                soc = d("soc"),
                mah = d("mah"),
                kap = d("kap"),
                spannung = j.optDouble("v", 0.0),
                strom = j.optDouble("i", 0.0),
                stromMittel = j.optDouble("i_avg", 0.0),
                leistung = j.optDouble("p", 0.0),
                heuteRein = d("heute_in"),
                heuteRaus = d("heute_out"),
                heuteWh = d("heute_wh"),
                gesamtWh = d("ges_wh"),
                seitResetWh = d("seit_reset_wh"),
                seitResetMah = d("seit_reset_mah"),
                seitVoll = d("seit_voll"),
                kalibriert = j.optBoolean("kal", false),
                rssi = if (j.has("rssi")) j.optInt("rssi") else null,
                laufzeitS = j.optLong("up", 0),
                zeitstempel = j.optLong("t", 0),
                fehler = if (j.has("fehler")) j.optString("fehler") else null,
            )
        }
    }
}

enum class Verbindung { GETRENNT, VERBINDE, VERBUNDEN, FEHLER }

/**
 * Dünne Hülle um den Paho-MQTT-Client.
 * Verbindet per TLS, abonniert <topic>/status und <topic>/online
 * und kann Befehle an <topic>/cmd schicken.
 */
class MqttVerbindung(
    private val beiStatus: (Verbindung, String?) -> Unit,
    private val beiMesswert: (Messwert) -> Unit,
    private val beiOnline: (Boolean) -> Unit,
) {
    private var client: MqttAsyncClient? = null
    private var topic = ""

    fun verbinden(e: Einstellungen) {
        trennen()
        topic = e.topic.trim().trimEnd('/')
        beiStatus(Verbindung.VERBINDE, null)
        try {
            val c = MqttAsyncClient(
                "ssl://${e.host.trim()}:${e.port}",
                "app-" + UUID.randomUUID().toString().take(8),
                MemoryPersistence(),
            )
            c.setCallback(object : MqttCallbackExtended {
                override fun connectComplete(reconnect: Boolean, serverURI: String?) {
                    beiStatus(Verbindung.VERBUNDEN, null)
                    try {
                        c.subscribe(arrayOf("$topic/status", "$topic/online"), intArrayOf(1, 1))
                    } catch (ex: Exception) {
                        beiStatus(Verbindung.FEHLER, "Abonnieren fehlgeschlagen: ${ex.message}")
                    }
                }

                override fun connectionLost(cause: Throwable?) {
                    beiStatus(Verbindung.VERBINDE, "Verbindung verloren, versuche erneut …")
                }

                override fun messageArrived(t: String, msg: MqttMessage) {
                    val text = String(msg.payload, Charsets.UTF_8)
                    when (t) {
                        "$topic/status" -> try {
                            beiMesswert(Messwert.ausJson(text))
                        } catch (ex: Exception) {
                            beiStatus(Verbindung.FEHLER, "Unlesbare Daten: $text")
                        }
                        "$topic/online" -> beiOnline(text.trim() == "1")
                    }
                }

                override fun deliveryComplete(token: IMqttDeliveryToken?) {}
            })
            val opt = MqttConnectOptions().apply {
                userName = e.benutzer.trim()
                password = e.passwort.toCharArray()
                isCleanSession = true
                isAutomaticReconnect = true
                connectionTimeout = 20
                keepAliveInterval = 60
            }
            c.connect(opt, null, object : org.eclipse.paho.client.mqttv3.IMqttActionListener {
                override fun onSuccess(token: org.eclipse.paho.client.mqttv3.IMqttToken?) {}
                override fun onFailure(token: org.eclipse.paho.client.mqttv3.IMqttToken?, ex: Throwable?) {
                    beiStatus(Verbindung.FEHLER, verstaendlich(ex))
                }
            })
            client = c
        } catch (ex: Exception) {
            beiStatus(Verbindung.FEHLER, verstaendlich(ex))
        }
    }

    fun befehl(text: String): Boolean {
        val c = client ?: return false
        if (!c.isConnected) return false
        return try {
            c.publish("$topic/cmd", MqttMessage(text.toByteArray()).apply { qos = 1 })
            true
        } catch (_: Exception) {
            false
        }
    }

    fun trennen() {
        val c = client ?: return
        client = null
        try {
            if (c.isConnected) c.disconnect(1000)
        } catch (_: Exception) {
        }
        try {
            c.close()
        } catch (_: Exception) {
        }
        beiStatus(Verbindung.GETRENNT, null)
    }

    private fun verstaendlich(ex: Throwable?): String {
        val m = (ex?.message ?: ex?.cause?.message ?: ex?.toString() ?: "unbekannt")
        return when {
            m.contains("not authorized", true) || m.contains("Bad user name", true) ->
                "Benutzername oder Passwort falsch"
            m.contains("UnknownHost", true) || ex?.cause is java.net.UnknownHostException ->
                "Broker-Adresse nicht gefunden"
            else -> "Verbindung fehlgeschlagen: $m"
        }
    }
}
