# Appendici

## A. Leggere la storia nel codice

| Sorgente | Cosa puoi seguire |
| --- | --- |
| [go-module-router](https://github.com/mirkobrombin/go-module-router) | Il router originale, i suoi handler dichiarativi e le dipendenze che usava. |
| [Migrazione del router](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md) | Le chiamate di registrazione vecchie e nuove, le destinazioni dei pacchetti e il passaggio alla registrazione esplicita del relay. |
| [Primo albero di Go Foundation](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) | I pacchetti per DI, adapter, hook e tag nella revisione del 14 gennaio 2026. |
| [Aggiunta dei pacchetti core](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) | Collezioni, resilienza, errori, locking, opzioni e altro codice condiviso nella revisione successiva. |
| [Riscrittura di Go Foundation v2](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) | Gli strumenti di sviluppo, i confini dei pacchetti e il flusso statico introdotti nella riscrittura del 26 luglio 2026. |

Anche il [manifest del modulo](https://github.com/mirkobrombin/go-module-router/blob/main/go.mod) del vecchio router registra dipendenze da [Go Relay](https://github.com/mirkobrombin/go-relay), [Go Revert](https://github.com/mirkobrombin/go-revert) e [Go Signal](https://github.com/mirkobrombin/go-signal). Una dipendenza registra una collaborazione tra pacchetti. La guida alla migrazione mostra quali funzionalità sono passate a Go Foundation.

## B. Release del compilatore

| SDK | Pubblicato | Cosa leggere |
| --- | --- | --- |
| 1.0.0 | 27 novembre 2026 | [Prima release pubblica dell'SDK](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.0.0) |
| 1.1.0 | 3 dicembre 2026 | [Note di release e sorgenti](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.1.0) |
| 1.2.0 | 4 dicembre 2026 | [Release dell'SDK self-hosted](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) e la sua [build di release](https://github.com/mirkobrombin/foundation-lang/actions/runs/47264785960) |

La versione dell'SDK è la versione degli strumenti e dei pacchetti distribuiti. La versione del linguaggio governa la semantica dei sorgenti. I manifest degli esempi selezionano `language 1`. Vedi il [contratto di compatibilità](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compatibility.md) quando vuoi sapere quali garanzie valgono per un pacchetto, per i sorgenti o per l'ABI.

## C. Continua a leggere

- [Specifica del linguaggio](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md)
- [Libreria standard](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/stdlib)
- [Framework applicativo](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/framework)
- [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md)
- [Implementazione del compilatore](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)
- [Checkpoint dei sorgenti](../../examples/README.md)
