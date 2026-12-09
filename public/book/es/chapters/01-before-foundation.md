# Los años de Go

## 1. Antes de Foundation

Foundation surgió de cuatro bibliotecas Go independientes escritas para aplicaciones reales: enrutamiento HTTP, cola de trabajos en segundo plano, eventos en proceso y compensación ante fallos parciales. Cada biblioteca era reutilizable por separado entre proyectos.

[go-module-router](https://github.com/mirkobrombin/go-module-router) muestra el primer modelo de cableado: los manejadores se declaraban como estructuras con metadatos de ruta, fuentes de entrada y servicios requeridos. Al mover un manejador entre proyectos, sin embargo, quedaba claro cuánto de su comportamiento dependía de código de registro externo al archivo.

Un manejador que consulta un usuario necesita un ID, un servicio de usuarios y una ruta de respuesta. Mantener metadatos de ruta e inyección en la propia estructura del manejador hacía legibles esas relaciones en un solo sitio en lugar de repartirlas entre archivos de arranque.

El `go.mod` del router dependía de tres bibliotecas autónomas: Go Relay (trabajos en segundo plano), Go Revert (compensación) y Go Signal (eventos en proceso). Ninguna pertenecía exclusivamente al enrutamiento HTTP, e integrarlas en cada aplicación nueva repetía el mismo código pegamento. Agruparlas bajo una capa común pasó a ser el siguiente objetivo.

[Código fuente de go-module-router](https://github.com/mirkobrombin/go-module-router) · [Guía de migración a Go Foundation](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md)

## 2. Agrupar los paquetes

La primera revisión de Go Foundation del 14 de enero de 2026 reunió adaptadores, inyección de dependencias, hooks y etiquetas de estructuras. Al día siguiente se añadieron colecciones, utilidades de error, bloqueos, opciones, reflexión, resiliencia, resultados y mapas tipados.

En la migración del router, HTTP pasó a `app/web`, el contenedor DI a `app/di`, y binding, OpenAPI y acciones tuvieron paquetes propios. Las aplicaciones podían combinarlos o usarlos de forma aislada.

Un manejador migrado tiene esta forma:

```go
type GetUser struct {
    _     struct{}     `method:"GET" path:"/users/{id}"`
    ID    string       `path:"id"`
    Users *UserService `inject:"Users"`
}
```

Las etiquetas mantienen método HTTP, ruta, binding y dependencias junto al tipo del manejador. Donde el sistema de tipos de Go basta para expresar el límite, Go Foundation también ofrece claves DI tipadas y despacho tipado de acciones.

Persiste una limitación estructural de las etiquetas: un identificador dentro de una cadena literal carece de enlace verificado por el compilador fuera del campo donde aparece.

[Primera revisión de Go Foundation](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) · [Primeros paquetes core](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) · [APIs tipadas](https://github.com/mirkobrombin/go-foundation#typed-apis)

## 3. Nombres obsoletos en etiquetas

Si se renombra un proveedor mientras una estructura consumidora conserva la etiqueta `inject:"..."` anterior, el tipo `Users *UserService` sigue siendo válido y `go build` compila sin errores. Según el contenedor resuelva al arranque o por petición, el fallo aparece solo en tiempo de ejecución.

Esto ocurre con frecuencia en refactorizaciones reales: cambia la clave de registro o configuración del proveedor, las pruebas parciales siguen pasando y la etiqueta antigua sigue siendo sintaxis Go válida.

En Go Foundation v2 puede reproducirse directamente en el [quickstart](https://github.com/mirkobrombin/go-foundation/tree/main/examples/quickstart):

1. Ejecutar `foundation check ./examples/quickstart` sobre el repositorio sin cambios.
2. Renombrar el proveedor registrado de `users` a `customers` dejando intactas las etiquetas `inject`.
3. `go build ./examples/quickstart` sigue pasando, mientras `foundation check ./examples/quickstart` informa `dependency "users" is not provided in this package` tanto en el manejador HTTP como en la acción.

## 4. Límites de una biblioteca Go

Go Foundation v2 incorporó un analizador estático y un generador de código. El analizador detecta proveedores ausentes, contratos inválidos y campos de ruta incoherentes durante el desarrollo; el generador emite aserciones de tipo y registro estático en Go para que `go build` las exija sin depender del analizador. También habilitó navegación a proveedores y búsqueda de consumidores en el editor.

La fricción restante era mantener varios analizadores independientes para la misma semántica: runtime, analizador, generador y editor debían interpretar las etiquetas de forma idéntica.

Llevar estas declaraciones al lenguaje resuelve el problema de raíz. En Foundation Lang, el compilador analiza máquinas de estados, servicios y rutas en un único AST tipado, verifica estáticamente lo demostrable y entrega el mismo modelo comprobado a la generación de código y herramientas externas (como diagramas de estados). Las funciones ordinarias siguen siendo código normal; solo los contratos estructurales usan sintaxis dedicada.

Go Foundation v2 sigue mantenido para proyectos Go; Foundation Lang lleva estas ideas a un lenguaje compilado propio.

[Reescritura de Go Foundation v2](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) · [Declaraciones de aplicación en Foundation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md#application-declarations)
