# La versión breve

## De dónde viene Foundation

- **[1. Las bibliotecas separadas](index.html#chapter-1)**. Creé bibliotecas de Go para aplicaciones HTTP, trabajos en segundo plano, eventos dentro del proceso y compensación. Surgieron de aplicaciones que ya estaba construyendo. El repositorio y el manifiesto del módulo del antiguo router documentan cómo trabajaban juntas algunas de esas piezas.
- **[2. Go Foundation](index.html#chapter-2)**. HTTP, la inyección de dependencias, el binding y otras responsabilidades del router pasaron a paquetes distintos de Go Foundation. Las etiquetas de las estructuras mantenían el binding, las rutas y los nombres de servicios cerca de los manejadores. También había API tipadas donde los tipos de Go podían expresar la conexión.
- **[3. El nombre antiguo en una etiqueta](index.html#chapter-3)**. Renombra el proveedor y conserva el nombre anterior en la inyección. La compilación de Go sigue pasando. El analizador puede señalar los consumidores antes de que la aplicación necesite la dependencia que falta.
- **[4. Por qué un lenguaje](index.html#chapter-4)**. Go Foundation v2 añadió un analizador, aserciones generadas y navegación en el editor. Foundation Lang da a determinadas relaciones de la aplicación una forma que el compilador entiende directamente. Las herramientas pueden usar las declaraciones comprobadas, por ejemplo, para dibujar un diagrama de estados. Go Foundation v2 sigue siendo una opción para aplicaciones Go.

## El lenguaje en un proyecto

- **[5. Un programa y su código de salida](index.html#chapter-5)**. `main` devuelve un `i32`. La expresión final proporciona el código de salida. La CLI del libro empieza imprimiendo la primera línea de una entrada UTF-8 de tamaño limitado.
- **[6. Un error que quien llama puede usar](index.html#chapter-6)**. `Result<T, E>` lleva un valor o un motivo. Usa `else error` para manejar un resultado fallido y `match` para decidir qué hacer con su payload. La CLI distingue una entrada ausente, UTF-8 no válido y archivos por encima del límite.
- **[7. Propiedad en el punto de llamada](index.html#chapter-7)**. Un argumento normal permite leer, `&` permite una edición exclusiva y `$` transfiere la propiedad. El compilador rechaza el uso de una variable transferida. Copia explícitamente cuando ambas partes del programa necesiten su propio valor.
- **[8. Estados y transiciones](index.html#chapter-8)**. `state_machine` declara el grafo permitido y genera métodos de transición tipados. Una referencia a un estado que no se ha declarado falla al compilar. Un evento aplicado a un estado actual incorrecto devuelve un error durante la ejecución. `emit-fsm` dibuja el grafo comprobado.
- **[9. Paquetes](index.html#chapter-9)**. El generador recibe texto y devuelve una vista previa. La CLI gestiona los archivos y los códigos de salida. El manifiesto declara la dependencia y el lock registra cómo se resolvió. El generador se puede probar de forma independiente.

## Terminar la aplicación

- **[10. Workers](index.html#chapter-10)**. Cada worker recibe la propiedad de una ruta a través de un canal. Quien llama recoge los dos códigos de salida aunque un worker falle. Normalizar las rutas pendientes permite a esta ejecución rechazar dos formas de escribir el mismo trabajo.
- **[11. Servicios](index.html#chapter-11)**. Un constructor de servicio proporciona el generador que usa un parámetro de ruta inyectado. El plan de la aplicación muestra la relación. Emite el plan con el proveedor eliminado para ver cómo señala el compilador la dependencia que falta.
- **[12. Recuperación](index.html#chapter-12)**. Pon en cola una copia de la entrada. Si el proceso se para después de escribir la salida, la siguiente ejecución acepta un resultado idéntico y borra el archivo pendiente. Un resultado distinto es un conflicto. El ejemplo usa un comando a la vez en su directorio de trabajo.
- **[13. El límite con C](index.html#chapter-13)**. El ejemplo nativo presta un slice de bytes durante una llamada. C recibe un puntero y una longitud, no conserva ninguno y devuelve un desplazamiento. Foundation valida el desplazamiento cuando corta la cadena.
- **[14. Entrega y compatibilidad](index.html#chapter-14)**. Construye el ejecutable fuera del árbol de código fuente, prueba el éxito y el fallo, y conserva un trabajo en cola durante una actualización. Si cambia la regla de generación, decide cómo debe manejar el ejecutable nuevo el trabajo y las salidas de la versión anterior.

## Agentes y compilador

- **[15. Un agente cambia una regla](index.html#chapter-15)**. Pídele que cancele un trabajo en ejecución antes de confirmar la salida. Usa la referencia y el verificador del SDK mediante MCP y luego lee el diff y las pruebas. El grafo de estados hace visible el cambio que se quiere hacer. El momento exacto de confirmar la salida sigue siendo una decisión de la aplicación.
- **[16. FIR, LLVM y C11](index.html#chapter-16)**. El front end comprueba el programa y lo baja a Foundation IR tipado. El backend predeterminado emite LLVM IR. El backend C11 emite C para un compilador C nativo. Inspecciona la suma de enteros comprobada en ambas salidas.
- **[17. Self-hosting](index.html#chapter-17)**. El SDK 1.2.0 distribuye el compilador escrito en Foundation. El SDK anterior puede servir de punto de partida, o el stage0 en C++ del repositorio puede hacer un bootstrap en frío. La compilación repetida compara byte a byte el C que generan stage2 y stage3.

## Pruébalo

Descarga los ejemplos y ejecuta estos comandos desde su directorio `examples` con Foundation SDK 1.2.0.

```sh
foundationc run checkpoints/05-hello.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
```

[Comandos de los ejemplos](../examples/README.md) · [Historia de las bibliotecas](index.html#appendix-A) · [Versiones del compilador](index.html#appendix-B) · [Referencia](index.html#appendix-C)
