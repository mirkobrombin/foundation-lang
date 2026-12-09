# Scrivere Foundation

## 5. Il primo eseguibile

Installare [Foundation SDK 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) e aggiungere la sua directory `bin` al `PATH`. I comandi seguenti usano una shell POSIX dalla directory `examples` del libro (su Windows adattare sintassi di shell e percorsi in PowerShell).

```sh
foundationc version
foundationc run checkpoints/05-hello.fn
```

In [05-hello.fn](../examples/checkpoints/05-hello.fn), `main` ha tipo di ritorno `i32` e la sua espressione finale diventa il codice di uscita del processo. Sostituendo `0` con `1` lo stdout resta invariato mentre la shell riceve un codice di uscita diverso da zero.

L'esempio guida dei capitoli 5–14 è una CLI di anteprima documenti che estrae la prima riga di un file UTF-8 di dimensione limitata. L'estrazione della prima riga è verificabile a colpo d'occhio anche con caratteri UTF-8 multi-byte, ed estendendo la CLI con una coda su disco e task worker emergono confini reali di errore e cancellazione.

[05-first-preview.fn](../examples/checkpoints/05-first-preview.fn) legge un nome file dagli argomenti e ne stampa la prima riga:

```sh
printf 'Build notes\nThe full document starts here.\n' > notes.txt
foundationc run checkpoints/05-first-preview.fn -- notes.txt
```

`--` separa i flag di `foundationc` dagli argomenti passati al programma. Il programma verifica prima il numero di argomenti ed esce con stato diverso da zero se manca il percorso, così che gli script chiamanti rilevino l'errore d'uso.

Il programma importa tre pacchetti della libreria standard: `std.fs` per la lettura file, `std.text` per il taglio delle stringhe e `std.io` per la diagnostica. Rimuovendo un import qualsiasi, `foundationc check checkpoints/05-first-preview.fn` rifiuta il simbolo mancante in compilazione.

## 6. Gestione tipizzata degli errori

Eseguendo la prima versione con un percorso inesistente, byte UTF-8 non validi o un file oltre il limite si ottiene solo un errore generico.

In [06-errors.fn](../examples/checkpoints/06-errors.fn), il lettore restituisce `Result<String, fs.HostError>`. Separare la lettura file dalla presentazione dell'errore consente al lettore di esporre cause strutturate e alla CLI di formattare il messaggio con il nome del file e scegliere l'exit code.

```sh
foundationc run checkpoints/06-errors.fn -- missing.txt
printf '\377\n' > bad.txt
foundationc run checkpoints/06-errors.fn -- bad.txt
```

`else error` lega il payload dell'errore per un ritorno anticipato. Un `match` sulle varianti gestisce esplicitamente i casi azionabili (file mancante, UTF-8 non valido, superamento limite) e mappa gli errori OS inattesi in un ramo di fallback.

I limiti di dimensione e gli offset di `text.Find` lavorano in byte anziché in code point. `text.Find` restituisce l'offset in byte esatto del newline atteso da `text.Slice`, evitando tagli dentro sequenze UTF-8 multi-byte.

## 7. Ownership esplicita

Passando buffer tra funzioni o code di worker, l'ambiguità su chi possa ancora leggere, mutare o liberare un valore introduce bug difficili da tracciare.

In [07-ownership.fn](../examples/checkpoints/07-ownership.fn), i modificatori di parametro rendono esplicita l'ownership sia nella firma che nel punto di chiamata:

- parametro semplice: prestito in sola lettura
- parametro `&`: prestito mutabile esclusivo
- parametro `$` (`finish($line)`): trasferimento di ownership (move)

```sh
foundationc run checkpoints/07-ownership.fn
foundationc check checkpoints/07-use-after-move.fn
```

[07-use-after-move.fn](../examples/checkpoints/07-use-after-move.fn) prova a leggere un binding dopo averlo trasferito con `$`, e `foundationc check` lo rifiuta staticamente. Quando servono due proprietari indipendenti (ad esempio mantenere gli argomenti CLI passando un percorso a un worker), `text.Copy` rende esplicita l'allocazione.

## 8. Macchine a stati

Un job di anteprima attraversa cinque stati: `Queued`, `Running`, `Finished`, `Failed` e `Cancelled`. Annullare un job già terminato non deve scartarne il risultato; dichiarare le transizioni consentite in una `state_machine` concentra quella regola in un unico punto verificato:

```foundation
state_machine Work {
    state Queued
    state Running
    state Finished
    state Failed
    state Cancelled

    on Start from Queued to Running
    on Finish from Running to Finished
    on Fail from Running to Failed
    on Cancel from Queued to Cancelled
}
```

[08-state.fn](../examples/checkpoints/08-state.fn) tenta di annullare un job dopo la transizione a `Running`, ed `emit-fsm` esporta il grafo verificato:

```sh
foundationc run checkpoints/08-state.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
cat work.mmd
```

Le dichiarazioni di stato vengono controllate in due fasi distinte:

- **Compile time:** un riferimento a uno stato non dichiarato fallisce la compilazione.
- **Runtime:** un evento incompatibile con lo stato corrente (come `Cancel` su `Running`) restituisce un errore tipizzato.

Poiché il diagramma Mermaid viene emesso direttamente dalla dichiarazione compilata, la documentazione del flusso resta allineata al codice.

## 9. Estrazione di un pacchetto libreria

Tenere l'estrazione dell'anteprima dentro il binario CLI accoppia la logica sulle stringhe all'I/O su file e ai codici di uscita. Estrarre il renderer in un pacchetto separato consente test su stringhe in memoria e riuso da parte dei worker concorrenti.

[preview.fn](../examples/render/src/preview.fn) espone la funzione pura di rendering che restituisce una stringa o un errore di intervallo. Il suo [manifest](../examples/render/foundation.package) definisce la libreria, mentre il [manifest della CLI](../examples/preview/foundation.package) la dichiara come dipendenza locale.

```sh
foundationc package resolve preview
foundationc package check render
foundationc check preview
```

`package resolve` registra la dipendenza risolta in `foundation.lock`. `package check` valida un pacchetto libreria privo di `main` e `check` valida la CLI a valle. Modificando la libreria occorre rieseguire `package resolve` sul pacchetto dipendente quando il lock risulta obsoleto.

I test unitari mettono subito in evidenza un caso limite: un input che inizia con newline produce una prima riga vuota sotto la regola attuale. Decidere se saltare le righe vuote iniziali resta una scelta localizzata dentro `render`, indipendente dalla gestione dei file.
