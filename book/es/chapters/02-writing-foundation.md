# Escribir Foundation

## 5. El primer ejecutable

Instala el [Foundation SDK 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) para tu sistema y añade su directorio `bin` al PATH. Esta edición usa esa versión para los ejemplos. Las sesiones de terminal usan una shell POSIX y se ejecutan desde el directorio `examples` del libro, salvo que el capítulo indique otra ubicación. En Windows puedes usar el SDK desde PowerShell y adaptar los comandos de archivos y de la shell.

```sh
foundationc version
foundationc run checkpoints/05-hello.fn
```

Abre [el código](../../examples/checkpoints/05-hello.fn). El programa imprime una línea y termina con un cero. El cero vuelve a la shell como código de salida del proceso. `i32` es el tipo de retorno de `main` y la expresión final proporciona el valor automáticamente. Prueba a cambiar el cero por un uno en una copia y vuelve a ejecutarla. El texto sigue igual y la shell ve un código de salida distinto. Ese hecho está a punto de resultar más útil que el texto.

La aplicación que vamos a construir crea vistas previas de documentos. En este libro una vista previa es la primera línea de un archivo de texto UTF-8. Elegí esa regla porque podemos mirar un archivo y saber si el resultado es correcto, incluso cuando contiene caracteres que ocupan más de un byte. También nos deja una aplicación que podemos cambiar. Con unos pocos archivos puede ser una CLI. Con una cola hay trabajos que pueden fallar o cancelarse. Luego podemos pararla a medias y ver qué parte de lo que creíamos que era estado era solo una variable local.

[El siguiente programa](../../examples/checkpoints/05-first-preview.fn) lee el nombre de un archivo de entrada, encuentra la primera línea y la imprime.

```sh
printf 'Build notes\nThe full document starts here.\n' > notes.txt
foundationc run checkpoints/05-first-preview.fn -- notes.txt
```

El `--` separa las opciones de `foundationc` de los argumentos del programa en ejecución. Su slice de argumentos ve `notes.txt` como primera entrada. Comprobamos la cantidad antes de intentar leerla. Un argumento que falta es un error de uso, y un script que llama a nuestro comando puede usar el código de salida para responder.

Si tienes el programa abierto en el editor, fíjate en los tres paquetes del SDK que importa. `std.fs` lee el archivo, `std.text` interpreta la cadena que devuelve y `std.io` escribe los diagnósticos. Prueba a quitar cualquiera de las importaciones y ejecuta `foundationc check checkpoints/05-first-preview.fn` en tu copia. Hay una diferencia satisfactoria entre que te digan qué nombre falta y tener que depurar la llamada una vez que ya se ha ejecutado.

## 6. Cuando el archivo no se abre

Prueba el programa con un nombre de archivo que no existe. Luego prueba a darle un archivo con bytes que no son UTF-8 válido y después uno que supera el límite. En la primera versión obtienes un mensaje de fallo genérico. Si acabara de instalar este comando, me daría otra tarea: averiguar cuál de las cosas que le di le hizo fallar.

En [este checkpoint](../../examples/checkpoints/06-errors.fn), el error se vuelve útil para quien llama. La función que lee el archivo puede devolver `Result<String, fs.HostError>`. Si tiene éxito obtengo una cadena. Si falla obtengo un motivo y puedo usarlo para escoger un mensaje mientras tengo a mano el nombre de la entrada.

Hay dos decisiones en el ejemplo. Quien lee decide si pudo leer el archivo dentro del límite y descodificarlo como texto. El comando decide cómo presentar el error y qué código de salida devolver. Mantener separadas esas decisiones importa en cuanto la misma función tiene un llamante que prefiere reintentar en vez de imprimir.

```sh
foundationc run checkpoints/06-errors.fn -- missing.txt
printf '\377\n' > bad.txt
foundationc run checkpoints/06-errors.fn -- bad.txt
```

Guarda el diagnóstico. Vamos a hacer lo mismo cuando falle el primer worker, y quiero ver el motivo sin tener que reconstruir qué archivo estaba leyendo.

La cláusula `else error` maneja el payload de un resultado fallido y puede salir de la función antes de que el resto del código necesite el valor correcto. También ves un `match` sobre el error. Un match puede dar a cada variante su propia política. Aquí nombramos los motivos sobre los que el usuario puede actuar y usamos un caso de reserva para los demás errores del sistema de archivos. Más adelante, cuando otro componente necesite esa información, podemos devolver el enum antes de convertirlo en texto.

Aquí importa un poco de aritmética. El límite se mide en bytes. Prueba una primera línea con un carácter acentuado. `text.Find` devuelve el desplazamiento en bytes del salto de línea y ese es el desplazamiento que espera `text.Slice`. Cortar en un número arbitrario de bytes haría que el comando fallase con texto perfectamente válido. Cuando el SDK señala un problema en el límite del corte, ha detectado una suposición que merece atención.

## 7. ¿De quién es el búfer?

Supongamos que pongo texto en una cola. El worker lo necesitará más adelante. Si dos nombres en el programa parecen igual de responsables del valor, tengo que seguir las llamadas para saber cuál lo puede seguir usando. Es tedioso en un ejemplo de seis líneas y mucho peor cuando los nombres están en paquetes distintos.

Abre [el checkpoint sobre propiedad](../../examples/checkpoints/07-ownership.fn). `inspect` lee su argumento. `finish` toma posesión de una cadena, y la llamada también muestra `$line`. Una variable local mutable se puede editar mediante un parámetro `&` si la operación necesita actualizar el valor en el sitio. Estas formas te permiten leer la llamada y contestar tres preguntas distintas. ¿Quien recibe puede leer el valor, cambiarlo o quedárselo?

```sh
foundationc run checkpoints/07-ownership.fn
foundationc check checkpoints/07-use-after-move.fn
```

El segundo comando debe fallar. [La versión rechazada](../../examples/checkpoints/07-use-after-move.fn) lee la misma variable después de transferirla. Compara el diagnóstico con el pequeño programa que se acepta. El valor no hizo nada raro durante la ejecución. Encontramos el problema al comprobar el código.

¿Y si ambas partes del programa necesitan una cadena propia? Una copia como `text.Copy` hace visible esa decisión. La usaremos cuando la CLI entregue una ruta a un worker mientras los argumentos siguen siendo propiedad del punto de entrada. Copiar es trabajo, así que ayuda hacerlo donde realmente aparece la necesidad de dos propietarios.

Por eso también una de las formas más fáciles de revisar un parche de Foundation es mirar las llamadas que ha cambiado. Un marcador de propiedad tiene consecuencias. Pregunta qué componente necesita el valor después de la llamada y sigue la pista hasta donde se libera el recurso. Es la misma pregunta que haría en otro lenguaje, y aquí la respuesta tiene un sitio en el código.

## 8. ¿Qué transiciones están permitidas?

Una petición en nuestra aplicación puede esperar, empezar, terminar, fallar o cancelarse mientras espera. En cuanto añadimos la cancelación, tengo una pregunta para quien la pidió. ¿Cancelar un trabajo que ya terminó debería borrar el resultado? En esta versión, no. Vamos a poner las transiciones permitidas donde quien cambie la aplicación pueda encontrarlas.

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

Ejecuta [el checkpoint de estados](../../examples/checkpoints/08-state.fn). Intenta cancelar un trabajo después de que empiece. Luego pide al compilador el diagrama.

```sh
foundationc run checkpoints/08-state.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
cat work.mmd
```

Mira las aristas que salen de `Running`. Hay una de fallo y otra de finalización. Cancelar es una operación que solo se puede aplicar a un trabajo en cola. El compilador comprueba que los nombres de la declaración hacen referencia a estados declarados. En ejecución, la operación generada comprueba la variante actual y devuelve un error tipado cuando la transición solicitada no está disponible. Esa distinción importa. La compilación puede decir si escribí bien el grafo. El programa puede decir en qué punto del grafo está un trabajo concreto.

Prueba a quitar la declaración de `Finished` en una copia y deja la transición en su sitio. El compilador tiene un motivo para rechazar el archivo antes de que ejecutes nada. Restáurala y vuelve a ejecutar el ejemplo original. La cancelación no válida sigue siendo un caso de ejecución. Necesitarás las dos comprobaciones en una aplicación que acepta peticiones de un usuario.

El diagrama sale de la declaración comprobada. Quien revisa puede ponerlo junto al diff en vez de pedirle a quien escribió el código que dibuje otra vez el flujo.

## 9. Extraer un paquete

La CLI conoce los códigos de salida y las rutas. El algoritmo de la vista previa necesita una cadena. Mientras esas tareas estén en el mismo archivo, es fácil dejar que el algoritmo dé por hecho que todo el que lo use tiene una terminal o un archivo en el disco. Un worker ya nos da un motivo para mantener el algoritmo independiente.

Abre [el generador de vistas previas](../../examples/render/src/preview.fn). La función exportada recibe texto y devuelve una vista previa o un error de rango. Importa las operaciones de texto que necesita. Podemos ejercitarla en una prueba con un valor en memoria. [El manifiesto de la aplicación](../../examples/preview/foundation.package) nombra ese paquete como dependencia local, y el generador tiene [su propio manifiesto](../../examples/render/foundation.package).

```sh
foundationc package resolve preview
foundationc package check render
foundationc check preview
```

La resolución registra la dependencia elegida en el lock de la aplicación. La comprobación del paquete del generador funciona con un paquete sin `main`. Comprobar el ejecutable ejercita la importación que usa de verdad la aplicación. Si cambias el código del generador y el compilador dice que el lock no coincide, vuelve a resolver la aplicación antes de comprobarla. Es algo útil de observar mientras los dos paquetes aún te caben en la cabeza.

Prueba a llamar al generador con una cadena que empieza por un salto de línea. Según la regla que escribimos para el libro, la primera línea está vacía. Ese es un resultado válido. Si tu aplicación debería saltarse las líneas vacías, tienes un cambio que discutir y un caso pequeño que probar. Cambiar el generador no obliga a quien lee esa prueba a saber cómo gestiona el comando un archivo que no se puede abrir.

Existe la tendencia a extraer algo porque parece que podría resultar útil. Aquí esperé a que hubiera otro llamante. Eso me dio una respuesta mejor sobre qué poner en la interfaz y qué detalles debía conservar la aplicación. Es un pequeño eco de la forma que vimos en la primera parte del libro.
