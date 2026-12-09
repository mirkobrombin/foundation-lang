# Terminar la aplicación

## 10. Workers concurrentes

Para procesar varios documentos en una sola invocación, [main.fn](../examples/preview/src/main.fn) lanza tareas worker independientes y envía a cada una una ruta de salida por valor mediante un canal tipado de capacidad 1. Cada worker lee su archivo `.pending` en disco, ejecuta el generador y termina con un estado recogido por el proceso padre mediante el manejador de la tarea.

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

El padre espera todos los manejadores aunque falle un worker, devolviendo un código de salida distinto de cero solo tras completar todas las tareas lanzadas para evitar inspeccionar resultados a medio escribir.

Antes de lanzar workers, la CLI canonicaliza todas las rutas pendientes y rechaza referencias duplicadas al mismo trabajo en la misma ejecución. (La coordinación entre procesos distintos requeriría bloqueos externos de archivo o un coordinador único de cola.)

## 11. Servicios y grafos de dependencias

Usar el generador como simple función importada basta cuando es sin estado y fijo. Cuando necesita ciclo de vida propio o sustituciones en pruebas, Foundation lo modela como `service`.

[11-services.fn](../examples/checkpoints/11-services.fn) define un servicio `Renderer` con constructor, lo inyecta en una ruta y emite el plan de aplicación resuelto sin arrancar un servidor HTTP:

```sh
foundationc check checkpoints/11-services.fn
foundationc emit-app-plan checkpoints/11-services.fn -o services.json
foundationc emit-app-plan checkpoints/11-missing-provider.fn -o missing.json
```

`11-missing-provider.fn` conserva intactos firma de ruta y estructura `Renderer` eliminando la anotación de proveedor del servicio. La comprobación de tipos de la estructura pasa, pero `emit-app-plan` rechaza la compilación porque falta un proveedor para el parámetro inyectado en el grafo de aplicación—detectando al compilar la misma clase de error del capítulo 3.

## 12. Recuperación ante fallos

`submit` escribe una copia acotada de la entrada en un archivo `.pending` para que cambios posteriores en el archivo origen no alteren un trabajo ya encolado.

Como escribir `.preview` y borrar `.pending` son dos operaciones separadas en el sistema de archivos, una caída entre ambas deja los dos archivos en disco. Este estado puede reproducirse directamente:

```sh
printf 'Original\nMore text\n' > retry.txt
./preview-cli submit retry.txt retry.preview
printf 'Original' > retry.preview
./preview-cli run retry.preview
test ! -e retry.preview.pending
```

Cuando `.preview` ya existe, el worker compara sus bytes con la salida determinista calculada a partir de `.pending`:

- **Bytes idénticos:** completa la limpieza eliminando `.pending`.
- **Bytes distintos:** falla dejando intactos ambos archivos para no sobrescribir datos no relacionados.

Salidas puras y deterministas permiten comprobaciones de idempotencia byte a byte; las operaciones con efectos externos (pagos, correos, RPC) requieren un protocolo explícito con la contraparte aunque el diagrama de estados local sea idéntico. El reemplazo atómico protege archivos individuales frente a escrituras parciales bajo acceso único, no ofrece transacciones multiarchivo ni bloqueos entre procesos.

## 13. Frontera ABI C

Al integrar bibliotecas nativas existentes, propiedad y límites de búfer deben explicitarse en la frontera FFI.

[13-native.fn](../examples/checkpoints/13-native.fn) llama a una [función C mínima](../examples/checkpoints/13-native.c) que busca el salto de línea en un arreglo de bytes y devuelve el desplazamiento:

```sh
foundationc run checkpoints/13-native.fn --native checkpoints/13-native.c
```

Foundation pasa a C puntero y longitud durante la llamada sin transferir propiedad ni permitir retención del puntero. Al volver, las operaciones seguras de cadena validan el desplazamiento frente a los límites UTF-8 antes de cortar `café`.

El comentario `SAFETY` documenta la invariante manual que el compilador no puede comprobar al otro lado de C: el bucle debe permanecer estrictamente en `[0, len)`. Probar entradas de ejemplo no sustituye auditar el código C.

## 14. Empaquetado y compatibilidad

Compilar fuera del árbol de fuentes verifica que el binario generado no depende de rutas del repositorio:

```sh
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
foundationc build preview --backend c -o preview-cli-c
```

Ejecutar ambos binarios (backends LLVM y C11) desde otro directorio frente a casos de éxito, entrada ausente y trabajo cancelado (secuencia completa en [examples/README.md](../examples/README.md)). Códigos de salida distintos permiten a los scripts llamantes diferenciar errores de invocación de fallos del trabajo.

Actualizar el binario mientras quedan trabajos `.pending` en cola expone también la compatibilidad de formato: si la nueva versión cambia las reglas de salida (por ejemplo omitiendo primeras líneas vacías) cuando un worker anterior ya había escrito la salida antes de caer, la recuperación detecta un conflicto de bytes. Actualizar con seguridad exige versionar el formato pendiente, vaciar colas antes de actualizar o migrar snapshot y salida esperada conjuntamente.
