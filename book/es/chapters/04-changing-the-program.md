# Cambiar el programa

## 15. Dale un ticket a un agente

A veces paso más tiempo intentando que un agente de programación vuelva a la forma en que quiero que funcione el proyecto que en el cambio original. El agente puede encontrar varias maneras de añadir la cancelación. La mayoría parecerán creíbles si el ticket solo dice «añade la cancelación». A estas alturas, la parte interesante de la petición es una decisión concreta sobre los trabajos que ya han empezado.

Este es el ticket que le daría.

> Permite cancelar un trabajo de vista previa en ejecución antes de confirmar la salida. Un trabajo completado conserva su salida. Dime qué transiciones de estado cambian, qué comportamiento necesita una prueba y qué sucede si la cancelación llega después de escribir la salida. Pregunta antes de cambiar las reglas de recuperación en disco.

Abre antes [el código de los trabajos](../../examples/preview/src/jobs.fn). Le da al agente un sitio donde encontrar la regla. Una transición y una prueba nueva son fáciles de discutir en un diff. La parte difícil es qué debe pasar en el momento de la confirmación, y esa también es la parte que espero discutir con una persona. El compilador puede comprobar que la transición apunta a un estado real. Una prueba y una política precisa nos permiten decidir si el archivo aparece cuando la cancelación se cruza con la escritura.

Para una primera pasada, haz que tu agente lea el código y prepare el diff propuesto y la prueba. Para una segunda, deja disponible el MCP del SDK y pídele que compruebe los cambios propuestos usando las referencias y los diagnósticos del SDK. [La guía para agentes](https://lang.foundation/coding-agents.html) explica la integración con los clientes. El [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md) da a la herramienta reglas que puede consultar cuando las necesite. Mantén iguales el ticket y las versiones de partida si quieres comparar las dos pasadas.

Lee tú el diff. Yo miro primero el alcance. ¿El parche ha introducido otra manera de decidir en qué estado se encuentra el trabajo? Después miro qué ponen realmente a prueba los tests. Una prueba que cancela un trabajo en cola puede pasar sin llegar nunca a un trabajo en ejecución. Pide el resultado y el orden exacto de los eventos que se puso a prueba.

Escribí sobre querer que las herramientas me quiten el trabajo repetitivo y sobre limitarlas a SDK que conozco. Para eso sirve este ejercicio. Una parte mayor de las decisiones debería estar donde un agente pueda leerlas y usarlas. Las que aún faltan merecen una conversación antes de que cualquiera de los dos empiece a cambiar archivos.

[Sí, uso la inteligencia artificial](https://bromb.in/blog/yes-i-use-artificial-intelligence/) · [Más manos, la misma cabeza](https://bromb.in/blog/more-hands-same-head/)

## 16. Seguir una función hasta el ejecutable

Cuando escribes un compilador, es tentador empezar a contarlo enumerando las herramientas que usa. Prefiero empezar con una línea cuyo comportamiento conocemos los dos. En [este checkpoint](../../examples/checkpoints/16-checked-add.fn), `advanced` incrementa un `i32`. Si cambias la llamada para darle el `i32` máximo, el resultado no debe volver silenciosamente al otro extremo del rango.

El front end resuelve los tipos y comprueba las reglas del código fuente. Baja el programa a Foundation IR, o FIR. FIR es la representación tipada del propio compilador. Los dos generadores de código la consumen. Lleva información suficiente para que implementen la misma operación comprobada y señalen el mismo fallo a nivel del lenguaje, aunque los archivos que generan tengan un aspecto distinto.

```sh
foundationc emit-llvm checkpoints/16-checked-add.fn -o add.ll
foundationc emit-c checkpoints/16-checked-add.fn -o add.c
grep 'with.overflow' add.ll
```

Abre la función correspondiente en la salida C también. Lo que buscas es el resultado normal y la rama que trata el desbordamiento. La salida LLVM es LLVM IR. LLVM la convierte en código para el destino. Cuando eliges el backend C11, el compilador escribe código fuente C y el compilador C configurado lo construye. Las dos opciones nos permiten construir un ejecutable nativo. Puedes pasar `--backend c` a `build`, `run` y `test` cuando quieras ejercitar ese camino.

Foundation IR es un límite interno, así que leería el código del compilador para ver cómo se representa una operación concreta. Los archivos emitidos `.ll` y `.c` ofrecen puntos que el lector puede inspeccionar con el SDK publicado. Los dos vienen después de FIR. Si miras solo la salida LLVM, es fácil perder de vista la parte del trabajo que es específica de Foundation.

El segundo backend nos da otra forma de poner a prueba una suposición. Si la suma comprobada se interrumpe con un error en un ejecutable y devuelve un valor en el otro, merece la pena investigar. La pregunta interesante es en qué paso se perdió la información que se mantuvo en el otro.

[Implementación del compilador](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)

## 17. Cuando Foundation se compiló a sí mismo

En algún momento el compilador se convirtió en un programa que podíamos construir con el SDK anterior de Foundation. Esa circularidad resulta satisfactoria cuando ya tienes el ejecutable en tu máquina, pero para construir el primer ejecutable aún necesitas un compilador de partida. En Foundation 1.2.0, el SDK distribuye el compilador escrito en Foundation. El repositorio conserva la implementación stage0 en C++ para un bootstrap en frío y para las comparaciones de la suite de pruebas.

Esta es la ruta de compilación habitual desde [el código de 1.2.0](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0). Ejecútala en el checkout del compilador, con las dependencias de desarrollo indicadas en su README.

```sh
cmake --preset dev
cmake --build --preset dev --target foundation_selfhost_bootstrap
./build/dev/foundationc-selfhost version
```

La compilación puede usar como punto de partida el compilador de la versión menor anterior. Emite C para la primera generación de Foundation y ese compilador emite la siguiente. La segunda generación emite una tercera. La compilación compara byte a byte el C generado por las dos últimas generaciones. La comparación excluye el código emitido por el compilador inicial. La pregunta es si el compilador ha llegado al mismo resultado al volver a construirse usando el propio compilador.

Si quieres examinar un arranque en frío, configura con `-DFOUNDATION_COLD_BOOTSTRAP=ON` en un directorio de compilación separado. Esa ruta empieza por la implementación en C++ del repositorio en lugar de por el SDK anterior instalado. Requiere la toolchain de desarrollo. Conviene conservar las dos rutas porque responden a preguntas distintas sobre qué puede construir qué.

Un pequeño ejercicio para contribuir consiste en seguir un programa rechazado. Toma el checkpoint sobre uso después de la transferencia del capítulo 7, ejecuta `foundationc check` y después busca el caso de prueba correspondiente sobre propiedad en el repositorio. Localiza el diagnóstico en el código self-hosted y haz un pequeño cambio de redacción en local. Vuelve a compilar, prueba el mismo archivo con el compilador que acabas de construir y busca el mensaje nuevo y el mismo rechazo. Revierte el cambio al acabar. Cuando puedas repetir la observación, sabrás qué prueba tendrías que actualizar para un cambio real.

Sigo volviendo a la declaración del antiguo manejador Go. Intentaba dejar la información que hacía funcionar la aplicación en un sitio donde pudiera volver a verla. El compilador se ha convertido en un trabajo mucho mayor que aquellas primeras bibliotecas y puedo hacerle preguntas que ellas nunca habrían podido contestar. La que más me importa sigue siendo la misma. He cambiado esto. ¿Qué significa el cambio para el resto de mi programa?

[Versión Foundation 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) · [Implementación del bootstrap](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md#bootstrap)
