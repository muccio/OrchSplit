# OrchSplit — Manuale Utente

**OrchSplit** è un plugin MIDI cross-DAW (VST3, AU, Standalone) scritto in C++20 con JUCE 8, progettato per orchestrare, separare automaticamente le voci (*voice-splitting*) e instradare tracce MIDI verso fino a 64 slot di destinazione.

---

## 1. Installazione e Formati

Durante la compilazione su macOS (`COPY_PLUGIN_AFTER_BUILD TRUE`), i binari vengono copiati automaticamente nelle cartelle di sistema:

- **VST3**: `~/Library/Audio/Plug-Ins/VST3/OrchSplit.vst3`
- **AU (Logic Pro)**: `~/Library/Audio/Plug-Ins/Components/OrchSplit.component`
- **Standalone**: `build/OrchSplit_artefacts/Release/Standalone/OrchSplit.app`

> **Nota**: Il plugin espone un bus di uscita stereo silenzioso (`IS_SYNTH TRUE`, `NEEDS_MIDI_INPUT TRUE`, `PRODUCES_MIDI_OUTPUT TRUE`) per garantire la massima compatibilità con Cubase, Logic Pro, REAPER e Ableton Live.

---

## 2. Barra degli Strumenti (Toolbar)

| Controllo | Funzione |
| :--- | :--- |
| **Capture** | Arma la cattura MIDI live: quando la transport della DAW è in play, registra le note in ingresso con timing agganciato al PPQ dell'host. |
| **Import .mid** | Apre il selettore file per importare un file Standard MIDI (Type 0 o Type 1). È anche possibile trascinare un `.mid` direttamente sul Piano Roll. |
| **Auto-Split** | Esegue il *voice-splitting* automatico sulle note selezionate (oppure su tutte le note se nessuna è selezionata), distribuendo gli accordi/note sovrapposte dall'alto verso il basso sugli slot non silenziati. |
| **V1..V16 + Sel Voice** | Seleziona tramite menu a tendina e pulsante (o `Alt + 1..9`) la 1ª, 2ª, 3ª... N-esima voce a partire dall'alto in ogni accordo/gruppo. |
| **Virtual MIDI** | Seleziona la modalità di uscita Virtual MIDI (macOS/Linux): `Off`, `Single` (porta unica `OrchSplit Out`, canali 1–16) o `Per-Slot` (crea porte dedicate `OrchSplit - <NomeSlot>`). Su Windows la creazione porte virtuali è disabilitata. |
| **Drag All .mid** | Trascina questo pulsante direttamente su una traccia della DAW per esportare un file MIDI **Type 1** con una traccia separata per ogni slot non vuoto. |
| **Clear** | Cancella tutte le note dal Piano Roll. |
| **H- / H+** | Zoom orizzontale (asse temporale, range `4`–`960` px/beat). |
| **V- / V+** | Zoom verticale (altezza delle righe delle note, range `6`–`48` px). |

---

## 3. Piano Roll

- **Import Drag & Drop**: trascina qualsiasi file `.mid` o `.midi` sul Piano Roll per importarlo. I tick SMF vengono convertiti direttamente in beat PPQ per rimanere sincronizzati alla tempo map della DAW.
- **Playhead live**: la linea rossa verticale segue in tempo reale la posizione PPQ della DAW.
- **Nomi delle note**: quando lo zoom lo consente (`>= 24 × 11 px`), il nome della nota (`C4`, `F#3`, ecc.) viene mostrato all'interno del rettangolo MIDI con contrasto automatico.
- **Selezione**:
  - **Click** su una nota: seleziona solo quella nota.
  - **Cmd/Ctrl + Click**: aggiunge o rimuove la nota dalla selezione.
  - **Click + trascinamento** su area vuota: selezione a rettangolo (*marquee*).
  - **Ctrl + trascinamento**: selezione a pennello delle note sotto al puntatore (`Ctrl + Shift + trascinamento` per deselezionare).
  - **Click sui tasti a sinistra**: seleziona tutte le note di quell'altezza (`Cmd/Ctrl + Click` per aggiungere/togliere).
- **Navigazione e Zoom**:
  - **Rotellina**: scorrimento verticale (`Shift + rotellina` o trackpad orizzontale per scorrere nel tempo).
  - **Cmd/Ctrl + rotellina**: zoom orizzontale ancorato al cursore.
  - **Alt/Option + rotellina** (oppure `Cmd/Ctrl + Shift + rotellina`): zoom verticale ancorato al cursore.

---

## 4. Pannello Destro: Slot di Destinazione

Di default sono presenti **16 slot** (canali MIDI `1–16`). Puoi aggiungerne fino a **64** o eliminarli dinamicamente.

### Assegnazione delle note
- **Click su una riga slot**: assegna le note selezionate in modo esclusivo a quello slot.
- **Shift + Click su una riga slot**: attiva/disattiva lo slot nella `slotMask` delle note selezionate (permette il *layering* su più strumenti contemporaneamente; le note layered mostrano bande di colore sovrapposte).

### Controlli per singolo slot
- **`:::` (Maniglia di trascinamento)**: trascina nella DAW per esportare un file MIDI **Type 0** (`960 TPQN`) con le sole note di quello slot (applicando trasposizione e canale MIDI).
- **Rettangolo colore**: clicca per aprire il selettore colore (`ColourSelector`) e personalizzare il colore dello slot.
- **Nome slot**: doppio click per rinominare lo slot.
- **Ch (1–16)**: canale MIDI di uscita.
- **Transpose (-24..+24 st)**: trasposizione in semitoni applicata sia in tempo reale che all'export `.mid`.
- **M / S**: Mute e Solo (con gestione automatica di *All Notes Off* / Note-Off per evitare note incastrate).
- **Badge numerico**: numero di note assegnate allo slot.
- **`×`**: elimina lo slot (riallineando le maschere delle note; rimane sempre almeno 1 slot).
- **`+ Add`** (in alto a destra): aggiunge un nuovo slot (fino a 64).

---

## 5. Scorciatoie da Tastiera

| Tasto | Azione |
| :--- | :--- |
| `1` – `9` | Assegna le note selezionate esclusivamente allo slot 1–9 |
| `Shift + 1` – `9` | Attiva/disattiva (*layer*) lo slot 1–9 sulle note selezionate |
| `0` | Rimuove l'assegnazione di slot dalle note selezionate |
| `Cmd/Ctrl + A` | Seleziona tutte le note |
| `Backspace` / `Delete` | Elimina le note selezionate |

---

## 6. Compilazione da Sorgente

Requisiti: **CMake >= 3.22**, **C++20**, **JUCE 8** (scaricato automaticamente via `FetchContent` se `JUCE_DIR` non è impostato).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Gli artefatti verranno generati in `build/OrchSplit_artefacts/Release/`.
