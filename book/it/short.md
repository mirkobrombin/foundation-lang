# La versione breve

## Da dove viene Foundation

- **[1. Le librerie separate](index.html#chapter-1)**. Ho costruito librerie Go per applicazioni HTTP, lavori in background, eventi interni al processo e compensazione. Nascevano da applicazioni che stavo già costruendo. Il repository e il manifest del modulo del vecchio router documentano come alcuni di quei pezzi lavoravano insieme.
- **[2. Go Foundation](index.html#chapter-2)**. HTTP, dependency injection, binding e altre responsabilità del router sono passati a pacchetti distinti di Go Foundation. I tag delle struct tenevano binding, routing e nomi dei servizi vicino agli handler. C'erano anche API tipizzate dove i tipi di Go potevano esprimere il collegamento.
- **[3. Il vecchio nome in un tag](index.html#chapter-3)**. Rinomina il provider e lascia il vecchio nome dell'injection. La build Go passa ancora. L'analyzer può indicare i consumatori prima che all'applicazione serva la dipendenza mancante.
- **[4. Perché un linguaggio](index.html#chapter-4)**. Go Foundation v2 ha aggiunto un analyzer, asserzioni generate e navigazione nell'editor. Foundation Lang dà ad alcune relazioni dell'applicazione una forma che il compilatore capisce direttamente. Gli strumenti possono usare le dichiarazioni controllate, per esempio per disegnare un diagramma di stato. Go Foundation v2 resta un'opzione per le applicazioni Go.

## Il linguaggio in un progetto

- **[5. Un programma e il suo codice d'uscita](index.html#chapter-5)**. `main` restituisce un `i32`. L'espressione finale fornisce il codice d'uscita. La CLI del libro inizia stampando la prima riga di un input UTF-8 di dimensione limitata.
- **[6. Un errore che il chiamante può usare](index.html#chapter-6)**. `Result<T, E>` porta un valore o una ragione. Usa `else error` per gestire un risultato fallito e `match` per decidere cosa fare col payload. La CLI distingue un input mancante, UTF-8 non valido e file oltre il limite.
- **[7. Ownership al punto della chiamata](index.html#chapter-7)**. Un argomento semplice consente la lettura, `&` una modifica esclusiva e `$` il trasferimento dell'ownership. Il compilatore rifiuta l'uso di un binding trasferito. Copia esplicitamente quando a entrambe le parti del programma serve un valore proprio.
- **[8. Stati e transizioni](index.html#chapter-8)**. `state_machine` dichiara il grafo consentito e genera metodi di transizione tipizzati. Un riferimento a uno stato non dichiarato fallisce in build. Un evento applicato allo stato corrente sbagliato restituisce un errore a runtime. `emit-fsm` disegna il grafo controllato.
- **[9. Pacchetti](index.html#chapter-9)**. Il renderer prende testo e restituisce un'anteprima. La CLI gestisce i file e i codici d'uscita. Il manifest dichiara la dipendenza e il lock registra la sua risoluzione. Il renderer si può testare in modo indipendente.

## Finire l'applicazione

- **[10. Worker](index.html#chapter-10)**. Ogni worker riceve la proprietà di un percorso attraverso un canale. Il chiamante raccoglie entrambi i codici d'uscita anche quando un worker fallisce. Rendere canonici i percorsi in attesa permette a questa esecuzione di rifiutare due modi di scrivere lo stesso lavoro.
- **[11. Servizi](index.html#chapter-11)**. Un costruttore di servizio fornisce il renderer usato da un parametro iniettato della route. Il piano dell'applicazione mostra la relazione. Emetti il piano dopo aver tolto il provider per vedere come il compilatore segnala la dipendenza mancante.
- **[12. Ripristino](index.html#chapter-12)**. Metti in coda una copia dell'input. Se il processo si ferma dopo aver scritto il risultato, l'esecuzione successiva accetta un risultato identico e rimuove il file in attesa. Un risultato diverso è un conflitto. L'esempio usa un comando alla volta nella directory di lavoro.
- **[13. Il confine con C](index.html#chapter-13)**. L'esempio nativo presta una slice di byte per la durata di una chiamata. C riceve un puntatore e una lunghezza, non conserva nessuno dei due e restituisce un offset. Foundation valida l'offset quando taglia la stringa.
- **[14. Consegna e compatibilità](index.html#chapter-14)**. Costruisci l'eseguibile fuori dall'albero dei sorgenti, prova successo e fallimento e tieni un lavoro in coda durante un aggiornamento. Se cambia la regola di rendering, decidi come il nuovo eseguibile deve gestire il lavoro e i risultati della vecchia versione.

## Agenti e compilatore

- **[15. Un agente cambia una regola](index.html#chapter-15)**. Chiedigli di annullare un lavoro in esecuzione prima che il risultato venga confermato. Usa la reference e il verificatore dell'SDK via MCP, poi leggi il diff e i test. Il grafo degli stati rende visibile il cambiamento voluto. Il momento esatto in cui confermare il risultato resta una decisione dell'applicazione.
- **[16. FIR, LLVM e C11](index.html#chapter-16)**. Il front end controlla il programma e lo abbassa alla Foundation IR tipizzata. Il backend predefinito emette LLVM IR. Il backend C11 emette C per un compilatore C nativo. Ispeziona l'addizione intera controllata in entrambi i risultati.
- **[17. Self-hosting](index.html#chapter-17)**. L'SDK 1.2.0 distribuisce il compilatore scritto in Foundation. L'SDK precedente può fare da punto di partenza oppure lo stage0 C++ del repository può eseguire il bootstrap a freddo. La build ripetuta confronta byte per byte il C generato da stage2 e stage3.

## Provalo

Scarica gli esempi ed esegui questi comandi dalla loro directory `examples` con Foundation SDK 1.2.0.

```sh
foundationc run checkpoints/05-hello.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
```

[Comandi degli esempi](../examples/README.md) · [Storia delle librerie](index.html#appendix-A) · [Release del compilatore](index.html#appendix-B) · [Reference](index.html#appendix-C)
