# Cambiar el programa

## 15. Cambios asistidos por agentes

Peticiones vagas como "añade cancelación" llevan a un agente a inventar transiciones arbitrarias y reglas de recuperación improvisadas. Los tickets acotados fijan invariantes exactos y exigen aprobación antes de alterar la persistencia:

> Allow a running preview job to be cancelled before the output is committed. A completed job keeps its output. Tell me which state transitions change, which behavior needs a test, and what happens if cancellation arrives after the output write. Ask before changing the on-disk recovery rules.

Señalar directamente [jobs.fn](../examples/preview/src/jobs.fn) ancla el cambio a la máquina de estados. Conectar el servidor MCP del SDK ([guía para agentes](https://lang.foundation/coding-agents.html)) expone sin conexión la referencia del lenguaje, el [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md) y diagnósticos del compilador (`foundation-mcp verify .`).

Al revisar el parche conviene comprobar dos puntos:

1. **Alcance:** que el diff no haya introducido indicadores de estado paralelos fuera de `state_machine`.
2. **Pruebas:** que las pruebas cubran la cancelación de un trabajo en estado `Running` y el límite posterior a la escritura, no solo un trabajo en `Queued`.

[Sí, uso inteligencia artificial](https://bromb.in/blog/yes-i-use-artificial-intelligence/) · [More hands, same head](https://bromb.in/blog/more-hands-same-head/)

## 16. FIR, LLVM y C11

En [16-checked-add.fn](../examples/checkpoints/16-checked-add.fn), `advanced` incrementa un `i32`. Como el desbordamiento entero genera un trap en Foundation, pasar el máximo `i32` debe atrapar en lugar de desbordarse en silencio.

Tras comprobar tipos y propiedad, el front end baja el programa a Foundation IR (FIR), representación intermedia tipada que codifica flujo de control, transferencias de propiedad, limpieza y semántica de desbordamiento. Ambos backends parten de FIR produciendo comportamiento equivalente en LLVM IR y C11:

```sh
foundationc emit-llvm checkpoints/16-checked-add.fn -o add.ll
foundationc emit-c checkpoints/16-checked-add.fn -o add.c
grep 'with.overflow' add.ll
```

`add.ll` muestra intrínsecos LLVM de desbordamiento (`with.overflow`), mientras `add.c` emite una rama explícita en C11. Pasar `--backend c` a `build`, `run` o `test` compila con la cadena C. Comparar ambos backends sirve como prueba diferencial: una divergencia entre binarios LLVM y C11 apunta a un error de lowering bajo FIR.

[Implementación del compilador](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)

## 17. Self-hosting

El SDK 1.2.0 distribuye el compilador escrito en Foundation (`foundationc`). El repositorio conserva el compilador stage0 en C++ para bootstrap en frío y pruebas diferenciales.

Desde una copia del [código fuente 1.2.0](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0):

```sh
cmake --preset dev
cmake --build --preset dev --target foundation_selfhost_bootstrap
./build/dev/foundationc-selfhost version
```

Partiendo de la versión menor anterior como semilla, la compilación genera stage1 vía C, usa stage1 para emitir stage2 y stage2 para emitir stage3, verificando salida C idéntica byte a byte entre stage2 y stage3 (comprobación de punto fijo independiente de la semilla).

Configurar con `-DFOUNDATION_COLD_BOOTSTRAP=ON` en un directorio limpio arranca desde el stage0 C++ del repositorio en lugar de un SDK precompilado.

Para seguir un diagnóstico de principio a fin, ejecuta `foundationc check` sobre el ejemplo de uso tras movimiento del capítulo 7, localiza la cadena de error en las fuentes self-hosted, modifícala localmente, recompila `foundation_selfhost_bootstrap` y verifica el nuevo mensaje antes de revertir.

[Versión Foundation 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) · [Implementación del bootstrap](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md#bootstrap)
