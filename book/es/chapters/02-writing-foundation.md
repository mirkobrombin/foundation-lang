# Escribir Foundation

## 5. El primer ejecutable

Instalar [Foundation SDK 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) y añadir su directorio `bin` a `PATH`. Los comandos siguientes se ejecutan en una shell POSIX desde el directorio `examples` del libro (en Windows adaptar sintaxis y rutas en PowerShell).

```sh
foundationc version
foundationc run checkpoints/05-hello.fn
```

En [05-hello.fn](../examples/checkpoints/05-hello.fn), `main` devuelve `i32` y su expresión final se convierte en el código de salida del proceso. Cambiar `0` por `1` mantiene stdout idéntico y devuelve un estado distinto de cero al shell.

El ejemplo guía de los capítulos 5–14 es una CLI de vista previa que extrae la primera línea de un archivo UTF-8 acotado. Extraer la primera línea es comprobable a simple vista incluso con caracteres UTF-8 multibyte, y ampliar la CLI con una cola en disco y workers expone límites reales de fallo y cancelación.

[05-first-preview.fn](../examples/checkpoints/05-first-preview.fn) lee un nombre de archivo desde los argumentos e imprime su primera línea:

```sh
printf 'Build notes\nThe full document starts here.\n' > notes.txt
foundationc run checkpoints/05-first-preview.fn -- notes.txt
```

`--` separa las opciones de `foundationc` de los argumentos del programa. El programa comprueba primero el número de argumentos y sale con estado distinto de cero si falta la ruta para que los scripts llamantes detecten errores de uso.

El programa importa tres paquetes de la biblioteca estándar: `std.fs` para lectura de archivos, `std.text` para cortes de cadena y `std.io` para diagnósticos. Quitar cualquier import hace que `foundationc check checkpoints/05-first-preview.fn` rechace el símbolo faltante en compilación.

## 6. Manejo tipado de errores

Ejecutar la primera versión con una ruta inexistente, bytes UTF-8 inválidos o un archivo que supera el límite solo produce un fallo genérico.

En [06-errors.fn](../examples/checkpoints/06-errors.fn), el lector devuelve `Result<String, fs.HostError>`. Separar la lectura del archivo de la presentación del error permite informar causas estructuradas mientras la CLI formatea el mensaje con el nombre del archivo y elige el código de salida.

```sh
foundationc run checkpoints/06-errors.fn -- missing.txt
printf '\377\n' > bad.txt
foundationc run checkpoints/06-errors.fn -- bad.txt
```

`else error` enlaza el payload de error para retorno temprano. Un `match` sobre las variantes maneja explícitamente los casos accionables (archivo ausente, UTF-8 inválido, límite superado) y asigna los errores de SO inesperados a una rama de respaldo.

Los límites de tamaño y desplazamientos de `text.Find` operan en bytes en lugar de puntos de código. `text.Find` devuelve el desplazamiento exacto en bytes del salto de línea esperado por `text.Slice`, evitando cortes dentro de secuencias UTF-8 multibyte.

## 7. Propiedad explícita

Al pasar búferes entre funciones o colas de workers, la ambigüedad sobre quién puede leer, mutar o liberar un valor produce errores difíciles de depurar.

En [07-ownership.fn](../examples/checkpoints/07-ownership.fn), los modos de parámetro hacen visible la propiedad tanto en la firma como en la llamada:

- parámetro simple: préstamo de solo lectura
- parámetro `&`: préstamo mutable exclusivo
- parámetro `$` (`finish($line)`): transferencia de propiedad (move)

```sh
foundationc run checkpoints/07-ownership.fn
foundationc check checkpoints/07-use-after-move.fn
```

[07-use-after-move.fn](../examples/checkpoints/07-use-after-move.fn) intenta leer una variable tras transferirla con `$`, y `foundationc check` lo rechaza estáticamente. Cuando dos propietarios necesitan cadenas independientes (como conservar argumentos CLI al enviar una ruta a un worker), `text.Copy` hace explícita la asignación.

## 8. Máquinas de estados

Un trabajo de vista previa pasa por cinco estados: `Queued`, `Running`, `Finished`, `Failed` y `Cancelled`. Cancelar un trabajo ya completado no debe descartar su resultado; declarar las transiciones permitidas en `state_machine` concentra esa regla en una sola declaración comprobada:

```foundation
state_machine Work {
    state Queued
    state Running
    state Finished
    state Failed
    state Cancelled

    on Start from Queued to Running
    on Finish from Running to Finished
    on Fail from Running to Failed
    on Cancel from Queued to Cancelled
}
```

[08-state.fn](../examples/checkpoints/08-state.fn) intenta cancelar un trabajo después de pasar a `Running`, y `emit-fsm` exporta el grafo comprobado:

```sh
foundationc run checkpoints/08-state.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
cat work.mmd
```

Las declaraciones de estado se comprueban en dos etapas:

- **Tiempo de compilación:** referenciar un estado no declarado falla la compilación.
- **Tiempo de ejecución:** disparar un evento incompatible con el estado actual (como `Cancel` sobre `Running`) devuelve un error tipado.

Al generarse el diagrama Mermaid desde la declaración compilada, la documentación del flujo permanece sincronizada con el código.

## 9. Extraer un paquete biblioteca

Mantener la extracción dentro del binario CLI acopla la lógica de cadenas a E/S de archivos y códigos de salida. Extraer el generador a un paquete propio permite probarlo con cadenas en memoria y reutilizarlo desde workers concurrentes.

[preview.fn](../examples/render/src/preview.fn) expone la función pura de generación devolviendo una cadena o un error de rango. Su [manifiesto](../examples/render/foundation.package) define el paquete biblioteca y el [manifiesto de la CLI](../examples/preview/foundation.package) lo declara como dependencia local.

```sh
foundationc package resolve preview
foundationc package check render
foundationc check preview
```

`package resolve` guarda la resolución en `foundation.lock`. `package check` valida un paquete biblioteca sin `main` y `check` valida la CLI dependiente. Al modificar la biblioteca conviene volver a ejecutar `package resolve` en el paquete consumidor cuando el lock queda desactualizado.

Las pruebas unitarias exponen de inmediato un caso límite: una entrada que comienza por salto de línea produce una primera línea vacía bajo la regla actual. Omitir o no líneas en blanco iniciales es una decisión local dentro de `render`, independiente del manejo de archivos.
