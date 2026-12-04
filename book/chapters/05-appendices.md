# Appendices

## A. Read the history in code

| Source | What you can trace there |
| --- | --- |
| [go-module-router](https://github.com/mirkobrombin/go-module-router) | The original router, its declarative handlers and the dependencies it used. |
| [Router migration](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md) | The old and new registration calls, package destinations, and the change to explicit relay registration. |
| [First Go Foundation tree](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) | The DI, adapter, hook and tag packages in the January 14, 2026 revision. |
| [Adding core packages](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) | Collections, resiliency, errors, locking, options and other shared code in the next revision. |
| [Go Foundation v2 rewrite](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) | The development tools, package boundaries and static workflow introduced in the July 26, 2026 rewrite. |

The old router's [module manifest](https://github.com/mirkobrombin/go-module-router/blob/main/go.mod) also records dependencies on [Go Relay](https://github.com/mirkobrombin/go-relay), [Go Revert](https://github.com/mirkobrombin/go-revert) and [Go Signal](https://github.com/mirkobrombin/go-signal). A dependency records collaboration between packages. The migration guide is the evidence for which functionality moved into Go Foundation.

## B. Compiler releases

| SDK | Published | What to read |
| --- | --- | --- |
| 1.0.0 | November 27, 2026 | [First public SDK release](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.0.0) |
| 1.1.0 | December 3, 2026 | [Release notes and source](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.1.0) |
| 1.2.0 | December 4, 2026 | [Self-hosted SDK release](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) and its [release build](https://github.com/mirkobrombin/foundation-lang/actions/runs/47264785960) |

The SDK version is the version of the tools and shipped packages. The language version controls source semantics. The example manifests select `language 1`. See the [compatibility contract](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compatibility.md) when you need to see which guarantees apply at a package, source or ABI boundary.

## C. Keep reading

- [Language specification](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md)
- [Standard library](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/stdlib)
- [Application framework](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/framework)
- [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md)
- [Compiler implementation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)
- [Source checkpoints](../examples/README.md)
