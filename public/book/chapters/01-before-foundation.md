# The Go years

## 1. Before Foundation

Foundation grew out of four separate Go libraries written for real applications: HTTP routing, background job dispatch, in-process event signaling, and operation compensation on partial failure. Each library was reusable on its own across projects.

[go-module-router](https://github.com/mirkobrombin/go-module-router) shows the earliest wiring model. Handlers were declared as structs carrying route metadata, input sources, and required services. Moving a handler between projects, however, exposed how much of its behavior depended on external registration code outside the file.

A user-lookup handler needs an ID, a user service, and a response path. Placing routing and injection metadata directly on the handler struct kept those relationships legible in one place, rather than split across separate bootstrap files.

The router's `go.mod` depended on three standalone libraries: Go Relay (background jobs), Go Revert (compensation), and Go Signal (in-process events). None of those belonged exclusively to HTTP routing, and integrating them across every new application meant repeatedly writing the same glue code. Grouping them under a common layer became the focus.

[go-module-router source](https://github.com/mirkobrombin/go-module-router) · [Go Foundation migration guide](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md)

## 2. Grouping the packages

The initial commit of Go Foundation on January 14, 2026 brought together adapters, dependency injection, hooks, and struct tags. A commit the following day added collections, error helpers, locking, options, reflection utilities, resiliency, results, and typed maps.

In the router migration, HTTP handling moved to `app/web`, the DI container to `app/di`, and request binding, OpenAPI, and actions into dedicated packages. Applications could compose all of them or use individual packages standalone.

A typical migrated handler declaration looks like this:

```go
type GetUser struct {
    _     struct{}     `method:"GET" path:"/users/{id}"`
    ID    string       `path:"id"`
    Users *UserService `inject:"Users"`
}
```

Struct tags keep route method, path, input binding, and service dependencies attached to the handler type. Where Go's type system can express the boundary directly, Go Foundation also exposes typed DI keys and typed action dispatch.

Tags still carry a fundamental limitation: an identifier inside a string literal has no compiler-checked link to its target outside the field where it appears.

[First Go Foundation revision](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) · [Early core packages](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) · [Typed APIs](https://github.com/mirkobrombin/go-foundation#typed-apis)

## 3. Stale names in struct tags

If a provider is renamed while a consumer struct keeps the old `inject:"..."` tag, the Go type `Users *UserService` remains valid and `go build` succeeds. Depending on whether the container resolves dependencies at startup or lazily per request, the mismatch fails only when the application runs or hits that route.

This happens routinely in real codebases: a refactor renames a provider key in registration or configuration, tests that stop short of full wiring stay green, and the stale tag remains valid Go syntax.

In Go Foundation v2, this can be reproduced directly in the [quickstart](https://github.com/mirkobrombin/go-foundation/tree/main/examples/quickstart):

1. Run `foundation check ./examples/quickstart` on the unmodified repository.
2. Rename the provider registration from `users` to `customers` while keeping the `inject` tags untouched.
3. `go build ./examples/quickstart` still passes, whereas `foundation check ./examples/quickstart` reports `dependency "users" is not provided in this package` on both the HTTP handler and the action.

## 4. Limits of a Go library

Go Foundation v2 added a static analyzer and code generator on top of those declarations. The analyzer catches missing providers, invalid contracts, and mismatched route fields during development; the generator emits Go type assertions and static registration code so `go build` enforces them without requiring the analyzer at build time. It also enabled editor jump-to-provider and find-consumers navigation across multi-package codebases.

The remaining friction was maintaining multiple independent parsers for the same semantics: the runtime, the analyzer, the code generator, and editor tooling all had to interpret the same tags identically.

Making those declarations part of a language solves that at the source. In Foundation Lang, the compiler parses state machines, services, and routes into one typed AST, checks what can be proven statically, and feeds the same checked model to codegen and external tools such as state-diagram generation. Regular helper code stays in ordinary functions; only application-level contracts need dedicated syntax.

Go Foundation v2 remains maintained for Go projects. Foundation Lang takes those same ideas into a standalone compiled language.

[Go Foundation v2 rewrite](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) · [Foundation application declarations](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md#application-declarations)
