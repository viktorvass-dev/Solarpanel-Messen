package de.solarakku.monitor

import android.app.Application
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.viewModels
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.abs

// ---------------------------------------------------------------------
//  ViewModel: hält Verbindung und den zuletzt empfangenen Wert
// ---------------------------------------------------------------------
data class UiZustand(
    val einstellungen: Einstellungen,
    val akkuWh: Double,
    val verbindung: Verbindung = Verbindung.GETRENNT,
    val meldung: String? = null,
    val wert: Messwert? = null,
    val espOnline: Boolean? = null,
    val jetzt: Long = System.currentTimeMillis(),
)

class AkkuViewModel(app: Application) : AndroidViewModel(app) {
    private val prefs = app.getSharedPreferences("einstellungen", 0)
    private val _zustand = MutableStateFlow(
        UiZustand(Einstellungen.laden(app), prefs.getFloat("akku_wh", 74f).toDouble())
    )
    val zustand: StateFlow<UiZustand> = _zustand

    private val mqtt = MqttVerbindung(
        beiStatus = { v, m -> _zustand.value = _zustand.value.copy(verbindung = v, meldung = m) },
        beiMesswert = { w -> _zustand.value = _zustand.value.copy(wert = w) },
        beiOnline = { o -> _zustand.value = _zustand.value.copy(espOnline = o) },
    )

    init {
        // Uhr für "vor X Minuten"
        viewModelScope.launch {
            while (true) {
                delay(15_000)
                _zustand.value = _zustand.value.copy(jetzt = System.currentTimeMillis())
            }
        }
    }

    fun start() {
        val e = _zustand.value.einstellungen
        if (e.vollstaendig && _zustand.value.verbindung != Verbindung.VERBUNDEN) mqtt.verbinden(e)
    }

    fun stop() = mqtt.trennen()

    fun speichern(e: Einstellungen, akkuWh: Double) {
        e.speichern(getApplication())
        prefs.edit().putFloat("akku_wh", akkuWh.toFloat()).apply()
        _zustand.value = _zustand.value.copy(einstellungen = e, akkuWh = akkuWh, wert = null, espOnline = null)
        mqtt.trennen()
        if (e.vollstaendig) mqtt.verbinden(e)
    }

    fun befehl(text: String): Boolean = mqtt.befehl(text)

    override fun onCleared() = mqtt.trennen()
}

// ---------------------------------------------------------------------
//  Activity
// ---------------------------------------------------------------------
class MainActivity : ComponentActivity() {
    private val vm: AkkuViewModel by viewModels()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            val dunkel = androidx.compose.foundation.isSystemInDarkTheme()
            MaterialTheme(colorScheme = if (dunkel) darkColorScheme() else lightColorScheme()) {
                Surface(Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
                    App(vm)
                }
            }
        }
    }

    override fun onStart() { super.onStart(); vm.start() }
    override fun onStop() { super.onStop(); vm.stop() }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun App(vm: AkkuViewModel) {
    val z by vm.zustand.collectAsState()
    var zeigeEinstellungen by remember { mutableStateOf(!z.einstellungen.vollstaendig) }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text(if (zeigeEinstellungen) "Einstellungen" else "Solar-Akku") },
                navigationIcon = {
                    if (zeigeEinstellungen && z.einstellungen.vollstaendig) {
                        IconButton(onClick = { zeigeEinstellungen = false }) {
                            Icon(Icons.Filled.ArrowBack, "Zurück")
                        }
                    }
                },
                actions = {
                    if (!zeigeEinstellungen) IconButton(onClick = { zeigeEinstellungen = true }) {
                        Icon(Icons.Filled.Settings, "Einstellungen")
                    }
                },
            )
        },
    ) { pad ->
        Box(Modifier.padding(pad).fillMaxSize()) {
            if (zeigeEinstellungen) {
                EinstellungenSeite(z) { e, wh ->
                    vm.speichern(e, wh)
                    zeigeEinstellungen = false
                }
            } else {
                Uebersicht(z, vm::befehl)
            }
        }
    }
}

// ---------------------------------------------------------------------
//  Übersicht
// ---------------------------------------------------------------------
private val GRUEN = Color(0xFF2E7D32)
private val GELB = Color(0xFFF9A825)
private val ROT = Color(0xFFC62828)

@Composable
fun Uebersicht(z: UiZustand, befehl: (String) -> Boolean) {
    val w = z.wert
    var bestaetigen by remember { mutableStateOf(false) }
    var hinweis by remember { mutableStateOf<String?>(null) }

    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        VerbindungsZeile(z)

        if (w == null) {
            Text(
                if (z.verbindung == Verbindung.VERBUNDEN) "Verbunden, warte auf erste Daten vom ESP32 …"
                else "Noch keine Daten.",
                style = MaterialTheme.typography.bodyLarge,
            )
            return@Column
        }
        if (w.fehler != null) {
            Karte(ROT.copy(alpha = 0.15f)) { Text("ESP32 meldet: ${w.fehler}") }
        }

        Aktualitaet(z, w)

        if (w.modus == "zelle" && w.soc != null) ZellenAnsicht(w) else AusgangsAnsicht(w, z.akkuWh)

        Karte {
            Text("Messwerte", fontWeight = FontWeight.Bold)
            Zeile("Spannung", "%.2f V".format(w.spannung))
            Zeile("Strom jetzt", "%.0f mA".format(w.strom))
            Zeile("Strom Ø 30 min", "%.0f mA".format(w.stromMittel))
            Zeile("Leistung jetzt", "%.2f W".format(abs(w.leistung)))
            w.rssi?.let { Zeile("WLAN-Signal am ESP32", "$it dBm (${signalText(it)})") }
            Zeile("ESP32 läuft seit", dauer(w.laufzeitS))
        }

        OutlinedButton(onClick = { bestaetigen = true }, modifier = Modifier.fillMaxWidth()) {
            Text(if (w.modus == "zelle") "Akku ist jetzt voll (auf 100 % setzen)" else "Zähler „seit Markierung“ auf 0 setzen")
        }
        hinweis?.let { Text(it, style = MaterialTheme.typography.bodySmall) }
    }

    if (bestaetigen) {
        AlertDialog(
            onDismissRequest = { bestaetigen = false },
            title = { Text("Sicher?") },
            text = {
                Text(
                    if (w?.modus == "zelle") "Nur drücken, wenn der Akku wirklich voll ist (z. B. nach einem sonnigen Tag, Lade-LED zeigt voll)."
                    else "Setzt den Zähler „seit Markierung“ zurück. Sinnvoll z. B. wenn der Akku gerade voll ist."
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    bestaetigen = false
                    hinweis = if (befehl("voll")) "Befehl gesendet." else "Nicht verbunden, Befehl nicht gesendet."
                }) { Text("Ja") }
            },
            dismissButton = { TextButton(onClick = { bestaetigen = false }) { Text("Abbrechen") } },
        )
    }
}

@Composable
fun VerbindungsZeile(z: UiZustand) {
    val (text, farbe) = when (z.verbindung) {
        Verbindung.VERBUNDEN -> "Mit Server verbunden" to GRUEN
        Verbindung.VERBINDE -> "Verbinde …" to GELB
        Verbindung.GETRENNT -> "Getrennt" to Color.Gray
        Verbindung.FEHLER -> "Fehler" to ROT
    }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Canvas(Modifier.size(10.dp)) { drawCircle(farbe) }
        Spacer(Modifier.width(8.dp))
        Text(text, style = MaterialTheme.typography.bodyMedium)
    }
    z.meldung?.let { Text(it, color = if (z.verbindung == Verbindung.FEHLER) ROT else Color.Unspecified, style = MaterialTheme.typography.bodySmall) }
}

@Composable
fun Aktualitaet(z: UiZustand, w: Messwert) {
    // Alter des Wertes: bevorzugt Zeitstempel des ESP32, sonst Empfangszeit
    val zeitMs = if (w.zeitstempel > 1_600_000_000L) w.zeitstempel * 1000 else w.empfangenUm
    val alterMin = (z.jetzt - zeitMs) / 60_000
    val veraltet = alterMin >= 5 || z.espOnline == false
    val uhr = SimpleDateFormat("dd.MM. HH:mm", Locale.GERMANY).format(Date(zeitMs))
    if (veraltet) {
        Karte(ROT.copy(alpha = 0.15f)) {
            Text("Keine aktuellen Daten!", fontWeight = FontWeight.Bold, color = ROT)
            Text(
                "Letzter Wert: $uhr (vor ${dauer(alterMin * 60)}).\n" +
                    "Mögliche Ursachen: Akku leer und Modem aus, Funkloch, oder ESP32 ohne Strom.",
            )
        }
    } else {
        Text("Stand: $uhr (vor ${if (alterMin < 1) "weniger als 1 min" else "$alterMin min"})", style = MaterialTheme.typography.bodySmall)
    }
}

@Composable
fun ZellenAnsicht(w: Messwert) {
    val soc = w.soc ?: 0.0
    val farbe = when { soc >= 50 -> GRUEN; soc >= 20 -> GELB; else -> ROT }
    Box(Modifier.fillMaxWidth().height(220.dp), contentAlignment = Alignment.Center) {
        Canvas(Modifier.size(200.dp)) {
            val s = Stroke(width = 22.dp.toPx(), cap = StrokeCap.Round)
            drawArc(Color.Gray.copy(alpha = 0.25f), 135f, 270f, false, style = s)
            drawArc(farbe, 135f, (270f * soc / 100f).toFloat(), false, style = s)
        }
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Text("%.0f %%".format(soc), fontSize = 52.sp, fontWeight = FontWeight.Bold)
            Text("%.0f von %.0f mAh".format(w.mah ?: 0.0, w.kap ?: 0.0), style = MaterialTheme.typography.bodySmall)
        }
    }
    val laedt = w.stromMittel > 20
    Text(
        when {
            laedt -> "Lädt gerade (Ø %.1f W)".format(abs(w.spannung * w.stromMittel / 1000))
            w.stromMittel < -5 && w.mah != null -> {
                val h = w.mah / abs(w.stromMittel)
                "Entlädt mit Ø %.1f W – reicht ohne Sonne noch ca. %s".format(abs(w.spannung * w.stromMittel / 1000), dauer((h * 3600).toLong()))
            }
            else -> "Kaum Stromfluss"
        },
        style = MaterialTheme.typography.titleMedium,
    )
    if (!w.kalibriert) {
        Text(
            "Hinweis: Noch nicht kalibriert. Der Wert wird genau, sobald der Akku einmal voll war.",
            style = MaterialTheme.typography.bodySmall,
        )
    }
    Karte {
        Text("Heute", fontWeight = FontWeight.Bold)
        Zeile("Geladen (Solar)", "%.0f mAh".format(w.heuteRein ?: 0.0))
        Zeile("Verbraucht", "%.0f mAh".format(w.heuteRaus ?: 0.0))
        w.seitVoll?.let { Zeile("Entnommen seit „voll“", "%.0f mAh".format(it)) }
    }
}

@Composable
fun AusgangsAnsicht(w: Messwert, akkuWh: Double) {
    val pMittel = abs(w.spannung * w.stromMittel / 1000)
    Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
        Text("Modem verbraucht", style = MaterialTheme.typography.titleMedium)
        Text("%.2f W".format(abs(w.leistung)), fontSize = 52.sp, fontWeight = FontWeight.Bold)
        Text("Ø 30 min: %.2f W".format(pMittel), style = MaterialTheme.typography.bodyMedium)
    }
    Karte {
        Text("Verbrauch", fontWeight = FontWeight.Bold)
        Zeile("Heute", "%.1f Wh  (%.0f mAh)".format(w.heuteWh ?: 0.0, w.heuteRaus ?: 0.0))
        w.seitResetWh?.let { Zeile("Seit Markierung", "%.1f Wh  (%.0f mAh)".format(it, w.seitResetMah ?: 0.0)) }
        w.gesamtWh?.let { Zeile("Gesamt", "%.1f Wh".format(it)) }
    }
    if (pMittel > 0.05) {
        // nutzbar ca. 85 % der Nennenergie (Wandlerverluste)
        val stunden = akkuWh * 0.85 / pMittel
        Karte {
            Text("Abschätzung", fontWeight = FontWeight.Bold)
            Text("Ein voller Akku (%.0f Wh) reicht bei diesem Verbrauch ohne Sonne ca. %s.".format(akkuWh, dauer((stunden * 3600).toLong())))
            Text("Das Panel muss pro Tag etwa %.0f Wh nachladen, damit es auf Dauer reicht.".format(pMittel * 24), style = MaterialTheme.typography.bodySmall)
        }
    }
    Karte(MaterialTheme.colorScheme.surfaceVariant) {
        Text(
            "Ehrlicher Hinweis: Gemessen wird nur, was zum Modem fließt. Die Solarladung im Akku ist von außen nicht messbar, deshalb gibt es keine Prozentanzeige. Wenn keine Daten mehr kommen, ist der Akku vermutlich leer.",
            style = MaterialTheme.typography.bodySmall,
        )
    }
}

// ---------------------------------------------------------------------
//  Einstellungen
// ---------------------------------------------------------------------
@Composable
fun EinstellungenSeite(z: UiZustand, speichern: (Einstellungen, Double) -> Unit) {
    val e = z.einstellungen
    var host by remember { mutableStateOf(e.host) }
    var port by remember { mutableStateOf(e.port.toString()) }
    var benutzer by remember { mutableStateOf(e.benutzer) }
    var passwort by remember { mutableStateOf(e.passwort) }
    var topic by remember { mutableStateOf(e.topic) }
    var akkuWh by remember { mutableStateOf("%.0f".format(z.akkuWh)) }

    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Text("Die Daten aus deinem HiveMQ-Cloud-Konto (siehe Anleitung). Nimm am besten einen eigenen Benutzer für die App, nicht den des ESP32.", style = MaterialTheme.typography.bodySmall)
        OutlinedTextField(host, { host = it }, label = { Text("Broker-Adresse (Cluster URL)") }, singleLine = true, modifier = Modifier.fillMaxWidth())
        OutlinedTextField(port, { port = it.filter(Char::isDigit) }, label = { Text("Port (TLS)") }, singleLine = true,
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number), modifier = Modifier.fillMaxWidth())
        OutlinedTextField(benutzer, { benutzer = it }, label = { Text("Benutzername") }, singleLine = true, modifier = Modifier.fillMaxWidth())
        OutlinedTextField(passwort, { passwort = it }, label = { Text("Passwort") }, singleLine = true,
            visualTransformation = PasswordVisualTransformation(),
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password), modifier = Modifier.fillMaxWidth())
        OutlinedTextField(topic, { topic = it }, label = { Text("Thema (wie MQTT_TOPIC in config.h)") }, singleLine = true, modifier = Modifier.fillMaxWidth())
        OutlinedTextField(akkuWh, { akkuWh = it.filter { c -> c.isDigit() } }, label = { Text("Akku-Energie in Wh (20.000 mAh × 3,7 V ≈ 74)") }, singleLine = true,
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number), modifier = Modifier.fillMaxWidth())
        Button(
            onClick = {
                speichern(
                    Einstellungen(host, port.toIntOrNull() ?: 8883, benutzer, passwort, topic),
                    akkuWh.toDoubleOrNull() ?: 74.0,
                )
            },
            enabled = host.isNotBlank() && benutzer.isNotBlank() && topic.isNotBlank(),
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Speichern und verbinden") }
    }
}

// ---------------------------------------------------------------------
//  Kleine Bausteine
// ---------------------------------------------------------------------
@Composable
fun Karte(farbe: Color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.6f), inhalt: @Composable ColumnScope.() -> Unit) {
    Card(colors = CardDefaults.cardColors(containerColor = farbe), modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(4.dp), content = inhalt)
    }
}

@Composable
fun Zeile(name: String, wert: String) {
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
        Text(name, style = MaterialTheme.typography.bodyMedium)
        Text(wert, style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.Medium)
    }
}

fun signalText(rssi: Int) = when {
    rssi >= -60 -> "sehr gut"
    rssi >= -70 -> "gut"
    rssi >= -80 -> "mäßig"
    else -> "schwach"
}

fun dauer(sekunden: Long): String {
    val s = maxOf(0, sekunden)
    val tage = s / 86400
    val std = (s % 86400) / 3600
    val min = (s % 3600) / 60
    return when {
        tage > 0 -> "$tage d $std h"
        std > 0 -> "$std h $min min"
        else -> "$min min"
    }
}
