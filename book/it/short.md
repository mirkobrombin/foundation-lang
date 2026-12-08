# Versione breve

## Origini

- **[1. Librerie Go separate](index.html#chapter-1)**. Pacchetti Go indipendenti per routing HTTP, job in background, eventi in-process e compensazione. Il repository e il `go.mod` del vecchio router documentano come erano collegati.
- **[2. Go Foundation](index.html#chapter-2)**. HTTP, dependency injection, binding e azioni sono confluiti nei pacchetti di Go Foundation. I struct tag tenevano metadati di routing e dipendenze vicino agli handler, affiancati da API tipizzate dove il type system di Go bastava.
- **[3. Nomi obsoleti nei struct tag](index.html#chapter-3)**. Rinominando un provider lasciando il vecchio tag di injection, `go build` continua a passare. L'analyzer statico di Go Foundation segnala i consumer non allineati in fase di build.
- **[4. Passaggio a un linguaggio](index.html#chapter-4)**. Go Foundation v2 ha aggiunto analyzer, codegen e navigazione nell'editor. Foundation Lang porta quei contratti applicativi direttamente nel compilatore così che tooling e codegen condividano un unico modello verificato. Go Foundation v2 resta mantenuto per Go.

## Il linguaggio

- **[5. Entry point e codice d'uscita](index.html#chapter-5)**. `main` restituisce `i32` usando l'espressione finale come exit status del processo. La CLI di esempio legge e stampa la prima riga di un file UTF-8 di dimensione limitata.
- **[6. Errori tipizzati](index.html#chapter-6)**. `Result<T, E>` trasporta un valore o un errore. `else error` gestisce il fallimento in uscita anticipata e `match` distingue file mancanti, UTF-8 non valido e superamento del limite.
- **[7. Ownership esplicita](index.html#chapter-7)**. I parametri semplici prendono in prestito in sola lettura, `&` in prestito mutabile esclusivo e `$` trasferisce l'ownership. L'uso dopo il move fallisce in compilazione; `text.Copy` duplica esplicitamente le stringhe.
- **[8. Macchine a stati](index.html#chapter-8)**. `state_machine` dichiara stati e transizioni consentite. Stati inesistenti falliscono in compilazione; transizioni non valide a runtime restituiscono un errore tipizzato; `emit-fsm` esporta il grafo verificato.
- **[9. Pacchetti](index.html#chapter-9)**. Il renderer viene estratto in un pacchetto libreria separato, lasciando I/O su file e codici d'uscita nella CLI. `foundation.package` dichiara le dipendenze e `foundation.lock` fissa la risoluzione.

## Architettura applicativa

- **[10. Worker concorrenti](index.html#chapter-10)**. Canali tipizzati passano i percorsi dei job ai task worker. La CLI attende tutti gli handle prima di uscire e rifiuta percorsi canonicalizzati duplicati.
- **[11. Servizi](index.html#chapter-11)**. Un costruttore `service` fornisce la dipendenza iniettata nella route. `emit-app-plan` stampa il grafo risolto e rifiuta in compilazione i provider mancanti.
- **[12. Ripristino da crash](index.html#chapter-12)**. Gli input in coda vengono salvati in file `.pending`. Riavviando dopo un'interruzione, un output identico già presente completa la coda; un output diverso genera un conflitto.
- **[13. Confine ABI C](index.html#chapter-13)**. Foundation passa una slice di byte a C tramite puntatore e lunghezza senza cedere l'ownership e valida l'offset restituito prima di tagliare la stringa.
- **[14. Packaging e compatibilità](index.html#chapter-14)**. I binari standalone si compilano fuori dall'albero dei sorgenti, mantengono codici d'uscita distinti e gestiscono i job in coda tra cambi di formato.

## Tooling e compilatore

- **[15. Modifiche assistite da agent](index.html#chapter-15)**. Modifiche circoscritte alla cancellazione verificate tramite reference e check di `foundation-mcp` e test sul boundary di commit.
- **[16. FIR, LLVM e C11](index.html#chapter-16)**. Il sorgente verificato viene abbassato a Foundation IR (FIR) tipizzata, quindi a LLVM IR di default o a C11 con `--backend c`. Entrambi i backend emettono la stessa semantica di trap su overflow.
- **[17. Self-hosting](index.html#chapter-17)**. L'SDK 1.2.0 distribuisce il compilatore scritto in Foundation, compilabile a partire dall'SDK precedente o dallo stage0 C++ e verificato tramite output C identico byte per byte tra stage2 e stage3.

## Comandi

Eseguibili dalla directory `examples` con Foundation SDK 1.2.0:

```sh
foundationc run checkpoints/05-hello.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
```

[Comandi degli esempi](../examples/README.md) · [Storia delle librerie](index.html#appendix-A) · [Release del compilatore](index.html#appendix-B) · [Documentazione](index.html#appendix-C)
