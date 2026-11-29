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
| 2 | Lettura termocoppia con MAX31855 (SPI) e diagnostica sonda | ⏳ Prossima |
| 3 | Regolazione PID con anti-windup e profilo rampa/mantenimento | Da fare |
| 4 | Modbus RTU slave su USART + RS-485 | Da fare |

---

## Hardware

| Componente | Dettaglio |
|---|---|
| Scheda | WeAct "Black Pill" con STM32F411CEU6 (Cortex-M4F, 512 KB flash, 128 KB RAM) |
| Clock | HSE 25 MHz → PLL → SYSCLK 96 MHz |
| Uscita (Fase 1) | LED di bordo su PC13, attivo basso |
| Programmazione/debug | ST-Link via SWD |
| Previsti | Modulo MAX31855K + termocoppia tipo K, SSR, resistenza 12 V, transceiver RS-485 |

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
├── Core/          Codice generato da CubeMX: clock, GPIO, TIM11, interrupt
├── Drivers/       HAL ST e CMSIS
├── App/
│   ├── Inc/       Interfacce dei moduli applicativi
│   └── Src/       Moduli applicativi (pwm.c)
├── CMakeLists.txt
└── Termoregolatore_CMX.ioc   Configurazione CubeMX
```

- **Core** contiene solo configurazione hardware generata da CubeMX. Il codice applicativo sta esclusivamente nei blocchi `USER CODE`, così il progetto si può rigenerare senza perdere modifiche.
- **App** contiene la logica applicativa. I moduli **non dipendono dall'hardware**: ricevono i dati in ingresso (per esempio il valore del contatore) e restituiscono decisioni. Il collegamento con le periferiche avviene in `main.c` e negli interrupt handler.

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

## Fasi successive

**Fase 2 — Lettura della temperatura.** Termocoppia tipo K con convertitore MAX31855K su SPI: il chip compensa il giunto freddo e rileva i guasti della sonda (sonda aperta, corto verso GND, corto verso VCC). Il driver è diviso in una funzione pura di decodifica dei 32 bit, testabile su PC, e una funzione di lettura che gestisce CS e SPI.

**Fase 3 — Regolazione.** PID con anti-windup e profilo di cottura a rampa e mantenimento, provato prima contro un modello simulato del forno.

**Fase 4 — Comunicazione.** Stack Modbus RTU slave scritto da zero sopra la USART, su RS-485, verificato con un master simulato da PC (mbpoll, pymodbus).

---

## Riferimenti

- ST RM0383 — Reference manual STM32F411xC/E (RCC, timer TIM9–TIM11, Debug support)
- ST UM1725 — Description of STM32F4 HAL and low-layer drivers
- Datasheet STM32F411xC/E
- Omega — Principio del controllo a tempo proporzionale
- Analog Devices — Datasheet MAX31855
