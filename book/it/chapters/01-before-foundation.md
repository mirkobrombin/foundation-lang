# Gli anni di Go

## 1. Prima di Foundation

Foundation è nato da quattro librerie Go separate scritte per applicazioni reali: routing HTTP, dispatch di job in background, eventi in-process e compensazione in caso di fallimento parziale. Ogni libreria era riutilizzabile autonomamente tra progetti diversi.

[go-module-router](https://github.com/mirkobrombin/go-module-router) mostra il primo modello di cablaggio: gli handler venivano dichiarati come struct contenenti metadati della route, sorgenti di input e servizi richiesti. Spostando però un handler tra progetti emergeva quanto del suo funzionamento dipendesse da codice di registrazione esterno al file.

Un handler che cerca un utente richiede un ID, un servizio utenti e un percorso di risposta. Tenere i metadati di routing e injection direttamente sulla struct dell'handler rendeva quelle relazioni leggibili in un solo punto, anziché sparse tra file di bootstrap separati.

Il `go.mod` del router dipendeva da tre librerie autonome: Go Relay (job in background), Go Revert (compensazione) e Go Signal (eventi in-process). Nessuna apparteneva esclusivamente al routing HTTP, e integrarle in ogni nuova applicazione richiedeva sempre lo stesso codice collante. Raggrupparle sotto un livello comune divenne il passo successivo.

[Sorgente go-module-router](https://github.com/mirkobrombin/go-module-router) · [Guida alla migrazione a Go Foundation](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md)

## 2. Raggruppamento dei pacchetti

Il commit iniziale di Go Foundation del 14 gennaio 2026 riuniva adapter, dependency injection, hook e struct tag. Un commit del giorno successivo aggiungeva collezioni, helper per errori, locking, opzioni, reflection utility, resiliency, result e mappe tipizzate.

Nella migrazione dal router, la parte HTTP è passata ad `app/web`, il container DI ad `app/di`, mentre binding, OpenAPI e azioni hanno avuto pacchetti dedicati. Le applicazioni potevano comporli insieme oppure usarli singolarmente.

Un handler migrato ha questa forma:

```go
type GetUser struct {
    _     struct{}     `method:"GET" path:"/users/{id}"`
    ID    string       `path:"id"`
    Users *UserService `inject:"Users"`
}
```

I struct tag mantengono metodo HTTP, percorso, binding e dipendenze vicino al tipo dell'handler. Dove il type system di Go riesce a esprimere direttamente il confine, Go Foundation offre anche chiavi DI tipizzate e dispatch tipizzato delle azioni.

Resta però un limite strutturale dei tag: un identificatore dentro una stringa letterale non ha alcun collegamento verificato dal compilatore fuori dal campo in cui è scritto.

[Primo commit Go Foundation](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) · [Primi pacchetti core](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) · [API tipizzate](https://github.com/mirkobrombin/go-foundation#typed-apis)

## 3. Nomi obsoleti nei struct tag

Rinominando un provider mentre una struct consumer conserva il vecchio tag `inject:"..."`, il tipo Go `Users *UserService` resta valido e `go build` compila senza errori. A seconda che il container risolva le dipendenze all'avvio o per singola richiesta, l'incongruenza emerge solo a runtime.

È un problema ricorrente: un refactoring cambia la chiave del provider in registrazione o configurazione, i test parziali restano verdi e il tag obsoleto rimane sintassi Go valida.

In Go Foundation v2 si può riprodurre direttamente nel [quickstart](https://github.com/mirkobrombin/go-foundation/tree/main/examples/quickstart):

1. Eseguire `foundation check ./examples/quickstart` sul repository non modificato.
2. Rinominare la registrazione del provider da `users` a `customers` lasciando invariati i tag `inject`.
3. `go build ./examples/quickstart` continua a passare, mentre `foundation check ./examples/quickstart` segnala `dependency "users" is not provided in this package` sia sull'handler HTTP che sull'azione.

## 4. Limiti di una libreria Go

Go Foundation v2 ha introdotto un analyzer statico e un generatore di codice. L'analyzer segnala provider mancanti, contratti invalidi e campi route incoerenti durante lo sviluppo; il generatore emette asserzioni di tipo e registrazione statica in Go così che `go build` le verifichi anche senza l'analyzer installato. Ciò ha abilitato anche il jump-to-provider e la ricerca dei consumer nell'editor.

L'attrito residuo era dover mantenere più parser indipendenti per la stessa semantica: runtime, analyzer, generatore ed editor dovevano interpretare gli stessi tag nello stesso modo.

Portare queste dichiarazioni nel linguaggio risolve il problema alla radice. In Foundation Lang, il compilatore analizza macchine a stati, servizi e route in un unico AST tipizzato, verifica staticamente ciò che è dimostrabile e fornisce lo stesso modello verificato al codegen e agli strumenti esterni (come la generazione dei diagrammi di stato). Il codice applicativo normale resta in normali funzioni; solo i contratti strutturali hanno sintassi dedicata.

Go Foundation v2 rimane mantenuto per i progetti Go; Foundation Lang porta quelle idee in un linguaggio compilato autonomo.

[Riscrittura Go Foundation v2](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) · [Dichiarazioni applicative Foundation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md#application-declarations)
