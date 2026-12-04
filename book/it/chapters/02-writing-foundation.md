# Scrivere Foundation

## 5. Il primo eseguibile

Installa il [Foundation SDK 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) per il tuo sistema e aggiungi la sua directory `bin` al PATH. Questa edizione usa quella release per gli esempi. Le sessioni al terminale usano una shell POSIX e partono dalla directory `examples` del libro, salvo diversa indicazione nel capitolo. Su Windows puoi usare l'SDK da PowerShell e adattare i comandi della shell e quelli per i file.

```sh
foundationc version
foundationc run checkpoints/05-hello.fn
```

Apri [il sorgente](../../examples/checkpoints/05-hello.fn). Il programma stampa una riga e termina con uno zero. Lo zero torna alla shell come codice d'uscita del processo. `i32` è il tipo restituito da `main` e l'espressione finale fornisce il valore automaticamente. Prova a cambiare lo zero in un uno in una copia e rieseguila. Il testo resta lo stesso e la shell vede un codice d'uscita diverso. Questo fatto sta per diventare più utile del testo.

L'applicazione che costruiremo fa anteprime di documenti. In questo libro un'anteprima è la prima riga di un file di testo UTF-8. Ho scelto quella regola perché basta guardare un file per capire se il risultato è giusto, anche quando il file contiene caratteri che occupano più di un byte. Ci lascia anche un'applicazione vera da modificare. Con una manciata di file può essere una CLI. Con una coda ha del lavoro che può fallire o essere annullato. Poi possiamo fermarla a metà e vedere quanta parte di quello che credevamo fosse stato era soltanto una variabile locale.

[Il programma successivo](../../examples/checkpoints/05-first-preview.fn) legge il nome di un file in ingresso, trova la prima riga e la stampa.

```sh
printf 'Build notes\nThe full document starts here.\n' > notes.txt
foundationc run checkpoints/05-first-preview.fn -- notes.txt
```

Il `--` separa le opzioni di `foundationc` dagli argomenti del programma eseguito. La sua slice degli argomenti vede `notes.txt` come primo elemento. Controlliamo il numero di argomenti prima di provare a leggere quell'elemento. Un argomento mancante è un errore d'uso e uno script che chiama il nostro comando può usare il codice d'uscita per reagire.

Se hai aperto il programma nell'editor, guarda i tre pacchetti dell'SDK che importa. `std.fs` legge il file, `std.text` interpreta la stringa restituita e `std.io` scrive la diagnostica. Prova a togliere uno qualsiasi degli import e lancia `foundationc check checkpoints/05-first-preview.fn` sulla tua copia. C'è una differenza che dà soddisfazione tra sapere quale nome manca e dover fare il debug della chiamata quando è già stata eseguita.

## 6. Quando il file non si apre

Prova il programma con il nome di un file che non esiste. Poi prova a dargli un file con byte che non sono UTF-8 valido, e infine uno più grande del limite. Nella prima versione ottieni un messaggio di errore generico. Se avessi appena installato questo comando, mi darebbe un lavoro in più. Dovrei capire quale delle cose che gli ho passato gli ha dato fastidio.

In [questo checkpoint](../../examples/checkpoints/06-errors.fn) l'errore diventa utile per chi chiama. La funzione che legge il file può restituire `Result<String, fs.HostError>`. Se riesce ottengo una stringa. Se fallisce ottengo un motivo e posso usarlo per scegliere un messaggio mentre ho ancora a portata di mano il nome del file.

Nell'esempio ci sono due decisioni. Chi legge stabilisce se può leggere il file entro il limite e decodificarlo come testo. Il comando decide come presentare l'errore e quale codice d'uscita restituire. Tenere separate queste decisioni conta appena la stessa funzione ha un chiamante che vuole ritentare invece di stampare.

```sh
foundationc run checkpoints/06-errors.fn -- missing.txt
printf '\377\n' > bad.txt
foundationc run checkpoints/06-errors.fn -- bad.txt
```

Tieni da parte la diagnostica. Quando fallirà il primo worker faremo la stessa cosa, e voglio vedere il motivo senza dover ricostruire quale file stava leggendo.

La clausola `else error` gestisce il payload di un risultato fallito e può far uscire dalla funzione prima che il resto del codice abbia bisogno del valore riuscito. C'è anche un `match` sull'errore. Un match può dare a ciascuna variante una gestione propria. Qui diamo un nome ai motivi su cui l'utente può agire e usiamo un caso di riserva per gli altri errori del filesystem. Più avanti, quando un altro componente avrà bisogno di quell'informazione, potremo restituire l'enum prima di convertirlo in testo.

Qui conta un pezzetto di aritmetica. Il limite è in byte. Prova una prima riga con un carattere accentato. `text.Find` restituisce l'offset in byte dell'andata a capo ed è l'offset che `text.Slice` si aspetta. Tagliare a un numero arbitrario di byte farebbe fallire il comando su testo perfettamente valido. Quando l'SDK segnala un problema con il confine, ha trovato un'assunzione che vale la pena guardare.

## 7. Di chi è il buffer?

Supponiamo che metta del testo in una coda. Al worker servirà più avanti. Se due nomi nel programma sembrano ugualmente responsabili del valore, devo seguire le chiamate per sapere quale lo possa ancora usare. È noioso in un esempio di sei righe e molto peggio quando i nomi stanno in pacchetti diversi.

Apri [il checkpoint sull'ownership](../../examples/checkpoints/07-ownership.fn). `inspect` legge il suo argomento. `finish` prende possesso di una stringa e anche la chiamata mostra `$line`. Una variabile locale mutabile può essere modificata attraverso un parametro `&` se l'operazione deve aggiornare il valore sul posto. Queste forme ti permettono di leggere la chiamata e rispondere a tre domande diverse. Chi riceve può leggere il valore, cambiarlo o tenerlo?

```sh
foundationc run checkpoints/07-ownership.fn
foundationc check checkpoints/07-use-after-move.fn
```

Il secondo comando deve fallire. [La versione rifiutata](../../examples/checkpoints/07-use-after-move.fn) legge lo stesso binding dopo averlo trasferito. Confronta la diagnostica con il piccolo programma accettato. Il valore a runtime non ha fatto niente di strano. Abbiamo trovato il problema controllando i sorgenti.

E se a entrambe le parti del programma serve una stringa propria? Una copia come `text.Copy` rende visibile quella decisione. La useremo quando la CLI passa un percorso a un worker mentre gli argomenti restano di proprietà dell'entry point. Copiare è lavoro, quindi aiuta farlo dove si presenta davvero la necessità di avere due proprietari.

Questo è anche il motivo per cui uno dei modi più facili di fare review a una patch Foundation è guardare le chiamate che ha modificato. Un marcatore di ownership ha conseguenze. Chiediti a quale componente servirà il valore dopo la chiamata e segui il punto in cui la risorsa viene liberata. È la stessa domanda che farei in un altro linguaggio e qui la risposta ha un posto nel codice.

## 8. Quali transizioni sono consentite?

Una richiesta nella nostra applicazione può aspettare, partire, finire, fallire o essere annullata mentre aspetta. Nel momento in cui aggiungiamo l'annullamento, ho una domanda per chi l'ha chiesto. Annullare un lavoro già completato dovrebbe rimuovere il risultato? In questa versione no. Metteremo le transizioni consentite dove chi modifica l'applicazione può trovarle.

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

Esegui [il checkpoint sugli stati](../../examples/checkpoints/08-state.fn). Prova ad annullare un lavoro dopo che è partito. Poi chiedi al compilatore il diagramma.

```sh
foundationc run checkpoints/08-state.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
cat work.mmd
```

Guarda gli archi in uscita da `Running`. C'è un arco per il fallimento e uno per il completamento. L'annullamento è un'operazione disponibile solo per un lavoro in coda. Il compilatore controlla che i nomi nella dichiarazione facciano riferimento a stati dichiarati. A runtime l'operazione generata controlla la variante corrente e restituisce un errore tipizzato quando la transizione richiesta non è disponibile. La distinzione conta. La build può dire se ho scritto correttamente il grafo. Il programma può dire in quale punto del grafo si trova un lavoro specifico.

Prova a togliere la dichiarazione di `Finished` da una copia e lascia la transizione dov'è. Il compilatore ha una ragione per rifiutare il file prima di eseguire qualsiasi cosa. Ripristinala e riesegui l'esempio originale. L'annullamento non valido resta un caso di runtime. In un'applicazione che accetta richieste da un utente ti serviranno entrambi i tipi di controllo.

Il diagramma viene dalla dichiarazione controllata. Chi fa la review può metterlo accanto al diff invece di chiedere a chi ha scritto il codice di disegnare di nuovo il flusso.

## 9. Estrarre un pacchetto

La CLI conosce codici d'uscita e percorsi. All'algoritmo dell'anteprima serve una stringa. Finché i due compiti stanno nello stesso file è facile lasciare che l'algoritmo dia per scontato che chi lo usa abbia un terminale o un file sul disco. Un worker ci dà già una ragione per tenere l'algoritmo indipendente.

Apri [il renderer](../../examples/render/src/preview.fn). La funzione esportata prende del testo e restituisce un'anteprima o un errore sull'intervallo. Importa le operazioni sul testo che le servono. Si può provare con un valore in memoria in un test. [Il manifest dell'applicazione](../../examples/preview/foundation.package) nomina il pacchetto come dipendenza locale e il renderer ha [un manifest proprio](../../examples/render/foundation.package).

```sh
foundationc package resolve preview
foundationc package check render
foundationc check preview
```

La risoluzione registra la dipendenza scelta nel lock dell'applicazione. Il controllo del pacchetto del renderer funziona per un pacchetto privo di `main`. Controllare l'eseguibile esercita l'import che l'applicazione usa davvero. Se cambi i sorgenti del renderer e il compilatore segnala che il lock non corrisponde, risolvi di nuovo l'applicazione prima di controllarla. È una cosa utile da notare mentre riesci ancora a tenere entrambi i pacchetti in testa.

Prova a chiamare il renderer con una stringa che comincia con un'andata a capo. Per la regola che abbiamo scritto per questo libro, la prima riga è vuota. È un risultato valido. Se la tua applicazione dovrebbe saltare le righe vuote, hai una modifica da discutere e un caso piccolo da provare. Per cambiare il renderer, chi legge quel test non ha bisogno di sapere come il comando gestisce un file che non riesce ad aprire.

C'è la tendenza a estrarre qualcosa perché sembra che potrebbe tornare utile. Qui ho aspettato il secondo chiamante. Mi ha dato una risposta migliore su cosa mettere nell'interfaccia e quali dettagli lasciare all'applicazione. È una piccola eco della struttura che abbiamo visto nella prima parte del libro.
