# Cambiare il programma

## 15. Dai un ticket a un agente

A volte passo più tempo a riportare un agente di programmazione al modo in cui voglio che funzioni il progetto di quanto ne passi sulla modifica originale. L'agente può trovare diversi modi per aggiungere l'annullamento. Quasi tutti sembreranno credibili se il ticket dice solo «aggiungi l'annullamento». A questo punto la parte interessante della richiesta è una decisione precisa sui lavori già partiti.

Questo è il ticket che gli darei.

> Consenti di annullare un lavoro di anteprima in esecuzione prima che il risultato venga confermato. Un lavoro completato conserva il suo risultato. Dimmi quali transizioni cambiano, quale comportamento va testato e cosa succede se l'annullamento arriva dopo la scrittura del risultato. Chiedi prima di cambiare le regole di ripristino su disco.

Apri prima [il codice dei lavori](../../examples/preview/src/jobs.fn). Dà all'agente un posto dove trovare la regola. Una transizione e un nuovo test sono facili da discutere in un diff. La parte difficile è ciò che deve succedere al momento della conferma, ed è anche la parte che mi aspetto di discutere con una persona. Il compilatore può controllare che la transizione punti a uno stato reale. Un test e una regola precisa ci permettono di decidere se il file compare quando l'annullamento arriva mentre si scrive il risultato.

Per un primo passaggio, fai leggere i sorgenti al tuo agente e fagli produrre il diff proposto e il test. Per un secondo passaggio, rendi disponibile l'MCP dell'SDK e fagli controllare le modifiche proposte usando la reference e la diagnostica dell'SDK. [La guida agli agenti](https://lang.foundation/coding-agents.html) copre l'integrazione con i client. Il [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md) dà allo strumento regole che può consultare quando gli servono. Tieni uguali il ticket e le versioni di partenza se vuoi confrontare i due passaggi.

Leggi tu il diff. Io guardo prima l'ambito della modifica. La patch ha introdotto un altro modo di decidere in quale stato sia il lavoro? Poi guardo cosa mettono davvero sotto pressione i test. Un test che annulla un lavoro in coda può passare senza arrivare mai a un lavoro in esecuzione. Chiedi il risultato e l'ordine esatto degli eventi provato.

Ho scritto di voler usare gli strumenti per togliermi di mano il lavoro ripetitivo e di vincolarli a SDK che conosco. È a questo che serve l'esercizio. Una parte maggiore delle decisioni dovrebbe stare dove un agente può leggerle e usarle. Quelle che mancano ancora meritano una discussione prima che uno di noi cominci a modificare file.

[Sì, uso l'intelligenza artificiale](https://bromb.in/blog/yes-i-use-artificial-intelligence/) · [Più mani, stessa testa](https://bromb.in/blog/more-hands-same-head/)

## 16. Seguire una funzione fino all'eseguibile

Quando scrivi un compilatore viene voglia di cominciare a raccontarlo elencando gli strumenti che usa. Preferisco partire da una riga di cui conosciamo entrambi il comportamento. In [questo checkpoint](../../examples/checkpoints/16-checked-add.fn), `advanced` incrementa un `i32`. Se cambi chi lo chiama in modo che gli passi il più grande `i32`, il risultato non deve ricominciare silenziosamente dall'altro estremo dell'intervallo.

Il front end risolve i tipi e controlla le regole del sorgente. Abbassa il programma a Foundation IR, o FIR. FIR è la rappresentazione tipizzata propria del compilatore. Entrambi i generatori di codice la consumano. Contiene abbastanza informazioni perché possano implementare la stessa operazione controllata e segnalare lo stesso errore a livello di linguaggio, anche se i file generati hanno un aspetto diverso.

```sh
foundationc emit-llvm checkpoints/16-checked-add.fn -o add.ll
foundationc emit-c checkpoints/16-checked-add.fn -o add.c
grep 'with.overflow' add.ll
```

Apri la funzione corrispondente anche nell'output C. Cerca il risultato normale e il ramo che gestisce l'overflow. Il risultato LLVM è LLVM IR. LLVM lo trasforma nel codice per il target. Quando scegli il backend C11, il compilatore scrive sorgente C e il compilatore C configurato lo costruisce. Entrambe le scelte ci permettono di costruire un eseguibile nativo. Puoi passare `--backend c` a `build`, `run` e `test` quando vuoi esercitare quel percorso.

Foundation IR è un confine interno, quindi leggerei i sorgenti del compilatore per vedere come viene rappresentata un'operazione specifica. I file emessi `.ll` e `.c` sono punti comodi che il lettore può ispezionare con l'SDK rilasciato. Entrambi vengono dopo FIR. Se guardi solo l'output LLVM è facile perdere la parte del lavoro che è specifica di Foundation.

Il secondo backend ci dà un altro modo di mettere alla prova un'assunzione. Se l'addizione controllata si interrompe con un errore in un eseguibile e restituisce un valore nell'altro, c'è un bug da indagare. La domanda interessante è in quale passaggio si è persa l'informazione mantenuta dall'altro.

[Implementazione del compilatore](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)

## 17. Quando Foundation ha compilato sé stesso

A un certo punto il compilatore è diventato un programma che potevamo costruire con l'SDK Foundation precedente. C'è una circolarità soddisfacente quando hai già l'eseguibile sulla macchina, ma per costruire il primo eseguibile serve comunque un compilatore di partenza. In Foundation 1.2.0 l'SDK distribuisce il compilatore scritto in Foundation. Il repository ha ancora l'implementazione C++ stage0 per un bootstrap a freddo e per i confronti nella suite di test.

Questo è il percorso di build normale dai [sorgenti della 1.2.0](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0). Eseguilo nel checkout del compilatore, con le dipendenze di sviluppo elencate nel suo README.

```sh
cmake --preset dev
cmake --build --preset dev --target foundation_selfhost_bootstrap
./build/dev/foundationc-selfhost version
```

La build può usare come compilatore di partenza quello della precedente release minore. Emette C per la prima generazione Foundation e quel compilatore emette la generazione successiva. La seconda generazione ne emette una terza. La build confronta byte per byte il C generato da queste ultime due generazioni. Il confronto esclude il sorgente emesso dal compilatore iniziale. La domanda è se il compilatore abbia raggiunto lo stesso risultato quando viene costruito di nuovo usando sé stesso.

Se vuoi esaminare una partenza a freddo, configura con `-DFOUNDATION_COLD_BOOTSTRAP=ON` in una directory di build separata. Quel percorso parte dall'implementazione del compilatore C++ nel repository invece che dal precedente SDK installato. Richiede la toolchain di sviluppo. Vale la pena conservare entrambi i percorsi perché rispondono a domande diverse su cosa possa costruire cosa.

Un piccolo esercizio per contribuire è seguire un programma rifiutato. Prendi il checkpoint sull'uso dopo il trasferimento del capitolo 7, lancia `foundationc check`, poi trova nel repository il caso di test corrispondente sull'ownership. Trova la diagnostica nei sorgenti self-hosted e cambia localmente qualche parola. Ricompila, prova lo stesso file col compilatore che hai appena costruito e cerca il nuovo messaggio e lo stesso rifiuto. Ripristina la modifica quando hai finito. Quando puoi ripetere l'osservazione, sai quale test dovresti aggiornare per una modifica vera.

Torno ancora a quella dichiarazione nel vecchio handler Go. Cercavo di lasciare l'informazione che faceva funzionare l'applicazione in un posto dove potessi rivederla. Il compilatore è diventato un lavoro molto più grande di quelle prime librerie e posso fargli domande a cui quelle librerie non avrebbero mai potuto rispondere. Quella a cui tengo di più è ancora la stessa. Ho cambiato questa cosa. Che cosa significa la modifica per il resto del mio programma?

[Release Foundation 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) · [Implementazione del bootstrap](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md#bootstrap)
