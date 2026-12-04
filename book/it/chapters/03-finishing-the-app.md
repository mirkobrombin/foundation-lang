# Finire l'applicazione

## 10. Due worker, un lavoro a testa

Voglio elaborare due documenti in una sola esecuzione. Prima di prendere un pool voglio sapere cosa attraversa il confine tra il comando e un worker. In questa applicazione è il percorso di uscita. Il percorso identifica l'input in coda, che sta sul disco. Un worker può prendere il percorso e leggere il suo lavoro. Alla CLI resta da raccogliere il codice d'uscita quando il lavoro è finito.

Apri [il codice dei worker](../../examples/preview/src/main.fn). Un canale ha un mittente e un destinatario. Il mittente trasferisce il percorso nel canale, il task che riceve lo prende e l'handle del task dà al chiamante il codice d'uscita. Il canale in questo capitolo ha spazio per un valore perché ogni worker riceve un lavoro. Nel comando con due uscite ci sono due worker indipendenti. Il capitolo non fa promesse su quale risultato arrivi prima o su quanto si sovrappongano i due task durante le chiamate al filesystem.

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

Il programma tiene gli handle dei task fino a quando entrambi sono terminati. Se uno fallisce raccoglie comunque il risultato dell'altro. Il comando può indicare un fallimento alla shell senza abbandonare il secondo task. Quando estendi l'esempio, prova a tenere questa proprietà. Tornare subito al primo fallimento sembra comodo finché non ti lascia a chiederti di quali risultati ti puoi fidare.

Passa lo stesso lavoro in attesa a entrambi i worker scrivendo il percorso in due modi diversi. Il comando rende canonici i percorsi dei file in attesa e rifiuta il duplicato. Leggendo questo codice puoi dire qualcosa di preciso sulle responsabilità. Dentro questa esecuzione un lavoro in attesa viene assegnato a un solo worker. Un demone con più produttori che condividono una directory avrebbe bisogno anche di coordinamento tra processi. Quell'infrastruttura non ci serve per esercitare l'applicazione nel resto del libro.

## 11. Da dove viene un servizio

Il comando funziona con una dipendenza tra pacchetti. È una buona scelta quando il renderer è soltanto una funzione e chi lo chiama può nominarlo direttamente. Supponiamo che io voglia che un'applicazione componga un renderer con un ciclo di vita proprio. Voglio provare la route senza il renderer che userà in produzione e voglio vedere che manca un'implementazione mentre costruisco l'applicazione.

[Il checkpoint sui servizi](../../examples/checkpoints/11-services.fn) è un piccolo complemento alla CLI. Leggi la firma della route e guarda il parametro iniettato. L'applicazione ha un servizio `Renderer` con un costruttore. La sua istanza fornisce quel parametro. Il file dichiara il grafo dell'applicazione e mantiene un entry point minimo. Così possiamo controllare la dipendenza ed emettere il piano senza avviare un server.

```sh
foundationc check checkpoints/11-services.fn
foundationc emit-app-plan checkpoints/11-services.fn -o services.json
foundationc emit-app-plan checkpoints/11-missing-provider.fn -o missing.json
```

Il secondo file tiene l'handler, il nome del tipo e il metodo che chiama. Trasforma il provider in una struct normale. La firma è ancora comprensibile come codice, ma il grafo dell'applicazione ha perso chi forniva la dipendenza. Guarda dove viene segnalato l'errore. Poi torna al provider che abbiamo rinominato nel capitolo su Go. Il guasto appartiene alla stessa fase dello sviluppo dell'applicazione, quella in cui una dichiarazione locale fa riferimento a una relazione che sta da un'altra parte.

Per farne una tecnica di test, dai a un'applicazione di test separata un renderer che restituisce una stringa nota e usalo per esercitare il codice che consuma il risultato. Il progetto delle anteprime parte dal test più piccolo. Chiama il pacchetto di rendering con valori scelti per esercitare le sue regole senza costruire alcun servizio applicativo. I test di composizione diventano utili quando il comportamento sotto test dipende dalla composizione.

Terrei la CLI così com'è. Legge un file e chiama una funzione. Quando aggiungi un ciclo di vita, un provider o un entry point da assemblare, ora c'è un posto dove scrivere quella decisione. Userei quel meccanismo nel punto in cui risparmia alla prossima persona un po' di lettura.

## 12. L'applicazione si ferma a metà

Esegui `submit` e chiudi il terminale. Il percorso che finisce in `.pending` contiene una copia dell'input entro il limite. Sarà ancora lì quando avvierai un nuovo processo. Prova a cambiare il file originale prima di eseguire il lavoro. L'anteprima deve riflettere la copia messa in coda. Se riflettesse il file modificato, un lavoro che hai inviato ieri potrebbe diventare in silenzio un lavoro diverso oggi.

Possiamo creare un'interruzione più interessante. Il programma scrive il risultato e poi rimuove il file in attesa. Chiediti cosa succede se esce fra le due operazioni. La macchina a stati vive nel processo. Una modifica a quel valore non può trasformare in una transazione queste due operazioni sul filesystem.

Possiamo ricreare il punto intermedio senza cercare di uccidere il processo all'istruzione esatta. Usa nomi di file che non sono comparsi nella sessione precedente.

```sh
printf 'Original\nMore text\n' > retry.txt
./preview-cli submit retry.txt retry.preview
printf 'Original' > retry.preview
./preview-cli run retry.preview
test ! -e retry.preview.pending
```

Il worker confronta il risultato esistente con quello che scriverebbe. Se coincidono, può finire di sistemare la coda. Ora prova la stessa sequenza con un valore diverso in uscita. Il comando deve fallire e lasciare al loro posto la copia in coda e il file esistente. Dà a chi lo chiama la possibilità di risolvere il conflitto. Un file inatteso non diventa la prova che il lavoro sia riuscito.

Per questo volevo un programma con un file vero sul disco per questo capitolo. Il punto interessante è decidere cosa si può ripetere dopo un'interruzione. In questo esempio l'input in coda è stabile e l'anteprima è deterministica, quindi i byte già presenti possono rispondere alla domanda. A un lavoro che addebita una carta, manda un'email o chiede a un'altra macchina di fare qualcosa serve un protocollo con l'altra parte. Puoi disegnare la stessa macchina a stati per entrambi i lavori e avere comunque regole di ripristino completamente diverse.

Gli esempi usano una directory gestita da un'esecuzione del comando alla volta. Una sostituzione atomica impedisce ai lettori di vedere un file scritto a metà. Una transazione su più file, un lock condiviso da tutti i processi e una garanzia di durabilità dell'intero protocollo in caso di interruzione di corrente richiedono altre misure.

## 13. Attraversare il confine con C

Il renderer che abbiamo scritto funziona in Foundation. A un certo punto voglio comunque chiamare codice nativo, di solito perché sto integrando una libreria che esiste già. Allora conta leggere il confine con la stessa attenzione con cui leggiamo il codice ai due lati. Di chi è la memoria? Quanti byte può leggere chi riceve la chiamata? Un puntatore può sopravvivere alla chiamata?

Nel [checkpoint sul codice nativo](../../examples/checkpoints/13-native.fn) ho scelto un sostituto volutamente piccolo di una libreria. Una [funzione C](../../examples/checkpoints/13-native.c) scorre un array di byte fino all'andata a capo e restituisce l'offset. Prende l'indirizzo e la lunghezza. Non salva il puntatore e il ciclo non legge mai all'indice della lunghezza. È un contratto che riesco a ispezionare in una pagina, così possiamo concentrarci sulla chiamata.

```sh
foundationc run checkpoints/13-native.fn --native checkpoints/13-native.c
```

L'input contiene i byte UTF-8 di `café`, un'andata a capo e un altro byte. Foundation presta la slice a C per la durata della chiamata e riceve un numero. L'operazione sicura sul testo controlla ancora che quel numero indichi un confine valido nella stringa. Alla funzione C non serve sapere come Foundation rappresenta o distrugge una stringa.

Guarda il commento `SAFETY`. Dà a chi fa la review qualcosa da controllare. Verifica che il ciclo si fermi prima che l'indice raggiunga la lunghezza. Un test che lo chiama con una stringa non può dirti se resterà dentro ogni buffer in ingresso. Quel tipo di review è il costo di una chiamata nativa. Preferisco associarlo all'unico punto che attraversa il confine.

Per la CLI distribuita teniamo il renderer in Foundation. Il checkpoint nativo insegna come collegarsi a una libreria il cui lavoro ci serve. In un'integrazione reale sostituirei la piccola funzione C con il wrapper della libreria e terrei le stesse domande su chi possiede il risultato e di quali lunghezze si fida.

## 14. Costruire un eseguibile che possa provare anche qualcun altro

Abbiamo eseguito i sorgenti mentre li modificavamo. Dai all'app un nome sul disco, copiala fuori dalla directory dei sorgenti ed eseguila lì. Dovrebbero servirle i file che le passi, indipendentemente da dove l'hai costruita.

```sh
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
foundationc build preview --backend c -o preview-cli-c
```

Usa percorsi di ingresso e uscita nuovi per ciascun binario. Confronta il risultato, il caso di errore quando manca l'input e il comportamento di un lavoro annullato. [Il README dell'esempio](../../examples/README.md) ha una sequenza completa di comandi. Il codice d'uscita dell'eseguibile fa parte dell'interfaccia. Uno script dovrebbe poter distinguere tra una richiesta sbagliata e un lavoro fallito dopo che il comando l'aveva accettato.

Prima di cambiare il modo in cui si scrive un risultato, lascia un lavoro in coda col vecchio programma. Ecco un piccolo esercizio di compatibilità. Supponiamo che la prossima versione salti una prima riga vuota. Puoi cambiare il renderer e i test in pochi minuti. Ora passa il lavoro in attesa al nuovo eseguibile. Se il vecchio worker aveva già scritto il risultato precedente, il confronto di ripristino può vedere un conflitto. Questo ti dà una decisione di progetto reale. Puoi dare al formato dei lavori in attesa una versione esplicita del renderer, svuotare la vecchia coda prima di aggiornare o fornire una migrazione che cambi insieme la copia e il risultato atteso.

È il tipo di modifica con cui voglio chiudere il libro sul lato applicativo. Il programma è abbastanza piccolo da finirlo in una seduta. Tenere un vecchio lavoro in giro ti costringe a prendere sul serio qualcosa che un utente reale può fare fra due release.
