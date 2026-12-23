<p align="center"><img src="https://raw.githubusercontent.com/mariocorradetti/BikeComputer/main/docs/images/cover.svg" alt="BikeComputer – copertina illustrativa" width="100%"></p>

# BikeComputer

<p align="center">
  <img src="https://img.shields.io/badge/ESP32--S3-Firmware-blue" alt="ESP32-S3">
  <img src="https://img.shields.io/badge/Android-App-green" alt="Android">
  <img src="https://img.shields.io/badge/BLE-Telemetria-blue" alt="BLE">
  <a href="https://github.com/mariocorradetti/BikeComputer/actions/workflows/android-apk.yml?query=branch%3Adevelop"><img src="https://github.com/mariocorradetti/BikeComputer/actions/workflows/android-apk.yml/badge.svg?branch=develop" alt="Build Android"></a>
</p>

<p align="center"><a href="https://github.com/mariocorradetti/BikeComputer/releases/latest/download/BikeComputer.apk"><img src="https://img.shields.io/badge/Scarica%20ultima%20APK-2ea44f?style=for-the-badge&logo=android&logoColor=white" alt="Scarica ultima APK"></a></p>

*Copertina illustrativa: non è una foto del prototipo. L'APK di collaudo sarà disponibile dopo la prima build con pubblicazione automatica riuscita.*


Ciclocomputer sperimentale basato su ESP32-S3 con display touch e app Android. Il firmware gestisce la dashboard, il sensore ambientale e la telemetria BLE; l'app registra le uscite e ne mostra lo storico e i grafici.

> Stato: prototipo in sviluppo sul branch `develop`. Velocità e distanza sono ancora simulate; il GPS non è ancora integrato. La compilazione e il collaudo su hardware vanno verificati dopo ogni modifica.

## Architettura

```mermaid
flowchart LR
    BME[BME280 / BMP280] -->|I2C| ESP[ESP32-S3]
    SIM[Simulazione movimento] --> ESP
    ESP -->|SPI| TFT[Display touch]
    TFT -->|Touch I2C| ESP
    ESP -->|BLE| APP[App Android]
    APP --> STORE[Archivio locale JSON]
    STORE --> CHART[Storico e grafici]
```

## Funzionalità

- Dashboard con velocità, distanza, tempo, quota, pendenza e dati ambientali.
- Start/pausa e reset della pedalata; schermo di standby con risveglio al tocco.
- Rilevamento automatico BME280/BMP280 e tentativi di recupero in caso di errore I2C.
- Temperatura e pressione dal sensore; umidità disponibile solo con BME280.
- Quota barometrica con riferimento fisso di 1013,25 hPa; nessuna calibrazione manuale nel menu.
- Pendenza e dislivello positivo stimati dal barometro e dalla distanza.
- BLE verso l'app Android, con aggiornamento indicativo a 1 Hz.
- Registrazione locale delle attività, pausa/ripresa, fine, storico, rinomina ed eliminazione delle uscite concluse.
- Grafici nell'app: velocità, distanza, quota, pendenza, temperatura, pressione, umidità e dislivello positivo, se disponibili.

## Hardware e collegamenti

Configurazione attuale: ESP32-S3, display ILI9341 e touch I2C. I pin sono definiti in [include/bike_computer.h](include/bike_computer.h).

| BME280 / BMP280 | ESP32-S3 |
|---|---|
| VIN | 3,3 V (verificare il modulo) |
| GND | GND |
| SDA | GPIO 16 |
| SCL | GPIO 15 |

Il sensore ambientale condivide il bus I2C con il touch. Non collegare alimentazione a 5 V senza aver verificato le specifiche del modulo.

## Struttura del repository

| Percorso | Responsabilità |
|---|---|
| `src/main.cpp` | Avvio e ciclo principale |
| `src/state.cpp` | Stato condiviso del ciclocomputer |
| `src/ui.cpp` | Disegno delle schermate |
| `src/touch.cpp` | Lettura touch e comandi |
| `src/simulation.cpp` | Movimento simulato e reset |
| `src/environment_sensor.cpp` | Sensore, quota, pendenza e dislivello |
| `src/ble_telemetry.cpp` | Servizio BLE e pacchetti di telemetria |
| `src/power_manager.cpp` | Standby e risveglio display |
| `include/` | Pin, tipi e interfacce dei moduli |
| `android-app/` | App Android, archivio e grafici |
| `platformio.ini` | Configurazione firmware e dipendenze |

## Come funziona

1. All'avvio il firmware inizializza display, touch, BLE e sensore ambientale.
2. Il ciclo principale gestisce i comandi e aggiorna simulazione, sensore e telemetria.
3. Il sensore viene letto circa ogni secondo. Se non è disponibile, alcuni valori tornano alla simulazione; l'umidità non è disponibile senza BME280.
4. L'app riceve i dati BLE e registra i campioni durante l'attività. Lo storico e i grafici sono memorizzati sul telefono, non sulla scheda.
5. Le attività concluse possono essere rinominate dallo storico. Il nome vuoto ripristina la visualizzazione predefinita con data e ora.

## Compilazione e aggiornamento

### Firmware

Installare VS Code con PlatformIO. Aprire la cartella del repository e compilare l'ambiente `esp32-s3-devkitc-1` (oppure eseguire `pio run`). Per caricare sulla scheda usare `pio run -t upload`. Monitor seriale: 115200 baud.

### App Android

Il progetto Android si trova in `android-app/`. Usare il workflow GitHub Actions del repository per generare l'APK. Installare l'APK aggiornato sul telefono e concedere i permessi Bluetooth richiesti da Android.

### Aggiornare il codice locale

```powershell
git switch develop
git pull origin develop
```

## Interfaccia Android

La dashboard scura mostra velocità, distanza, tempo, quota, pendenza e ambiente. La barra inferiore apre Dashboard, Uscite, Statistiche e Impostazioni. Le statistiche riepilogano le uscite concluse, anche per settimana e mese. I grafici delle attività usano la stessa palette. La connessione BLE resta gestita dalla dashboard.

## Roadmap

- [x] Dashboard e comandi touch
- [x] Telemetria BLE e storico Android
- [x] Sensore ambientale e grafici delle attività
- [x] Rinomina delle attività concluse
- [ ] Verifica completa di compilazione e collaudo su scheda
- [ ] Integrazione GPS (velocità, distanza e posizione reali)
- [ ] Calibrazione altimetrica dopo integrazione GPS
- [ ] Valutazione salvataggio su SD e sincronizzazione attività
- [ ] Eventuale esportazione verso Strava

## Convenzioni di sviluppo

Commentare in italiano lo scopo dei moduli, le unità di misura, le interfacce e le decisioni non ovvie. Aggiornare questo README insieme a ogni nuova funzionalità, distinguendo dati reali, simulati e funzionalità pianificate.

## Diagnostica e archiviazione locale

In Setup il display mostra flash, PSRAM rilevata, spazio LittleFS libero e destinazione attiva. La porta seriale a 115200 baud riporta anche heap, partizione firmware e capacità dei filesystem montati. La PSRAM non è memoria persistente.

Il firmware prova a montare LittleFS senza formattare automaticamente. Se il filesystem non è inizializzato, la diagnostica indica FS non montato: serve una procedura di inizializzazione esplicita, che può cancellare dati. La memoria flash totale non coincide con lo spazio per le attività.

Registrazione sperimentale: durante START vengono scritti campioni CSV a circa 1 Hz in /rides/ride_NNNN.csv; pausa e ripresa mantengono lo stesso file, RESET chiude la sessione. I dati sono ancora in parte simulati. Il flush è periodico: in caso di spegnimento improvviso gli ultimi campioni possono andare persi. Non è ancora implementata la sincronizzazione dei file con l'app.

### microSD opzionale

La scheda SD viene rilevata all'avvio solo se è configurato un lettore SPI compatibile. Per default BIKE_SD_CS=-1 (nessun pin assegnato): non vengono provati GPIO a caso. Il display usa già SPI SCLK=12, MOSI=11, MISO=13; un lettore compatibile può condividere il bus con un CS separato, dopo verifica dello schema della scheda e dei livelli elettrici. Impostare BIKE_SD_CS in include/storage.h (o tramite build_flags) al GPIO effettivo del lettore. Se il mount riesce, la SD ha priorità; altrimenti si usa LittleFS se disponibile. Riavviare dopo inserimento/rimozione: hot-plug non supportato. Nessuna formattazione automatica. Prima di assegnare i pin occorre identificare il modello esatto della scheda display e del lettore.
