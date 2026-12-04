# Los años de Go

## 1. Antes de que se llamara Foundation

Tenía una biblioteca de Go para conectar las piezas de una aplicación HTTP y otra para enviar trabajo a un worker en segundo plano. Había una para eventos dentro del proceso y otra para la compensación cuando una serie de operaciones fallaba a medias. Eran proyectos separados. Cada uno surgió de algo en lo que ya estaba trabajando, y si la siguiente aplicación necesitaba lo mismo, podía llevármelo conmigo. Durante un tiempo bastó con eso.

Todavía puedes ver cómo conectaba un manejador en [go-module-router](https://github.com/mirkobrombin/go-module-router). Registras una estructura, le dices de dónde llegan los datos y luego le das el servicio que necesita. Parece sencillo, y lo es, hasta que sacas un manejador que funciona de un proyecto y descubres qué parte de lo que hace que funcione está en código que el manejador nunca ha visto.

A menudo lo fácil era el propio manejador. Piensa en una ruta que busca un usuario. Necesita un ID, un servicio que pueda buscarlo y alguna forma de devolver el resultado. En una función normal veo las dos primeras cosas en los parámetros. En una aplicación también necesito saber de dónde viene el ID y quién proporciona el servicio. Pon esas decisiones cerca del manejador y el archivo empieza a responder preguntas que antes me obligaban a buscar en varios sitios.

El router también tenía sus propias dependencias. Mira su archivo de módulo y verás tres bibliotecas con tareas que tienen sentido por sí solas. Go Relay ejecuta trabajos en segundo plano, Go Revert se ocupa de la compensación y Go Signal publica eventos dentro de un proceso. Ninguna de esas tareas pertenece exclusivamente a un router HTTP. Cuando quería esas piezas en una aplicación, tenía que decidir cómo encajaban y luego hacer el trabajo para conectarlas. Ahora que lo pienso, esa es la parte en la que seguí trabajando.

Todo esto surgió del trabajo que ya hacía en Go. Primero llegaron las bibliotecas, luego las agrupé, y hoy algunas piezas son más fáciles de rastrear que otras. El router es un buen punto de partida porque su antiguo repositorio sigue ahí y la guía de migración de Go Foundation nos muestra las dos versiones. Un mapa de paquetes es una forma sorprendentemente buena de leer la historia de un proyecto. Cada fila dice que algo era lo bastante útil como para conservarlo, y cada cambio de límites te dice dónde la organización anterior te obligaba a hacer trabajo de más.

Dejaría abiertos los repositorios antiguos mientras avanzamos. Cuando cuentas una historia así, es tentador hacer que el destino parezca inevitable. La sensación cambia cuando abres el código y encuentras un proyecto que funcionaba, tenía usuarios y hacía las cosas de una manera perfectamente razonable. Cada paso resolvía un problema que tenía en ese momento. Algunos problemas seguían volviendo incluso cuando el código que los rodeaba había cambiado.

[Código de go-module-router](https://github.com/mirkobrombin/go-module-router) · [Guía de migración a Go Foundation](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md)

## 2. Juntar las piezas

La primera revisión del repositorio de Go Foundation está fechada el 14 de enero de 2026. Abre el árbol y mira los nombres: adaptadores, DI, hooks y etiquetas. Una revisión del día siguiente amplía el conjunto con colecciones, errores, bloqueos, opciones, utilidades de reflexión, resiliencia, resultados y un mapa. El árbol crece rápido. Vale la pena mirarlo hoy para ver qué clase de código se iba acumulando. Son cosas que una aplicación usa una y otra vez y que tiene muy poco sentido reescribir cada vez.

Piensa en la migración del router. El código HTTP pasa a `app/web`. El contenedor encuentra su sitio en `app/di`. El binding y OpenAPI tienen sus propios paquetes. Hay un paquete de acciones que puedes usar por sí solo o a través de la aplicación. Una aplicación puede usar esos paquetes juntos y quien lee el código aún puede reconocer la tarea de cada pieza.

Este es un manejador simplificado con la forma que usa la guía de migración.

```go
type GetUser struct {
    _     struct{}     `method:"GET" path:"/users/{id}"`
    ID    string       `path:"id"`
    Users *UserService `inject:"Users"`
}
```

Me gusta leer una declaración así porque las preguntas llegan en el orden en que me las hago. ¿Adónde va la petición? ¿De dónde viene el ID? ¿Quién sabe cómo encontrar a un usuario? Si solo hubiera querido reunir más paquetes, ninguna de esas preguntas sería más fácil de responder.

Aquí hay una decisión que sigue importando en Go Foundation. Una relación puede estar en una etiqueta cuando esa es la forma más natural de describir el límite. Dentro del código Go también puede vivir en una API tipada. El paquete de DI actual tiene claves tipadas, y las acciones tienen una vía de despacho tipada. Tareas distintas necesitan herramientas distintas. Una biblioteca debería dejarte usar el sistema de tipos habitual siempre que ya diga lo que quieres expresar.

También hay un coste. Un nombre dentro de una etiqueta puede tener consecuencias más allá del campo donde lo escribiste. Después de agrupar las bibliotecas, era más fácil usar esas declaraciones. Eso hizo más importante comprobarlas.

[Primera revisión de Go Foundation](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) · [Primeros paquetes del núcleo](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) · [API tipadas](https://github.com/mirkobrombin/go-foundation#typed-apis)

## 3. La dependencia que ya había renombrado

Podía renombrar una dependencia, compilar el proyecto y seguir teniendo el nombre anterior en una etiqueta. El tipo Go del campo seguía siendo válido. En otro sitio de la aplicación había cambiado el nombre del proveedor. El campo seguía pidiendo el nombre que acababa de quitar.

Puedes probar el mismo tipo de cambio. Conserva el tipo Go de `Users` y cambia solo el nombre al registrar el proveedor. Una llamada a `go build` puede aceptar ambas cadenas sin dificultad. Luego inicia la aplicación y pasa por el punto que necesita el servicio. El momento en que ves el fallo depende de cuándo compone la dependencia esa aplicación. Si la comprueba al arrancar, puedes detectarlo ahí. Si la relación se resuelve en la petición correspondiente, tienes que llegar a esa petición.

Es un ejemplo pequeño y creo que precisamente por eso vale la pena conservarlo. Hace falta poco para que resulte irritante. Una migración, un nombre que significa una cosa en un paquete y otra en la configuración, y una prueba que se queda justo antes de ejercitar el registro. Y la próxima vez que lees el manejador, el nombre sigue pareciendo perfectamente razonable.

Había varias formas de mejorar eso en Go. Podía convertir el nombre local en una clave tipada, quitar la cadena de los sitios que no la necesitaban o añadir una comprobación que entendiera las piezas que ensamblaba la aplicación. Cada opción cambia cuándo te enteras de que algo ha salido mal. Esa se convirtió en la pregunta a la que prestaba atención. Quería abrir el archivo, hacer el cambio que tenía en mente y saber qué me había olvidado mientras todavía pensaba en ese cambio.

Si lo pruebas con Go Foundation v2, usa el [quickstart](https://github.com/mirkobrombin/go-foundation/tree/main/examples/quickstart). Ejecuta primero las comprobaciones sobre el ejemplo intacto. Luego cambia el nombre literal donde se proporciona el proveedor y conserva el nombre inyectado en la petición. Vuelve a ejecutar `foundation check ./examples/quickstart` desde el checkout de Go Foundation. Con la revisión que usamos aquí, cambiar el proveedor a `customers` deja que `go build ./examples/quickstart` siga pasando. El analizador señala los campos de inyección tanto en el manejador HTTP como en la acción, y da el mismo motivo: `dependency "users" is not provided in this package`.

## 4. Hasta dónde podíamos llegar en Go

Go Foundation v2 dio a esas declaraciones un analizador y un generador. El analizador puede señalar dependencias con nombre que faltan, contratos no válidos o campos que no corresponden a su ruta. El generador puede escribir las aserciones de tipo de Go y el código de registro estático. Una vez que esa aserción es código Go, el compilador de Go puede hacerla cumplir en una compilación que nunca ha instalado el analizador. Sigo pensando que es un buen arreglo para un proyecto Go. La herramienta que lo comprueba durante el desarrollo puede quedarse fuera del módulo de ejecución.

Para mí, lo más útil fue lo que permitió hacer en el editor. Si una declaración nombra una dependencia, quiero poder ir a su proveedor. Debería poder recorrer el camino inverso y ver quién la pide. Una función así parece poca cosa hasta que te pasas el día en una aplicación con varios paquetes y la mitad de las personas que la cambian la están viendo por primera vez.

Luego estaba el coste de ampliar el sistema. Una convención tenía que significar lo mismo para el runtime, el analizador, el generador y el editor. Dar a la relación una forma que entiende el propio lenguaje cambia quién tiene que entenderla. En Foundation Lang, el compilador analiza la declaración, comprueba las partes que puede demostrar y facilita los datos comprobados a las herramientas que los necesitan. Un diagrama de estados, por ejemplo, sale del mismo grafo que compilas.

En Foundation seguirás escribiendo funciones normales. Una función que extrae la primera línea de un archivo no tiene motivo para convertirse en una declaración de aplicación. Cuando la aplicación necesita decir qué estados existen o qué transiciones se permiten, hay una ventaja concreta en dar a esa información una forma propia. Podemos comprobarla e inspeccionarla mientras sigue siendo visible como regla.

Si tu código está en Go y tienes el problema que acabamos de ver, prueba Go Foundation. Si quieres explorar qué pasa cuando las mismas ideas se convierten en funciones del lenguaje, abre una terminal. El próximo capítulo empieza con el programa más corriente que sé escribir.

[Reescritura de Go Foundation v2](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) · [Declaraciones de aplicación de Foundation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md#application-declarations)
