# Termoregolatore per forno di cottura — STM32F411

Regolatore di temperatura per un piccolo forno di cottura, basato su microcontrollore STM32F411. Il dispositivo legge la temperatura con una termocoppia e comanda una resistenza tramite relè statico (SSR) con un'uscita a tempo proporzionale.

Oggi lavora in **locale**: porta la temperatura al setpoint con una rampa e poi la mantiene con un PID. Setpoint, rampa e guadagni sono impostati nel codice. Il funzionamento **remoto**, con il setpoint ricevuto da un PLC via Modbus RTU su RS-485, è in previsione.

---

## Stato del progetto

| Fase | Contenuto | Stato |
|---|---|---|
| 1 | Uscita a tempo proporzionale (GPIO + timer) | ✅ Completata |
| 2 | Lettura termocoppia con MAX31855 (SPI) e diagnostica sonda | ✅ Completata |
| 3 | Regolazione PID con anti-windup e rampa sul setpoint | ✅ In funzione, taratura da affinare |
| 4 | Log e comandi via UART | In previsione |
| 5 | Salvataggio dei parametri in flash | In previsione |
| 6 | Watchdog | In previsione |
| 7 | Modbus RTU slave su RS-485 | In previsione |

---

## Hardware

| Componente | Dettaglio |
|---|---|
| Scheda | WeAct "Black Pill" con STM32F411CEU6 (Cortex-M4F, 512 KB flash, 128 KB RAM) |
| Clock | HSE 25 MHz → PLL → SYSCLK 96 MHz |
| Uscita | PB12, attivo alto, verso l'SSR; il LED di bordo su PC13 (attivo basso) ne ripete lo stato |
| Comando SSR | Transistor NPN S8050 lato basso: 1 kΩ in base, pull-down da 10 kΩ, ingresso dell'SSR alimentato a 5 V |
| Potenza | SSR-40 DD, cartuccia riscaldante 24 V 70 W alimentata a 20 V (circa 49 W) |
| Banco di prova | Blocchetto riscaldante V6 con cartuccia e termocoppia |
| Sensore | Modulo MAX31855K + termocoppia tipo K su SPI1: SCK PA5, MISO PA6, CS PA4 (GPIO) |
| Pulsante | PA0 verso GND, con pull-up interno: abilita e disabilita la regolazione |
| Programmazione/debug | ST-Link via SWD |
| In previsione | Transceiver RS-485 |

Il progetto usa solo bassa tensione.

## Ambiente di sviluppo

- STM32CubeMX 6.18 con firmware package STM32Cube FW_F4 V1.28.3 (driver HAL)
- Build con CMake + Ninja e toolchain `arm-none-eabi-gcc`
- VS Code con l'estensione STM32 di ST, debug con ST-Link GDB server
- `printf` in semihosting per seguire le prove dalla console di debug
- Sviluppo su Linux

## Architettura

Il codice è diviso in due livelli:

```
Termoregolatore_CMX/
├── Core/          Codice generato da CubeMX: clock, GPIO, TIM11, SPI1, USART1, DMA, interrupt
├── Drivers/       HAL ST e CMSIS
├── App/
│   ├── Inc/       Interfacce dei moduli applicativi
│   └── Src/       Moduli applicativi (pwm.c, max31855.c, pid.c, utilities.c)
├── CMakeLists.txt
└── Termoregolatore_CMX.ioc   Configurazione CubeMX
```

- **Core** contiene solo configurazione hardware generata da CubeMX. Il codice applicativo sta esclusivamente nei blocchi `USER CODE`, così il progetto si può rigenerare senza perdere modifiche.
- **App** contiene la logica applicativa. I moduli **non accedono direttamente alle periferiche**: ricevono i dati in ingresso (per esempio il valore del contatore) e restituiscono decisioni. Il collegamento con le periferiche avviene in `main.c` e negli interrupt handler. `pid.c` e `utilities.c` usano della HAL solo il tempo di sistema (`HAL_GetTick`). Fa eccezione il driver del MAX31855, che usa direttamente la HAL per SPI e GPIO: anche lì però l'accesso all'hardware è isolato in un solo punto, e la logica (decodifica e stato) sta in funzioni separate che ricevono i dati come parametri.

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

In pratica è una PWM molto lenta, con periodo di secondi invece che di microsecondi. La fase è stata sviluppata e verificata con un ciclo di 10 s, il LED di bordo al posto dell'SSR e una potenza fissa nel codice. Dalla Fase 3 la potenza la fornisce il PID, l'uscita pilota l'SSR e il ciclo è di 100 ms.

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

**Avvio sicuro.** Il pin dell'SSR parte a livello basso e quello del LED a livello alto (attivo basso), quindi entrambi spenti, e il duty attivo iniziale è 0 %. Il primo ciclo dopo l'avvio è quindi sempre spento e la potenza richiesta entra in vigore dal ciclo successivo. È voluto: un regolatore di potenza non deve accendere il carico prima che il sistema sia completamente inizializzato.

**Confronto agli estremi.** L'uscita si spegne quando il contatore è maggiore o uguale ai tick di ON (`>=`). Con questo confronto gli estremi sono esatti: allo 0 % l'uscita non si accende nemmeno per un conteggio, al 100 % resta accesa per tutto il ciclo senza buchi.

**Modulo indipendente dall'hardware.** `pwm.c` non conosce né il timer né il pin. Riceve il valore del contatore e restituisce lo stato dell'uscita. Lo smistamento timer → istanza avviene nell'handler dell'interrupt, la scrittura del pin nel `main`. La libreria supporta più istanze (una per timer).

### Base dei tempi

TIM11 è collegato ad APB2. Con prescaler APB2 = 1 il timer riceve 96 MHz.

| Parametro | Valore | Risultato |
|---|---|---|
| PSC | 959 | 96 MHz / 960 = 100 kHz → 1 conteggio ogni 10 µs |
| ARR | 9999 | 10000 conteggi → ciclo di 100 ms |
| Risoluzione della potenza | 1 % | 100 conteggi = 1 ms |

TIM11 è un timer a 16 bit, quindi PSC e ARR devono stare entro 65535. Nella Fase 1 i valori erano PSC 47999 e ARR 19999, per un ciclo di 10 s.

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

Ciclo principale (non bloccante)
 └─ pwm_set_new_duty con l'uscita del PID
 └─ legge il contatore di TIM11
 └─ pwm_out_ctrl → stato dell'uscita
 └─ scrive il pin

Interrupt di update di TIM11 (ogni 100 ms)
 └─ pwm_update_duty → il nuovo duty diventa attivo
```

L'istanza PWM è condivisa tra ciclo principale e interrupt, quindi è dichiarata `volatile`.

### Verifica

Prove eseguite nella Fase 1, con ciclo di 10 s e LED di bordo.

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

- Le prove della tabella sono state fatte sul LED di bordo. L'uscita è poi stata usata con SSR e resistenza nella Fase 3.
- Senza oscilloscopio o analizzatore logico, la precisione dei tempi è stata verificata con cronometro e debugger, non con una misura strumentale.

---

## Fase 2 — Lettura della temperatura

### Obiettivo

Leggere la temperatura della termocoppia tramite il convertitore MAX31855K, rilevare i guasti della sonda e renderli disponibili al resto del firmware in una forma semplice da interrogare. Il MAX31855 compensa il giunto freddo e converte il segnale sul chip: il microcontrollore deve solo leggere un frame da 32 bit via SPI e decodificarlo.

Lo scopo della fase è verificare la comunicazione con il sensore e ottenere valori plausibili. Le reazioni ai guasti (spegnimento dell'uscita, ripartenza con il pulsante) fanno parte della regolazione, nella Fase 3.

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

**Lettura fallita.** Resta l'ultima temperatura valida e si incrementa un contatore di letture fallite **consecutive**, che si azzera alla prima lettura buona. Anche i bit di errore e di timeout SPI si azzerano alla prima lettura corretta. I bit di guasto della sonda invece, una volta accesi, restano a 1 fino al riavvio della scheda. Lo spegnimento dell'uscita è gestito dalla regolazione, non dal driver.

**Campionamento.** La frequenza di lettura la decide l'applicazione (oggi una lettura ogni 500 ms nel `main`). Il driver impone solo i vincoli del datasheet: attesa di 200 ms dopo l'accensione (stato POWER_UP) e almeno 100 ms tra due letture. I tempi si confrontano con `HAL_GetTick() - t_last_read`, che resta corretto anche quando il contatore dei millisecondi torna a zero.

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
 └─ ogni MS_READ_FREQ ms (oggi 500 ms)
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

## Fase 3 — Regolazione PID

### Obiettivo

Portare il blocchetto alla temperatura impostata e mantenerla, dosando la potenza con l'uscita a tempo proporzionale della Fase 1 a partire dalla temperatura letta nella Fase 2. Il sistema può solo scaldare: non c'è raffreddamento attivo, quindi una sovraelongazione si smaltisce lentamente.

### Scelte di progetto

**PID con tempo di campionamento fisso.** Il modulo è scritto a partire dalla versione finale della serie *Improving the Beginner's PID* di Brett Beauregard. Il calcolo avviene ogni 500 ms e i guadagni Ki e Kd vengono riportati al tempo di campionamento all'inizializzazione. L'uscita va da 0 a 100 % ed è direttamente il duty della PWM.

**Anti-windup.** Il termine integrale è limitato allo stesso intervallo dell'uscita (0–100 %), così non accumula oltre quello che l'attuatore può dare.

**Rampa sul setpoint.** Il PID non insegue subito il setpoint finale, ma un setpoint interno che sale a velocità costante (°C/min) e poi resta fermo per il mantenimento. Alla prima abilitazione dopo l'avvio la rampa parte dalla temperatura misurata. La rampa vale solo in salita: se il setpoint è più basso del valore raggiunto, viene applicato subito.

**Automatico e manuale.** In manuale il PID non calcola e l'uscita è forzata a 0. Al ritorno in automatico l'integrale riparte dal valore dell'uscita, cioè da 0.

**Abilitazione con il pulsante.** All'avvio la regolazione è disabilitata. Il pulsante su PA0 la abilita e la disabilita: durante la taratura permette di scaricare il firmware, seguire la temperatura e far partire ogni prova dallo stesso punto.

**Spegnimento sui guasti.** A ogni lettura il `main` disabilita la regolazione e porta l'uscita a 0 se il modulo sensore non è pronto, se è attivo il bit di guasto della sonda o se ci sono più di 4 letture SPI fallite consecutive. La regolazione non riparte da sola.

### Parametri attuali

| Parametro | Valore |
|---|---|
| Setpoint | 50 °C |
| Rampa | 5 °C/min |
| Kp | 7,0 |
| Ki | 0,001 |
| Kd | 0 (termine derivativo non usato) |
| Tempo di campionamento | 500 ms |

### Interfaccia del modulo PID

| Funzione | Ruolo |
|---|---|
| `pid_init` | Inizializza l'istanza con setpoint, rampa, guadagni, tempo di campionamento e verso dell'azione; parte in manuale |
| `pid_set_init_ramp_val` | Imposta il valore di partenza della rampa |
| `pid_upd_input` | Aggiorna la temperatura misurata |
| `pid_upd_kp`, `pid_upd_ki`, `pid_upd_kd` | Aggiornano i guadagni |
| `pid_upd_sample_time` | Cambia il tempo di campionamento e adatta Ki e Kd |
| `pid_set_output_range` | Imposta i limiti dell'uscita e dell'integrale |
| `pid_set_mode` | Passa da automatico a manuale e viceversa |
| `pid_set_output` | Imposta l'uscita, solo in manuale |
| `pid_get_first_start`, `pid_set_first_start` | Leggono e scrivono il flag di prima abilitazione |
| `pid_compute` | Se è passato il tempo di campionamento, aggiorna la rampa e calcola l'uscita |
| `pid_get_output` | Restituisce l'uscita in % |

### Flusso di esecuzione

```
Ciclo principale (non bloccante)
 └─ ogni 200 ms: lettura del pulsante → abilita/disabilita
 └─ ogni 500 ms: lettura del sensore
     ├─ guasto → regolazione disabilitata
     └─ lettura valida → pid_upd_input
 └─ disabilitata → manuale, uscita 0 %
    abilitata    → automatico (alla prima abilitazione la rampa parte dalla temperatura misurata)
 └─ pid_compute (calcola ogni 500 ms)
 └─ pwm_set_new_duty → pwm_out_ctrl → PB12 e LED
```

### Verifica

Prove sul blocchetto riscaldante, all'aria aperta, seguite dalla console di debug.

| # | Prova | Risultato |
|---|---|---|
| 1 | Setpoint 30 °C, senza rampa (Kp 5, Ki 0,1) | Al primo riscaldamento la temperatura arriva a 50–60 °C, poi oscilla di 2–5 °C |
| 2 | Con la rampa, salto di circa 10 °C | Oscillazione tra 0,5 e 0,75 °C, anche al primo riscaldamento |
| 3 | Setpoint 50 °C, rampa 3 °C/min, Kp 5, Ki 0,05 | Dopo il setpoint scende fino a 46 °C |
| 4 | Setpoint 50 °C, rampa 3 °C/min, Kp 2,5, Ki 0,01 | Massimo circa 53 °C, minimo circa 45 °C |

L'obiettivo di taratura è restare entro ±3 °C a regime, con una sovraelongazione contenuta. La taratura attuale è considerata sufficiente per proseguire e verrà affinata quando la UART permetterà di cambiare i parametri senza riscaricare il firmware.

### Problemi incontrati e soluzioni

- **L'SSR non conduceva.** Con il comando a 3,3 V il LED dell'SSR si accendeva, ma l'uscita restava aperta. Risolto portando l'ingresso a 5 V con un transistor NPN lato basso pilotato da PB12.
- **Forte sovraelongazione al primo riscaldamento.** La temperatura continuava a salire con l'uscita già a 0, per il calore accumulato nella cartuccia. Risolto con la rampa sul setpoint.
- **Programma bloccato con `printf`.** In semihosting ogni stampa ferma la CPU finché il PC non risponde. Una stampa a ogni giro del ciclo principale lo bloccava: ora si stampa solo insieme alla lettura del sensore, ogni 500 ms.

### Limiti noti

- La taratura è da affinare e i risultati con i parametri attuali non sono ancora riportati qui.
- La rampa porta a un solo setpoint: non c'è un profilo a più passi con tempi di mantenimento.
- Setpoint, rampa e guadagni si cambiano solo nel codice.
- Il firmware usa il semihosting, quindi va avviato con il debugger collegato.
- La sicurezza è solo software: se il programma si blocca con l'uscita accesa, la resistenza resta alimentata. Il banco va usato solo in presenza.

---

## In previsione

Il progetto è in pausa e riprenderà da queste parti, non ancora realizzate.

| Parte | Contenuto | Stato |
|---|---|---|
| **UART** | Log continuo verso il PC (trasmissione in DMA) e comandi per cambiare i parametri al volo (ricezione a interrupt). USART1 è già configurata in CubeMX su PA9/PA10, il codice applicativo non è ancora scritto | In previsione |
| **Flash** | Salvataggio dei parametri nella flash interna, per mantenerli allo spegnimento | In previsione |
| **Watchdog** | Riavvio automatico se il programma si blocca | In previsione |
| **Modbus RTU** | Slave su RS-485 per ricevere il setpoint da un PLC, realizzato con una libreria esistente e verificato con un master simulato da PC | In previsione |

---

## Riferimenti

- ST RM0383 — Reference manual STM32F411xC/E (RCC, timer TIM9–TIM11, SPI, Debug support)
- ST UM1725 — Description of STM32F4 HAL and low-layer drivers
- Datasheet STM32F411xC/E
- Brett Beauregard — *Improving the Beginner's PID* (brettbeauregard.com, 2011)
- Omega — Principio del controllo a tempo proporzionale
- Analog Devices — Datasheet MAX31855
