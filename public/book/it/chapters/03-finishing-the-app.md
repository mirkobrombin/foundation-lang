# Finire l'applicazione

## 10. Worker concorrenti

Per elaborare più documenti in una singola esecuzione, [main.fn](../examples/preview/src/main.fn) avvia task worker indipendenti passando a ciascuno un percorso di output con trasferimento di ownership su un canale tipizzato di capacità 1. Ogni worker legge il proprio `.pending` su disco, esegue il renderer e termina con uno stato raccolto dal padre tramite l'handle del task.

```sh
foundationc package resolve preview
foundationc build preview -o preview-cli
printf 'One\nThe rest of the first file.\n' > one.txt
printf 'Two\nThe rest of the second file.\n' > two.txt
./preview-cli submit one.txt one.preview
./preview-cli submit two.txt two.preview
./preview-cli run one.preview two.preview
cat one.preview; printf '\n'
cat two.preview; printf '\n'
```

Il processo padre attende tutti gli handle anche se un worker fallisce, restituendo un codice d'uscita diverso da zero solo dopo che tutti i task avviati sono terminati, evitando che i chiamanti ispezionino risultati parziali.

Prima di avviare i worker, la CLI canonicalizza tutti i percorsi in attesa e rifiuta riferimenti duplicati allo stesso job nella medesima esecuzione. (Il coordinamento tra processi diversi richiederebbe lock esterni su file o un processo coda centralizzato.)

## 11. Servizi e grafi delle dipendenze

Usare il renderer come semplice funzione importata è sufficiente quando l'implementazione è stateless e fissa. Quando invece richiede un ciclo di vita proprio o sostituzioni nei test, Foundation lo modella come `service`.

[11-services.fn](../examples/checkpoints/11-services.fn) definisce un servizio `Renderer` con costruttore, lo inietta in una route ed emette il piano applicativo risolto senza avviare un server HTTP:

```sh
foundationc check checkpoints/11-services.fn
foundationc emit-app-plan checkpoints/11-services.fn -o services.json
foundationc emit-app-plan checkpoints/11-missing-provider.fn -o missing.json
```

`11-missing-provider.fn` mantiene intatti firma della route e struct `Renderer` rimuovendo l'annotazione di provider del servizio. Il type checking della struct passa, ma `emit-app-plan` rifiuta la build perché nel grafo applicativo manca il provider per il parametro iniettato, intercettando in compilazione la stessa classe di errori vista nel capitolo 3.

## 12. Ripristino da crash

`submit` scrive una copia limitata dell'input in un file `.pending` così che modifiche successive al file sorgente non alterino un job già accodato.

Poiché scrivere il file finale `.preview` e rimuovere `.pending` sono due operazioni distinte su filesystem, un'interruzione tra le due lascia entrambi i file su disco. Questo stato si può riprodurre direttamente:

```sh
printf 'Original\nMore text\n' > retry.txt
./preview-cli submit retry.txt retry.preview
printf 'Original' > retry.preview
./preview-cli run retry.preview
test ! -e retry.preview.pending
```

Quando `.preview` esiste già, il worker confronta i suoi byte con l'output deterministico calcolato da `.pending`:

- **Byte identici:** completa il cleanup rimuovendo `.pending`.
- **Byte diversi:** fallisce lasciando intatti entrambi i file per evitare sovrascritture silenziose di dati non correlati.

Output puri e deterministici consentono verifiche di idempotenza byte per byte; operazioni con effetti collaterali esterni (pagamenti, email, RPC) richiedono invece un protocollo dedicato con la controparte anche a parità di grafo degli stati. La sostituzione atomica protegge i singoli file da scritture troncate sotto accesso singolo, non garantisce transazioni multi-file né lock multi-processo.

## 13. Confine ABI C

Integrando librerie native esistenti, ownership e limiti dei buffer vanno definiti esplicitamente sul confine FFI.

[13-native.fn](../examples/checkpoints/13-native.fn) richiama una [funzione C minimale](../examples/checkpoints/13-native.c) che cerca il newline in un array di byte restituendone l'offset:

```sh
foundationc run checkpoints/13-native.fn --native checkpoints/13-native.c
```

Foundation passa a C puntatore e lunghezza per la durata della chiamata senza trasferire ownership né consentire ritenzione del puntatore. Al ritorno, le operazioni sicure sulle stringhe validano l'offset rispetto ai confini UTF-8 prima di tagliare `café`.

Il commento `SAFETY` documenta l'invariante manuale non verificabile dal compilatore oltre il confine C: il ciclo deve restare strettamente in `[0, len)`. I test su input campione non sostituiscono la verifica del codice C.

## 14. Packaging e compatibilità

Compilare fuori dall'albero dei sorgenti verifica che l'eseguibile non dipenda dai percorsi del repository:

```sh
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
foundationc build preview --backend c -o preview-cli-c
```

Eseguire entrambi i binari (backend LLVM e C11) da una directory separata su casi di successo, input mancante e job annullato (sequenza completa in [examples/README.md](../examples/README.md)). Codici d'uscita distinti permettono agli script chiamanti di separare errori di invocazione da fallimenti del job.

Aggiornare il binario mentre restano job `.pending` in coda mette in luce anche la compatibilità di formato: se la nuova versione cambia le regole di output (ad esempio saltando una prima riga vuota) mentre un worker precedente aveva già scritto il risultato prima di interrompersi, il ripristino rileva un conflitto di byte. Gestire gli aggiornamenti richiede versionare il formato pending, svuotare le code prima dell'upgrade o migrare insieme snapshot e output atteso.
