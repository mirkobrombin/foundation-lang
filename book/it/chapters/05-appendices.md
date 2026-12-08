# Appendici

## A. Storia nei repository

| Sorgente | Contenuto |
| --- | --- |
| [go-module-router](https://github.com/mirkobrombin/go-module-router) | Router originale, struct handler dichiarativi e dipendenze iniziali. |
| [Migrazione router](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md) | Mappatura vecchie/nuove registrazioni, layout pacchetti e registrazione esplicita dei relay. |
| [Primo albero Go Foundation](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) | Pacchetti iniziali DI, adapter, hook e tag (14 gennaio 2026). |
| [Pacchetti core](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) | Collezioni, resiliency, errori, locking e opzioni (15 gennaio 2026). |
| [Riscrittura Go Foundation v2](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) | Confini dei pacchetti, analyzer statico e codegen (26 luglio 2026). |

Il [`go.mod`](https://github.com/mirkobrombin/go-module-router/blob/main/go.mod) del router registra anche le dipendenze da [Go Relay](https://github.com/mirkobrombin/go-relay), [Go Revert](https://github.com/mirkobrombin/go-revert) e [Go Signal](https://github.com/mirkobrombin/go-signal).

## B. Release del compilatore

| SDK | Data | Collegamenti |
| --- | --- | --- |
| 1.0.0 | 27 novembre 2026 | [Release v1.0.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.0.0) |
| 1.1.0 | 3 dicembre 2026 | [Release v1.1.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.1.0) |
| 1.2.0 | 4 dicembre 2026 | [Release v1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) · [Build di release](https://github.com/mirkobrombin/foundation-lang/actions/runs/47264785960) |

La versione dell'SDK traccia strumenti e librerie incluse; `language 1` in `foundation.package` seleziona la semantica del linguaggio e le garanzie ABI descritte nel [contratto di compatibilità](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compatibility.md).

## C. Documentazione

- [Specifica del linguaggio](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md)
- [Libreria standard](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/stdlib)
- [Framework applicativo](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/framework)
- [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md)
- [Implementazione del compilatore](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)
- [Checkpoint dei sorgenti](../examples/README.md)
