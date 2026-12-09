# Appendices

## A. Repository history

| Source | Contents |
| --- | --- |
| [go-module-router](https://github.com/mirkobrombin/go-module-router) | Original router, declarative handler structs, and upstream dependencies. |
| [Router migration](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md) | Old/new registration mappings, package layout, and explicit relay registration. |
| [First Go Foundation tree](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) | Initial DI, adapter, hook, and tag packages (January 14, 2026). |
| [Core packages](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) | Collections, resiliency, errors, locking, and options (January 15, 2026). |
| [Go Foundation v2 rewrite](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) | Package boundaries, static analyzer, and codegen workflow (July 26, 2026). |

The router's [`go.mod`](https://github.com/mirkobrombin/go-module-router/blob/main/go.mod) also lists [Go Relay](https://github.com/mirkobrombin/go-relay), [Go Revert](https://github.com/mirkobrombin/go-revert), and [Go Signal](https://github.com/mirkobrombin/go-signal).

## B. Compiler releases

| SDK | Published | Links |
| --- | --- | --- |
| 1.0.0 | November 27, 2026 | [Release v1.0.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.0.0) |
| 1.1.0 | December 3, 2026 | [Release v1.1.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.1.0) |
| 1.2.0 | December 4, 2026 | [Release v1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) · [Release build](https://github.com/mirkobrombin/foundation-lang/actions/runs/47264785960) |

The SDK version tracks tools and bundled libraries; `language 1` in `foundation.package` selects language semantics and ABI compatibility guarantees documented in the [compatibility contract](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compatibility.md).

## C. Documentation

- [Language specification](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md)
- [Standard library](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/stdlib)
- [Application framework](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/framework)
- [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md)
- [Compiler implementation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)
- [Source checkpoints](../examples/README.md)
