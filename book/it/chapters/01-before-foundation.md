# Gli anni di Go

## 1. Prima che si chiamasse Foundation

Avevo una libreria Go per collegare i pezzi di un'applicazione HTTP e un'altra per passare del lavoro a un worker in background. Ce n'era una per gli eventi interni al processo e una per la compensazione quando una serie di operazioni falliva a metà. Erano progetti separati. Ognuno nasceva da un lavoro che stavo già facendo e, se all'applicazione successiva serviva la stessa cosa, potevo portarmelo dietro. Per un po' è bastato.

Si vede ancora come collegavo un handler in [go-module-router](https://github.com/mirkobrombin/go-module-router). Registri una struct, le dici da dove arrivano i dati e poi le dai il servizio che le serve. Sembra semplice, e lo è, finché non prendi un handler funzionante da un progetto e scopri quanto di ciò che lo fa funzionare stia in codice che l'handler non ha mai visto.

La parte facile spesso era l'handler stesso. Prendi una route che cerca un utente. Le servono un ID, un servizio per cercarlo e un modo per restituire il risultato. In una funzione normale vedo le prime due cose nei parametri. In un'applicazione mi serve anche sapere da dove viene l'ID e chi fornisce il servizio. Metti queste decisioni vicino all'handler e il file comincia a rispondere a domande per le quali prima dovevo cercare in più posti.

Anche il router aveva le sue dipendenze. Nel suo file di modulo si vedono tre librerie con compiti che hanno senso da soli. Go Relay esegue lavori in background, Go Revert si occupa della compensazione e Go Signal pubblica eventi all'interno di un processo. Nessuno di quei compiti appartiene esclusivamente a un router HTTP. Quando volevo quei pezzi in un'applicazione, dovevo decidere come farli incontrare e poi fare il lavoro per collegarli. A ripensarci, è la parte su cui ho continuato a lavorare.

Tutto questo nasceva da lavoro che facevo già in Go. Le librerie sono venute prima, il raggruppamento dopo, e oggi alcuni pezzi sono più facili da rintracciare di altri. Il router è un buon punto di partenza perché il vecchio repository è ancora lì e la guida alla migrazione di Go Foundation ci mostra entrambe le versioni. Una mappa dei pacchetti è un modo sorprendentemente buono di leggere la storia di un progetto. Ogni riga dice che qualcosa era abbastanza utile da tenerlo, e ogni cambio di confine ti dice dove la vecchia organizzazione ti costringeva a fare del lavoro in più.

Terrei aperti i vecchi repository mentre andiamo avanti. Quando si racconta una storia così, viene voglia di far sembrare inevitabile il punto d'arrivo. La sensazione cambia quando apri i sorgenti e trovi un progetto che funzionava, aveva utenti e un modo del tutto ragionevole di fare le cose. Ogni passaggio risolveva un problema che avevo in quel momento. Alcuni problemi continuavano a tornare anche dopo che il codice attorno era cambiato.

[Sorgenti di go-module-router](https://github.com/mirkobrombin/go-module-router) · [Guida alla migrazione a Go Foundation](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md)

## 2. Mettere insieme i pezzi

La prima revisione nel repository di Go Foundation è del 14 gennaio 2026. Apri l'albero e guarda i nomi: adapter, DI, hook e tag. Una revisione del giorno dopo aggiunge collezioni, errori, locking, opzioni, funzioni di supporto per la reflection, resilienza, risultati e una mappa. L'albero cresce in fretta. Vale la pena guardarlo oggi per vedere che tipo di codice si stava accumulando. Sono cose che un'applicazione usa di continuo e che ha ben poco senso riscrivere ogni volta.

Prendi la migrazione del router. Il codice HTTP passa a `app/web`. Il container trova posto in `app/di`. Binding e OpenAPI hanno pacchetti propri. C'è un pacchetto per le azioni che puoi usare da solo o attraverso l'applicazione. Un'applicazione può usare quei pacchetti insieme e chi legge il codice riesce ancora a riconoscere il compito di ciascun pezzo.

Questo è un handler semplificato nella forma usata dalla guida alla migrazione.

```go
type GetUser struct {
    _     struct{}     `method:"GET" path:"/users/{id}"`
    ID    string       `path:"id"`
    Users *UserService `inject:"Users"`
}
```

Mi piace leggere una dichiarazione così perché le domande arrivano nell'ordine in cui me le faccio. Dove va la richiesta? Da dove viene l'ID? Chi sa come trovare un utente? Se avessi voluto soltanto raccogliere più pacchetti, nessuna di queste domande sarebbe diventata più facile.

Qui c'è una scelta che conta ancora in Go Foundation. Una relazione può stare in un tag quando è il modo più naturale di descrivere il confine. Dentro il codice Go può stare anche in un'API tipizzata. Il pacchetto DI attuale ha chiavi tipizzate, e le azioni hanno un percorso di dispatch tipizzato. Compiti diversi richiedono strumenti diversi. Una libreria dovrebbe lasciarti usare il sistema dei tipi normale ovunque dica già quello che intendi.

C'è anche un costo. Un nome scritto dentro un tag può avere conseguenze oltre il campo in cui l'hai scritto. Dopo aver riunito le librerie, usare quelle dichiarazioni era diventato più facile. A quel punto era più importante controllarle.

[Prima revisione di Go Foundation](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) · [Primi pacchetti core](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) · [API tipizzate](https://github.com/mirkobrombin/go-foundation#typed-apis)

## 3. La dipendenza che avevo già rinominato

Potevo rinominare una dipendenza, compilare il progetto e avere ancora il vecchio nome in un tag. Il tipo Go del campo restava valido. Da qualche altra parte nell'applicazione il nome del provider era cambiato. Il campo chiedeva ancora quello che avevo appena rimosso.

Puoi provare lo stesso tipo di modifica. Tieni il tipo Go di `Users` e cambia solo il nome nella registrazione del provider. Una chiamata a `go build` può accettare entrambe le stringhe senza difficoltà. Poi avvia l'app e passa per il punto che ha bisogno del servizio. Il momento in cui vedi il guasto dipende da quando l'app compone la dipendenza. Se la controlla all'avvio, puoi accorgertene lì. Se risolve la relazione quando arriva una certa richiesta, devi arrivare a quella richiesta.

È un esempio piccolo e penso che sia proprio per questo che vale la pena tenerlo. Basta poco per renderlo irritante. Una migrazione, un nome che significa una cosa in un pacchetto e un'altra nella configurazione, e un test che si ferma appena prima di esercitare la registrazione. E la prossima volta che leggi l'handler il nome sembra ancora perfettamente ragionevole.

In Go c'erano diversi modi per migliorare la situazione. Potevo rendere il nome locale una chiave tipizzata, togliere la stringa dai punti in cui non serviva o aggiungere un controllo che capisse i pezzi assemblati dall'applicazione. Ogni opzione cambia il momento in cui scopri che qualcosa è andato storto. Ho cominciato a fare attenzione a quella domanda. Volevo aprire il file, fare la modifica che avevo in mente e sapere cosa avevo dimenticato mentre pensavo ancora a quella modifica.

Se lo provi con Go Foundation v2, usa il [quickstart](https://github.com/mirkobrombin/go-foundation/tree/main/examples/quickstart). Esegui prima i controlli sull'esempio intatto. Poi cambia il nome letterale dove viene fornito il provider e lascia il nome iniettato nella richiesta. Rilancia `foundation check ./examples/quickstart` dal checkout di Go Foundation. Con la revisione usata qui, cambiando il provider in `customers`, `go build ./examples/quickstart` passa ancora. L'analyzer indica i campi di injection sia nell'handler HTTP sia nell'azione e dà la stessa ragione, `dependency "users" is not provided in this package`.

## 4. Fin dove potevamo arrivare in Go

Go Foundation v2 ha dato a quelle dichiarazioni un analyzer e un generatore. L'analyzer può indicare dipendenze con nome mancanti, contratti non validi o campi di una route che non corrispondono. Il generatore può scrivere le asserzioni di tipo Go e il codice di registrazione statica. Una volta che l'asserzione è codice Go, il compilatore Go può farla rispettare in una build che non ha mai installato l'analyzer. Penso ancora che per un progetto Go sia una buona soluzione. Lo strumento che fa il controllo durante lo sviluppo può restare fuori dal modulo usato a runtime.

Per me la parte più utile era quello che permetteva di fare nell'editor. Se una dichiarazione nomina una dipendenza, voglio poter andare al suo provider. Dovrei poter fare anche la strada inversa e vedere chi la chiede. Una funzione così sembra poca cosa finché non passi la giornata su un'applicazione con più pacchetti e metà delle persone che la cambiano la stanno vedendo per la prima volta.

Poi c'era il costo di estendere il sistema. Una convenzione doveva significare la stessa cosa per il runtime, l'analyzer, il generatore e l'editor. Dare alla relazione una forma che il linguaggio stesso capisce cambia chi deve capirla. In Foundation Lang il compilatore legge la dichiarazione, controlla le parti che può dimostrare e passa le informazioni controllate agli strumenti che ne hanno bisogno. Un diagramma di stato, per esempio, viene dallo stesso grafo che compili.

In Foundation continuerai a scrivere funzioni normali. Una funzione che estrae la prima riga di un file non ha ragione di diventare una dichiarazione applicativa. Quando l'applicazione deve dire quali stati esistono o quali transizioni sono consentite, dare a quelle informazioni una forma dedicata offre un vantaggio concreto. Possiamo controllarle e ispezionarle finché sono ancora visibili come regole.

Se il tuo progetto è in Go e il tuo problema è quello che abbiamo appena visto, prova Go Foundation. Se vuoi esplorare cosa succede quando le stesse idee diventano funzioni del linguaggio, apri un terminale. Il prossimo capitolo parte dal programma più ordinario che so scrivere.

[Riscrittura di Go Foundation v2](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) · [Dichiarazioni applicative di Foundation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md#application-declarations)
