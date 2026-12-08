# Apéndices

## A. Historia en los repositorios

| Fuente | Contenido |
| --- | --- |
| [go-module-router](https://github.com/mirkobrombin/go-module-router) | Router original, manejadores declarativos y dependencias previas. |
| [Migración del router](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md) | Correspondencia de registros antiguos y nuevos, paquetes y registro explícito de relays. |
| [Primer árbol Go Foundation](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) | Paquetes iniciales de DI, adaptadores, hooks y etiquetas (14 de enero de 2026). |
| [Paquetes core](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) | Colecciones, resiliencia, errores, bloqueos y opciones (15 de enero de 2026). |
| [Reescritura Go Foundation v2](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) | Límites de paquetes, analizador estático y codegen (26 de julio de 2026). |

El [`go.mod`](https://github.com/mirkobrombin/go-module-router/blob/main/go.mod) del router registra también dependencias con [Go Relay](https://github.com/mirkobrombin/go-relay), [Go Revert](https://github.com/mirkobrombin/go-revert) y [Go Signal](https://github.com/mirkobrombin/go-signal).

## B. Versiones del compilador

| SDK | Fecha | Enlaces |
| --- | --- | --- |
| 1.0.0 | 27 de noviembre de 2026 | [Versión v1.0.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.0.0) |
| 1.1.0 | 3 de diciembre de 2026 | [Versión v1.1.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.1.0) |
| 1.2.0 | 4 de diciembre de 2026 | [Versión v1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) · [Compilación de lanzamiento](https://github.com/mirkobrombin/foundation-lang/actions/runs/47264785960) |

La versión del SDK identifica herramientas y bibliotecas incluidas; `language 1` en `foundation.package` fija la semántica del lenguaje y las garantías ABI del [contrato de compatibilidad](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compatibility.md).

## C. Documentación

- [Especificación del lenguaje](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md)
- [Biblioteca estándar](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/stdlib)
- [Framework de aplicación](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/framework)
- [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md)
- [Implementación del compilador](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)
- [Checkpoints de código fuente](../examples/README.md)
