# Versión breve

## Orígenes

- **[1. Bibliotecas Go separadas](index.html#chapter-1)**. Paquetes Go independientes para enrutamiento HTTP, trabajos en segundo plano, eventos en proceso y compensación. El repositorio y `go.mod` del router original registran cómo se conectaban.
- **[2. Go Foundation](index.html#chapter-2)**. HTTP, inyección de dependencias, binding y acciones pasaron a paquetes de Go Foundation. Las etiquetas de estructuras mantenían metadatos de ruta y dependencias junto a los manejadores, junto a API tipadas cuando el sistema de tipos de Go bastaba.
- **[3. Nombres obsoletos en etiquetas](index.html#chapter-3)**. Renombrar un proveedor manteniendo la etiqueta `inject` antigua sigue pasando `go build`. El analizador estático de Go Foundation detecta los consumidores desalineados al compilar.
- **[4. Paso a un lenguaje](index.html#chapter-4)**. Go Foundation v2 añadió un analizador, generación de código y navegación en el editor. Foundation Lang traslada estos contratos al propio compilador para que herramientas y codegen compartan un único modelo comprobado. Go Foundation v2 sigue mantenido para Go.

## El lenguaje

- **[5. Punto de entrada y código de salida](index.html#chapter-5)**. `main` devuelve `i32` usando la expresión final como código de salida del proceso. La CLI de ejemplo lee e imprime la primera línea de un archivo UTF-8 acotado.
- **[6. Errores tipados](index.html#chapter-6)**. `Result<T, E>` transporta un valor o un error. `else error` gestiona fallos con retorno temprano y `match` distingue archivos ausentes, UTF-8 inválido y exceso de tamaño.
- **[7. Propiedad explícita](index.html#chapter-7)**. Los parámetros simples toman prestado en solo lectura, `&` toma prestado de forma mutable exclusiva y `$` transfiere la propiedad. Usar una variable movida falla al compilar; `text.Copy` duplica cadenas explícitamente.
- **[8. Máquinas de estados](index.html#chapter-8)**. `state_machine` declara estados y transiciones válidas. Estados no declarados fallan al compilar; transiciones inválidas en ejecución devuelven un error tipado; `emit-fsm` exporta el grafo comprobado.
- **[9. Paquetes](index.html#chapter-9)**. El generador de vistas previas pasa a un paquete biblioteca propio, dejando E/S de archivos y códigos de salida en la CLI. `foundation.package` declara dependencias y `foundation.lock` fija la resolución.

## Arquitectura de la aplicación

- **[10. Workers concurrentes](index.html#chapter-10)**. Canales tipados transfieren rutas de trabajos a tareas worker. La CLI espera a todos los manejadores antes de salir y rechaza rutas canonicalizadas duplicadas.
- **[11. Servicios](index.html#chapter-11)**. Un constructor `service` proporciona la dependencia inyectada en la ruta. `emit-app-plan` vuelca el grafo resuelto y rechaza al compilar los proveedores ausentes.
- **[12. Recuperación ante fallos](index.html#chapter-12)**. Las entradas en cola se guardan en archivos `.pending`. Al reiniciar tras una interrupción, una salida existente idéntica completa la cola; una salida distinta produce conflicto.
- **[13. Frontera ABI C](index.html#chapter-13)**. Foundation presta un slice de bytes a C mediante puntero y longitud sin transferir propiedad y valida el desplazamiento devuelto antes de cortar la cadena.
- **[14. Empaquetado y compatibilidad](index.html#chapter-14)**. Los binarios independientes se compilan fuera del árbol de fuentes, mantienen códigos de salida distintos y gestionan trabajos en cola entre cambios de formato.

## Herramientas y compilador

- **[15. Cambios asistidos por agentes](index.html#chapter-15)**. Cambios acotados de cancelación verificados con la referencia y comprobaciones de `foundation-mcp` y pruebas en el límite de confirmación.
- **[16. FIR, LLVM y C11](index.html#chapter-16)**. El código comprobado baja a Foundation IR (FIR) tipado y luego a LLVM IR por defecto o C11 con `--backend c`. Ambos backends emiten la misma semántica de trap por desbordamiento.
- **[17. Self-hosting](index.html#chapter-17)**. El SDK 1.2.0 distribuye el compilador escrito en Foundation, compilable desde un SDK previo o desde stage0 en C++ y verificado por salida C idéntica byte a byte entre stage2 y stage3.

## Comandos

Ejecutar desde `examples` con Foundation SDK 1.2.0:

```sh
foundationc run checkpoints/05-hello.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
```

[Comandos de los ejemplos](../examples/README.md) · [Historia de bibliotecas](index.html#appendix-A) · [Versiones del compilador](index.html#appendix-B) · [Documentación](index.html#appendix-C)
