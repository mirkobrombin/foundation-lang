# Apéndices

## A. Leer la historia en el código

| Fuente | Qué puedes seguir |
| --- | --- |
| [go-module-router](https://github.com/mirkobrombin/go-module-router) | El router original, sus manejadores declarativos y las dependencias que usaba. |
| [Migración del router](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md) | Las llamadas de registro anteriores y nuevas, los destinos de los paquetes y el paso al registro explícito del relay. |
| [Primer árbol de Go Foundation](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) | Los paquetes de DI, adaptadores, hooks y etiquetas en la revisión del 14 de enero de 2026. |
| [Incorporación de los paquetes del núcleo](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) | Colecciones, resiliencia, errores, bloqueos, opciones y otro código compartido en la revisión siguiente. |
| [Reescritura de Go Foundation v2](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) | Las herramientas de desarrollo, los límites de los paquetes y el flujo estático introducidos en la reescritura del 26 de julio de 2026. |

El [manifiesto del módulo](https://github.com/mirkobrombin/go-module-router/blob/main/go.mod) del router antiguo también registra dependencias de [Go Relay](https://github.com/mirkobrombin/go-relay), [Go Revert](https://github.com/mirkobrombin/go-revert) y [Go Signal](https://github.com/mirkobrombin/go-signal). Una dependencia registra una colaboración entre paquetes. La guía de migración muestra qué funcionalidad pasó a Go Foundation.

## B. Versiones del compilador

| SDK | Publicado | Qué leer |
| --- | --- | --- |
| 1.0.0 | 27 de noviembre de 2026 | [Primera versión pública del SDK](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.0.0) |
| 1.1.0 | 3 de diciembre de 2026 | [Notas de la versión y código](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.1.0) |
| 1.2.0 | 4 de diciembre de 2026 | [Versión self-hosted del SDK](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) y su [compilación de publicación](https://github.com/mirkobrombin/foundation-lang/actions/runs/47264785960) |

La versión del SDK es la versión de las herramientas y los paquetes distribuidos. La versión del lenguaje gobierna la semántica del código fuente. Los manifiestos de los ejemplos eligen `language 1`. Consulta el [contrato de compatibilidad](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compatibility.md) cuando necesites saber qué garantías se aplican a un paquete, al código fuente o al ABI.

## C. Sigue leyendo

- [Especificación del lenguaje](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md)
- [Biblioteca estándar](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/stdlib)
- [Framework de aplicaciones](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0/docs/framework)
- [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md)
- [Implementación del compilador](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)
- [Checkpoints del código](../../examples/README.md)
