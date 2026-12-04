# Terminar la aplicación

## 10. Dos workers, un trabajo para cada uno

Quiero procesar dos documentos en una sola ejecución. Antes de recurrir a un pool, quiero saber qué cruza el límite entre el comando y un worker. En esta aplicación es una ruta de salida. La ruta identifica la entrada en cola, y esa entrada está en el disco. Un worker puede tomar la ruta y leer su propio trabajo. A la CLI le queda recoger el código de salida cuando termina el trabajo.

Abre [el código de los workers](../../examples/preview/src/main.fn). Un canal tiene un emisor y un receptor. El emisor transfiere la ruta al canal, la tarea receptora la saca y el handle de la tarea permite al llamante obtener el código de salida. El canal de este capítulo tiene espacio para un valor porque cada worker recibe un trabajo. Hay dos workers independientes en el comando con dos salidas. El capítulo no promete en qué orden aparece cada resultado ni cuánto se solapan las dos tareas durante las llamadas al sistema de archivos.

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

El programa conserva los handles de las tareas hasta que terminan las dos. Si una falla, recoge igualmente el resultado de la otra. El comando puede dar a la shell un código de error sin abandonar la segunda tarea. Cuando amplíes el ejemplo, intenta conservar esa propiedad. Volver de inmediato al primer fallo parece atractivo hasta que te deja preguntándote en qué resultados puedes confiar.

Pasa el mismo trabajo pendiente a los dos workers escribiendo su ruta de dos formas distintas. El comando normaliza las rutas pendientes y rechaza el duplicado. Al leer el código puedes decir algo concreto sobre la responsabilidad. Dentro de esta ejecución, un trabajo pendiente solo se asigna a un worker. Un demonio con varios productores que comparten un directorio también necesitaría coordinación entre procesos. Esa infraestructura no nos hace falta para ejercitar la aplicación en el resto del libro.

## 11. De dónde sale un servicio

El comando funciona con una dependencia entre paquetes. Es una buena opción cuando el generador es solo una función y quien la llama puede nombrarla directamente. Supongamos que quiero que una aplicación componga un generador con su propio ciclo de vida. Quiero probar la ruta sin el generador que usará en producción y quiero enterarme de que falta una implementación mientras construyo la aplicación.

[El checkpoint de servicios](../../examples/checkpoints/11-services.fn) es un pequeño complemento a la CLI. Lee la firma de la ruta y fíjate en el parámetro inyectado. La aplicación tiene un servicio `Renderer` con un constructor. Su instancia proporciona el parámetro. El archivo declara el grafo de la aplicación y conserva un punto de entrada mínimo. Así podemos comprobar la dependencia y emitir el plan sin iniciar un servidor.

```sh
foundationc check checkpoints/11-services.fn
foundationc emit-app-plan checkpoints/11-services.fn -o services.json
foundationc emit-app-plan checkpoints/11-missing-provider.fn -o missing.json
```

El segundo archivo conserva el manejador, el nombre del tipo y el método al que llama. Convierte el proveedor en una estructura normal. La firma sigue siendo comprensible como código, pero el grafo de la aplicación ha perdido lo que proporcionaba la dependencia. Mira dónde se señala el error. Después vuelve al proveedor que renombramos en el capítulo de Go. El fallo pertenece a la misma parte del desarrollo de una aplicación, cuando una declaración local se refiere a una relación que está en otro sitio.

Para convertirlo en una técnica de prueba, da a una aplicación de prueba separada un generador que devuelva una cadena conocida y úsalo para ejercitar el código que consume el resultado. El proyecto de las vistas previas ejecuta primero la prueba más pequeña. Llama al paquete de generación con valores escogidos para ejercitar sus reglas, sin construir ningún servicio de aplicación. Las pruebas de composición empiezan a ser útiles cuando el comportamiento que se prueba depende de la composición.

Yo dejaría la CLI como está. Lee un archivo y llama a una función. Cuando añadas un ciclo de vida, un proveedor o un punto de entrada que haya que ensamblar, ahora hay un sitio donde escribir esa decisión. Usaría ese mecanismo en el punto en que le ahorre un poco de lectura a la siguiente persona.

## 12. La aplicación se para a medias

Ejecuta `submit` y cierra la terminal. La ruta que acaba en `.pending` contiene una copia de tamaño limitado de la entrada. Seguirá ahí cuando inicies un proceso nuevo. Prueba a cambiar el archivo original antes de ejecutar el trabajo. La vista previa debe reflejar la copia en cola. Si reflejara el archivo editado, un trabajo que enviaste ayer podría convertirse sin avisar en un trabajo distinto hoy.

Podemos crear una interrupción más interesante. El programa escribe la salida y luego elimina el archivo pendiente. Pregúntate qué pasa si termina entre las dos operaciones. La máquina de estados vive en el proceso. Un cambio en ese valor no puede convertir esas dos operaciones del sistema de archivos en una transacción.

Podemos recrear el punto intermedio sin intentar matar el proceso justo en la instrucción exacta. Usa nombres de archivo que no aparecieron en la sesión anterior.

```sh
printf 'Original\nMore text\n' > retry.txt
./preview-cli submit retry.txt retry.preview
printf 'Original' > retry.preview
./preview-cli run retry.preview
test ! -e retry.preview.pending
```

El worker compara el resultado existente con lo que escribiría. Si coinciden, puede terminar de actualizar la cola. Ahora prueba la misma secuencia con un valor distinto en la salida. El comando debe fallar y dejar en su sitio la copia en cola y el archivo existente. Da a quien llama la oportunidad de resolver el conflicto. Un archivo inesperado no se convierte en prueba de que el trabajo haya salido bien.

Por eso quería un programa con un archivo real en el disco para este capítulo. Lo interesante es decidir qué se puede repetir después de una interrupción. En este ejemplo la entrada en cola es estable y la vista previa es determinista, así que los bytes que ya existen pueden contestar esa pregunta. Un trabajo que cobra a una tarjeta, manda un correo electrónico o pide a otra máquina que haga algo necesita un protocolo con la otra parte. Puedes dibujar la misma máquina de estados para los dos trabajos y tener reglas de recuperación completamente distintas.

Los ejemplos usan un directorio gestionado por una ejecución del comando a la vez. Un reemplazo atómico evita que los lectores vean un archivo escrito a medias. Una transacción entre varios archivos, un bloqueo compartido por todos los procesos o una garantía de durabilidad de todo el protocolo ante un corte eléctrico requieren otras medidas.

## 13. Cruzar el límite con C

El generador que escribimos funciona en Foundation. En algún momento sigo queriendo llamar a código nativo, normalmente porque estoy integrando una biblioteca que ya existe. Entonces importa leer ese límite con la misma atención que el código a los dos lados. ¿De quién es la memoria? ¿Cuántos bytes puede leer quien recibe la llamada? ¿Puede un puntero sobrevivir a la llamada?

En [el checkpoint nativo](../../examples/checkpoints/13-native.fn) elegí un sustituto deliberadamente pequeño para una biblioteca. Una [función C](../../examples/checkpoints/13-native.c) recorre un array de bytes hasta el salto de línea y devuelve el desplazamiento. Recibe la dirección y la longitud. No guarda el puntero y el bucle nunca lee en el índice de la longitud. Es un contrato que puedo inspeccionar en una página, lo que nos permite concentrarnos en la llamada.

```sh
foundationc run checkpoints/13-native.fn --native checkpoints/13-native.c
```

La entrada contiene los bytes UTF-8 de `café`, un salto de línea y un byte más. Foundation presta el slice a C durante la llamada y recibe un número. La operación segura de texto sigue comprobando que ese número indique un límite válido en la cadena. La función C no necesita saber cómo representa o destruye Foundation una cadena.

Mira el comentario `SAFETY`. Le da algo que comprobar a quien revisa. Comprueba que el bucle se detiene antes de que el índice llegue a la longitud. Una prueba que lo llama con una cadena no te puede decir si se mantendrá dentro de todos los búferes de entrada. Esa clase de revisión es el coste de hacer una llamada nativa. Prefiero asociarla al único punto que cruza el límite.

Para la CLI que distribuimos, conservamos el generador en Foundation. El checkpoint nativo enseña a conectar con una biblioteca cuyo trabajo necesitamos mantener. En una integración real sustituiría esa pequeña función C por el wrapper de la biblioteca y mantendría las mismas preguntas sobre quién posee el resultado y de qué longitudes se fía.

## 14. Construir un ejecutable que otra persona pueda probar

Hemos ejecutado el código a medida que lo cambiábamos. Dale a la aplicación un nombre en el disco, cópiala fuera del directorio del código fuente y ejecútala allí. Debería necesitar los archivos que le pases, independientemente de dónde la construiste.

```sh
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
foundationc build preview --backend c -o preview-cli-c
```

Usa rutas de entrada y salida nuevas para cada binario. Compara el resultado, el caso de error por una entrada que falta y el comportamiento de un trabajo cancelado. [El README del ejemplo](../../examples/README.md) tiene una secuencia completa de comandos. El código de salida del ejecutable forma parte de la interfaz. Un script debería poder distinguir entre una petición incorrecta y un trabajo que falló después de que el comando lo aceptara.

Antes de cambiar cómo se escribe un resultado, deja un trabajo en cola con el programa antiguo. Aquí va un pequeño ejercicio de compatibilidad. Supongamos que la siguiente versión se salta una primera línea vacía. Puedes cambiar el generador y las pruebas en unos minutos. Ahora pasa el trabajo pendiente por el ejecutable nuevo. Si el worker anterior ya había escrito el resultado anterior, la comparación de recuperación puede encontrar un conflicto. Eso te da una decisión real de diseño. Pon una versión explícita del generador en el formato de los trabajos pendientes, vacía la cola anterior antes de actualizar o proporciona una migración que cambie juntas la copia guardada y la salida esperada.

Es la clase de cambio con la que quiero terminar el libro por el lado de la aplicación. El programa es lo bastante pequeño como para acabarlo de una sentada. Mantener un trabajo antiguo por ahí te obliga a tomarte en serio algo que un usuario real puede hacer entre dos versiones.
