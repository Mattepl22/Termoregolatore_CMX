# Termoregolatore per forno di cottura — STM32F411

Regolatore di temperatura per un piccolo forno di cottura, basato su microcontrollore STM32F411. Il dispositivo legge la temperatura con una termocoppia e comanda una resistenza tramite relè statico (SSR) con un'uscita a tempo proporzionale.

Può lavorare in due modi:

- **locale**: esegue da solo un profilo di cottura a rampa e mantenimento salvato al suo interno;
- **remoto**: riceve il setpoint da un PLC via **Modbus RTU su RS-485**.

---

## Stato del progetto

| Fase | Contenuto | Stato |
|---|---|---|
| 1 | Uscita a tempo proporzionale (GPIO + timer) | ✅ Completata |
| 2 | Lettura termocoppia con MAX31855 (SPI) e diagnostica sonda | ✅ Completata |
| 3 | Regolazione PID con anti-windup e profilo rampa/mantenimento | ⏳ Prossima |
| 4 | Modbus RTU slave su USART + RS-485 | Da fare |

---

## Hardware

| Componente | Dettaglio |
|---|---|
| Scheda | WeAct "Black Pill" con STM32F411CEU6 (Cortex-M4F, 512 KB flash, 128 KB RAM) |
| Clock | HSE 25 MHz → PLL → SYSCLK 96 MHz |
| Uscita (Fase 1) | LED di bordo su PC13, attivo basso |
| Sensore (Fase 2) | Modulo MAX31855K + termocoppia tipo K su SPI1: SCK PA5, MISO PA6, CS PA4 (GPIO) |
| Programmazione/debug | ST-Link via SWD |
| Previsti | SSR, resistenza 12 V, transceiver RS-485 |

Il progetto usa solo bassa tensione.

## Ambiente di sviluppo

- STM32CubeMX 6.18 con firmware package STM32Cube FW_F4 V1.28.3 (driver HAL)
- Build con CMake + Ninja e toolchain `arm-none-eabi-gcc`
- VS Code con l'estensione STM32 di ST, debug con ST-Link GDB server
- Sviluppo su Linux

## Architettura

Il codice è diviso in due livelli:

```
Termoregolatore_CMX/
├── Core/          Codice generato da CubeMX: clock, GPIO, TIM11, SPI1, interrupt
├── Drivers/       HAL ST e CMSIS
├── App/
│   ├── Inc/       Interfacce dei moduli applicativi
│   └── Src/       Moduli applicativi (pwm.c, max31855.c)
├── CMakeLists.txt
└── Termoregolatore_CMX.ioc   Configurazione CubeMX
```

- **Core** contiene solo configurazione hardware generata da CubeMX. Il codice applicativo sta esclusivamente nei blocchi `USER CODE`, così il progetto si può rigenerare senza perdere modifiche.
- **App** contiene la logica applicativa. I moduli **non dipendono dall'hardware**: ricevono i dati in ingresso (per esempio il valore del contatore) e restituiscono decisioni. Il collegamento con le periferiche avviene in `main.c` e negli interrupt handler. Fa eccezione il driver del MAX31855, che usa direttamente la HAL per SPI e GPIO: anche lì però l'accesso all'hardware è isolato in un solo punto, e la logica (decodifica e stato) sta in funzioni separate che ricevono i dati come parametri.

---

## Fase 1 — Uscita a tempo proporzionale

### Obiettivo

Un SSR collegato a una resistenza non si regola in tensione: si accende e si spegne. Per dosare la potenza si usa il **controllo a tempo proporzionale**: si fissa un tempo di ciclo e l'uscita resta accesa per una frazione del ciclo proporzionale alla potenza richiesta.

```
Potenza 30 %, ciclo 10 s

 ON  ┌──────┐              ┌──────┐
     │ 3 s  │     7 s      │      │
 OFF ┘      └──────────────┘      └──────────────
     |<------- 10 s ------>|
```

In pratica è una PWM molto lenta, con periodo di secondi invece che di microsecondi. In questa fase l'uscita pilota il LED di bordo al posto dell'SSR e la potenza è un valore fisso nel codice. Nella Fase 3 la fornirà il PID.

### Requisiti

1. Data una potenza da 0 a 100 %, l'uscita è accesa per quella frazione del tempo di ciclo, ciclicamente.
2. Una nuova potenza viene applicata **dall'inizio del ciclo successivo**, mai a metà ciclo.
3. Valori fuori range vengono limitati a 0–100 %.
4. All'avvio e dopo un reset l'uscita è **spenta**.
5. Nessuna attesa bloccante: il ciclo principale resta libero per gli altri compiti (lettura sonda, regolazione, comunicazione).
6. Il tempo di ciclo è un parametro di configurazione, non una costante sparsa nel codice.

### Scelte di progetto

**PWM software sul contatore del timer.** Il timer hardware conta l'intero ciclo e si riavvia da solo a fine periodo. Una funzione confronta il valore del contatore con la soglia di accensione e decide lo stato dell'uscita. La PWM hardware del timer non viene usata, per due motivi:

- il pin di uscita può essere qualsiasi GPIO, non solo un pin collegato a un canale del timer;
- la logica sta in un modulo puro, testabile senza hardware.

**Doppio buffer sul duty.** Il modulo tiene due valori:

- *duty richiesto*: si può scrivere in qualsiasi momento;
- *duty attivo*: è quello usato per il confronto.

L'interrupt di update del timer, cioè l'overflow che segna l'inizio di un nuovo ciclo, copia il valore richiesto in quello attivo. Così una variazione di potenza non tronca mai un ciclo in corso. Il principio è lo stesso dei registri con preload di un timer, o dell'immagine di processo di un PLC.

**Avvio sicuro.** Il pin parte configurato a livello alto (LED attivo basso, quindi spento) e il duty attivo iniziale è 0 %. Il primo ciclo dopo l'avvio è quindi sempre spento e la potenza richiesta entra in vigore dal ciclo successivo. È voluto: un regolatore di potenza non deve accendere il carico prima che il sistema sia completamente inizializzato.

**Confronto agli estremi.** L'uscita si spegne quando il contatore è maggiore o uguale ai tick di ON (`>=`). Con questo confronto gli estremi sono esatti: allo 0 % l'uscita non si accende nemmeno per un conteggio, al 100 % resta accesa per tutto il ciclo senza buchi.

**Modulo indipendente dall'hardware.** `pwm.c` non conosce né il timer né il pin. Riceve il valore del contatore e restituisce lo stato dell'uscita. Lo smistamento timer → istanza avviene nell'handler dell'interrupt, la scrittura del pin nel `main`. La libreria supporta più istanze (una per timer).

### Base dei tempi

TIM11 è collegato ad APB2. Con prescaler APB2 = 1 il timer riceve 96 MHz.

| Parametro | Valore | Risultato |
|---|---|---|
| PSC | 47999 | 96 MHz / 48000 = 2 kHz → 1 conteggio ogni 0,5 ms |
| ARR | 19999 | 20000 conteggi → ciclo di 10 s |
| Risoluzione della potenza | 1 % | 200 conteggi = 100 ms |

TIM11 è un timer a 16 bit, quindi PSC e ARR devono stare entro 65535. Questi valori lasciano margine anche per cicli più lunghi.

### Interfaccia del modulo PWM

| Funzione | Ruolo |
|---|---|
| `pwm_init` | Inizializza l'istanza con la durata del ciclo in conteggi; duty iniziale 0 % |
| `pwm_set_new_duty` | Imposta il duty richiesto, limitato a 0–100 % |
| `pwm_update_duty` | Copia il duty richiesto in quello attivo; chiamata dall'interrupt di inizio ciclo |
| `pwm_out_ctrl` | Dato il valore del contatore, restituisce lo stato dell'uscita (acceso/spento) |

### Flusso di esecuzione

```
Avvio
 └─ HAL_Init → clock 96 MHz → GPIO (uscita spenta) → TIM11
 └─ pwm_init (duty attivo 0 %)
 └─ avvio timer con interrupt di update
 └─ pwm_set_new_duty (es. 30 %)

Ciclo principale (non bloccante)
 └─ legge il contatore di TIM11
 └─ pwm_out_ctrl → stato dell'uscita
 └─ scrive il pin

Interrupt di update di TIM11 (ogni 10 s)
 └─ pwm_update_duty → il nuovo duty diventa attivo
```

L'istanza PWM è condivisa tra ciclo principale e interrupt, quindi è dichiarata `volatile`.

### Verifica

| # | Criterio | Metodo | Esito |
|---|---|---|---|
| 1 | Con 30 % e ciclo di 10 s il LED è acceso circa 3 s e spento circa 7 s | Misura con cronometro su più cicli | ✅ |
| 2 | Con 0 % sempre spento, con 100 % sempre acceso, senza lampeggi a fine ciclo | Osservazione su più cicli e debugger (valori di contatore e soglia) | ✅ |
| 3 | Un valore fuori range (es. 150 %) viene limitato senza comportamenti anomali | Prova con valore fuori range | ✅ |
| 4 | All'accensione e dopo un reset l'uscita parte spenta | Prova all'accensione senza debugger e con il tasto di reset | ✅ |
| 5 | Nessuna attesa bloccante nel ciclo principale | Analisi del codice e debugger | ✅ |

### Problemi incontrati e soluzioni

- **L'interrupt di update non scattava.** Abilitare l'IRQ nell'NVIC non basta: anche la periferica deve generare la richiesta (bit UIE in `TIMx_DIER`). `HAL_TIM_Base_Start` avvia solo il conteggio. Per avere l'interrupt serve `HAL_TIM_Base_Start_IT`.
- **Lampeggio a inizio ciclo con duty 0 %.** Con il confronto `>` l'uscita si accendeva quando il contatore valeva 0, cioè per un conteggio a ogni inizio ciclo. Il difetto si vedeva solo con il programma in corsa e non passo passo: in debug il timer continua a contare e, quando si arrivava al confronto, il contatore era già avanti. Risolto con il confronto `>=`.
- **Breakpoint e righe sorgente.** Un breakpoint su `while (1)` può essere associato al salto di ritorno in fondo al ciclo, quindi il core si ferma dopo che il corpo è già stato eseguito. Per capire dove si è fermato davvero: vista disassembly e lettura diretta dei registri (`GPIOx->ODR`).
- **Periferiche attive con il core fermo.** A un breakpoint il GPIO mantiene l'ultimo valore scritto e il timer continua a contare, a meno di bloccarlo in debug con `DBGMCU_APB2_FZ`. Con un SSR collegato, un breakpoint in fase ON lascia la resistenza accesa: va tenuto presente nella progettazione della diagnostica e della sicurezza.
- **Comportamento all'avvio sotto debugger.** La sequenza di lancio del debugger produce un breve lampeggio che non compare all'accensione normale. Il comportamento all'avvio viene quindi verificato senza debugger.

### Limiti noti

- Verifica eseguita sul LED di bordo; il collaudo con SSR e resistenza avverrà con l'hardware della Fase 3.
- Senza oscilloscopio o analizzatore logico, la precisione dei tempi è stata verificata con cronometro e debugger, non con una misura strumentale.

---

## Fase 2 — Lettura della temperatura

### Obiettivo

Leggere la temperatura della termocoppia tramite il convertitore MAX31855K, rilevare i guasti della sonda e renderli disponibili al resto del firmware in una forma semplice da interrogare. Il MAX31855 compensa il giunto freddo e converte il segnale sul chip: il microcontrollore deve solo leggere un frame da 32 bit via SPI e decodificarlo.

Lo scopo della fase è verificare la comunicazione con il sensore e ottenere valori plausibili. Le reazioni ai guasti (spegnimento dell'uscita, ripartenza con Start) arriveranno con la regolazione, nella Fase 3.

### Requisiti

1. Leggere temperatura della termocoppia e del giunto freddo dal frame da 32 bit.
2. Rilevare i guasti segnalati dal chip: sonda aperta, corto verso GND, corto verso VCC.
3. Rilevare i guasti che il chip non può segnalare: errore e timeout della comunicazione SPI.
4. Lettura non bloccante: il ciclo principale non resta mai fermo ad aspettare.
5. Rispettare i tempi del datasheet: 200 ms dopo l'accensione prima del primo dato valido, conversione fino a 100 ms.
6. Driver multi-istanza: tutto ciò che riguarda un sensore sta nella sua struttura.

### Configurazione SPI

| Parametro | Valore | Motivo |
|---|---|---|
| Periferica | SPI1, master, full-duplex | Il MAX31855 trasmette soltanto e MOSI non serve, ma come master la modalità in sola ricezione (RXONLY) è sconsigliata |
| Dimensione frame | 16 bit | I 32 bit arrivano come due frame da 16 bit sotto un unico CS basso |
| CPOL / CPHA | 0 / primo fronte | Modo SPI richiesto dal MAX31855 |
| Clock | APB2 96 MHz / 32 = 3 MHz | Sotto il massimo di 5 MHz del MAX31855 |
| CS | GPIO software (PA4) | Fa parte del protocollo del dispositivo, non della periferica SPI |

### Scelte di progetto

**Struttura a istanza.** Ogni sensore è una struttura che contiene il puntatore all'handle SPI, il pin di CS, il buffer dei dati grezzi, le temperature, il tempo dell'ultima lettura, la status word e il contatore delle letture fallite. Le funzioni ricevono un puntatore all'istanza, come gli handle della HAL. Nessuna variabile `static` condivisa tra istanze.

**Tre passi separati.** La lettura è divisa in tre responsabilità:

1. **trasferimento**: CS basso, `HAL_SPI_Receive`, CS alto. È l'unica parte che tocca l'hardware;
2. **decodifica**: dai dati grezzi ricava le due temperature e i flag di guasto della sonda. Non conosce il formato della status word;
3. **aggiornamento dello stato**: un solo punto compone la status word a partire dall'esito della SPI e dai flag di guasto.

Così le regole su come si forma lo stato stanno in un posto solo, e decodifica e stato ricevono i dati come parametri invece di andarseli a prendere.

**Status word a bit.** Come le word di diagnostica dei sensori da campo nel mondo PLC, la status word espone tutto e lascia a chi la usa la decisione su cosa farne.

| Bit | Significato |
|---|---|
| 0–2 | Stato del modulo (valore): IDLE, POWER_UP, READING, ERROR |
| 3 | Errore SPI (`HAL_ERROR`) |
| 4 | Timeout SPI (`HAL_TIMEOUT`) |
| 5 | Guasto della sonda (bit riassuntivo del chip) |
| 6 | Corto verso VCC |
| 7 | Corto verso GND |
| 8 | Sonda aperta |

Con un errore SPI (bit 3 o 4) i bit della sonda non sono affidabili: il frame non è stato letto, quindi il loro contenuto è irrilevante. Chi legge la word deve controllare prima i bit della comunicazione.

**Lettura fallita.** Resta l'ultima temperatura valida e si incrementa un contatore di letture fallite **consecutive**, che si azzera alla prima lettura buona. Lo stato si ripristina da solo alla prima lettura corretta: il blocco dell'uscita fino alla pressione di Start sarà gestito dalla regolazione, non dal driver.

**Campionamento.** La frequenza di lettura la decide l'applicazione (oggi una lettura al secondo nel `main`). Il driver impone solo i vincoli del datasheet: attesa di 200 ms dopo l'accensione (stato POWER_UP) e almeno 100 ms tra due letture. I tempi si confrontano con `HAL_GetTick() - t_last_read`, che resta corretto anche quando il contatore dei millisecondi torna a zero.

**Timeout SPI di 2 ms.** A 3 MHz i 32 bit richiedono circa 10,7 µs. Il timeout della HAL però si conta in tick da 1 ms: la funzione salva il tick di partenza e dichiara il timeout quando la differenza raggiunge il valore impostato. Se il tick scatta subito dopo l'inizio della chiamata, con un timeout di 1 ms il trasferimento potrebbe avere solo pochi microsecondi reali. Con 2 ms il tempo reale garantito è almeno 1 ms.

**Niente `volatile` sulla struttura.** L'istanza del sensore è usata solo dal ciclo principale, nessun interrupt la modifica. `volatile` andrà aggiunto ai soli campi condivisi con un'ISR quando si passerà alla lettura a interrupt o DMA.

### Interfaccia del modulo MAX31855

| Funzione | Ruolo |
|---|---|
| `max31855_init` | Inizializza l'istanza (SPI, CS, timeout); stato iniziale POWER_UP |
| `max31855_read` | Se i tempi lo consentono legge il frame, decodifica e aggiorna lo stato |
| `max31855_get_tcTemperature` | Restituisce l'ultima temperatura valida della termocoppia |
| `max31855_get_jTemperature` | Restituisce l'ultima temperatura valida del giunto freddo |
| `max31855_get_status` | Restituisce la status word |
| `max31855_get_failed_read` | Restituisce il numero di letture fallite consecutive |

### Flusso di esecuzione

```
Avvio
 └─ ... (come Fase 1) → SPI1
 └─ max31855_init (stato POWER_UP)

Ciclo principale (non bloccante)
 └─ ogni MS_READ_FREQ ms (oggi 1 s)
     └─ max31855_read
         ├─ POWER_UP e meno di 200 ms dall'avvio → esce subito
         ├─ meno di 100 ms dall'ultima lettura → nessun trasferimento
         └─ trasferimento → decodifica → aggiornamento dello stato
     └─ get_status, get_failed_read, getter delle temperature
```

### Verifica

| # | Criterio | Metodo | Esito |
|---|---|---|---|
| 1 | La temperatura della termocoppia è coerente con il termostato di casa (entro qualche °C) e segue il riscaldamento e il raffreddamento della sonda | Confronto a temperatura ambiente, sonda scaldata con la mano e lasciata raffreddare | ✅ |
| 2 | Con la sonda scollegata si accendono i bit di sonda aperta e di guasto della sonda | Termocoppia scollegata, lettura della status word | ✅ |
| 3 | Lettura non bloccante, separata in trasferimento, decodifica e aggiornamento dello stato | Analisi del codice | ✅ |
| 4 | Errori SPI (errore e timeout) e contatore delle letture fallite | Da verificare con test sul PC | ⏳ |

### Problemi incontrati e soluzioni

- **Temperatura del giunto freddo errata.** Nel frame i 12 bit del giunto freddo occupano D15–D4: il valore va spostato di 4 bit, non di 2 come la temperatura della termocoppia (D31–D18).
- **Verificare la comunicazione senza strumenti.** Senza analizzatore logico, la correttezza del frame è stata verificata con valori prevedibili: il bit di sonda aperta (in fondo al frame) e la temperatura della termocoppia (in cima) si comportano come previsto, quindi il frame arriva intero e allineato.
- **`volatile` messo dappertutto.** Inizialmente struttura e parametri delle funzioni erano `volatile`. In realtà serve solo per variabili usate da più contesti (main e ISR) o modificate dall'hardware, e non rende atomico nulla. I registri delle periferiche sono già `volatile` nelle definizioni CMSIS (`__IO`).
- **Logica intrecciata con l'hardware.** La prima versione faceva trasferimento, decodifica e stato in un'unica funzione. Separare i tre passi ha reso la logica testabile e pronta per una futura lettura a interrupt o DMA, dove cambierà solo il trasferimento.

### Limiti noti

- Gli errori SPI non sono stati provocati sull'hardware: i rami di errore e il contatore sono da verificare con test sul PC.
- Le funzioni di decodifica e di stato sono `static` (private al modulo): per testarle sul PC va scelto come renderle raggiungibili.

---

## Fasi successive

**Fase 3 — Regolazione.** PID con anti-windup e profilo di cottura a rampa e mantenimento, provato prima contro un modello simulato del forno.

**Fase 4 — Comunicazione.** Modbus RTU slave su USART e RS-485, realizzato con una libreria esistente, verificato con un master simulato da PC (mbpoll, pymodbus).

---

## Riferimenti

- ST RM0383 — Reference manual STM32F411xC/E (RCC, timer TIM9–TIM11, SPI, Debug support)
- ST UM1725 — Description of STM32F4 HAL and low-layer drivers
- Datasheet STM32F411xC/E
- Omega — Principio del controllo a tempo proporzionale
- Analog Devices — Datasheet MAX31855
