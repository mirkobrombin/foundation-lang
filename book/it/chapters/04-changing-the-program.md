# Cambiare il programma

## 15. Modifiche assistite da agent

Richieste vaghe come "aggiungi la cancellazione" portano un coding agent a inventare transizioni arbitrarie e regole di recovery ad hoc. Un ticket delimitato fissa gli invarianti e richiede conferma esplicita prima di toccare la persistenza:

> Allow a running preview job to be cancelled before the output is committed. A completed job keeps its output. Tell me which state transitions change, which behavior needs a test, and what happens if cancellation arrives after the output write. Ask before changing the on-disk recovery rules.

Indicare direttamente [jobs.fn](../examples/preview/src/jobs.fn) ancora la modifica alle regole della macchina a stati. Collegare il server MCP dell'SDK ([guida integrazione agent](https://lang.foundation/coding-agents.html)) rende accessibili offline reference del linguaggio, [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md) e diagnostica del compilatore (`foundation-mcp verify .`).

In revisione della patch vanno verificati due aspetti:

1. **Perimetro:** che il diff non abbia introdotto flag o stati duplicati fuori dalla `state_machine`.
2. **Test:** che il test eserciti davvero la cancellazione di un job `Running` e il confine post-scrittura, non solo l'annullamento di un job `Queued`.

[Sì, uso l'intelligenza artificiale](https://bromb.in/blog/yes-i-use-artificial-intelligence/) · [More hands, same head](https://bromb.in/blog/more-hands-same-head/)

## 16. FIR, LLVM e C11

In [16-checked-add.fn](../examples/checkpoints/16-checked-add.fn), `advanced` incrementa un `i32`. Poiché l'overflow intero produce un trap in Foundation, passare il massimo `i32` deve generare un trap invece di avvolgersi silenziosamente.

Dopo controllo dei tipi e dell'ownership, il front end abbassa il programma a Foundation IR (FIR), una rappresentazione intermedia tipizzata che codifica flusso di controllo, trasferimenti di ownership, cleanup e semantica di overflow. Entrambi i backend abbassano da FIR producendo comportamento equivalente in LLVM IR e C11:

```sh
foundationc emit-llvm checkpoints/16-checked-add.fn -o add.ll
foundationc emit-c checkpoints/16-checked-add.fn -o add.c
grep 'with.overflow' add.ll
```

`add.ll` contiene le intrinsic LLVM di overflow (`with.overflow`), mentre `add.c` emette un ramo esplicito di controllo in C11. Passando `--backend c` a `build`, `run` o `test` si compila attraverso la toolchain C. Confrontare i due backend funge da test differenziale: una divergenza tra eseguibili LLVM e C11 indica un bug di lowering sotto FIR.

[Implementazione del compilatore](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)

## 17. Self-hosting

L'SDK 1.2.0 distribuisce il compilatore scritto in Foundation (`foundationc`). Il repository mantiene il compilatore stage0 in C++ per il bootstrap a freddo e i confronti differenziali in test suite.

Da un checkout del [sorgente 1.2.0](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0):

```sh
cmake --preset dev
cmake --build --preset dev --target foundation_selfhost_bootstrap
./build/dev/foundationc-selfhost version
```

Partendo dalla release minore precedente come seed, la build compila stage1 via C, usa stage1 per generare stage2 e stage2 per generare stage3, verificando l'identità byte per byte del C prodotto da stage2 e stage3 (verifica a punto fisso, indipendente dal seed iniziale).

Configurando con `-DFOUNDATION_COLD_BOOTSTRAP=ON` in una directory di build pulita si parte dallo stage0 C++ nel repository invece che da un SDK precompilato.

Per seguire una diagnostica end-to-end si può eseguire `foundationc check` sulla fixture use-after-move del capitolo 7, individuare la stringa di errore nei sorgenti self-hosted, modificarla localmente, ricompilare `foundation_selfhost_bootstrap` e verificare il nuovo messaggio prima di ripristinare.

[Release Foundation 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) · [Implementazione bootstrap](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md#bootstrap)
