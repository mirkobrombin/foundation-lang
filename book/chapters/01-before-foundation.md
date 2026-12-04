# The Go years

## 1. Before it was called Foundation

I had a Go library for wiring up an HTTP application and another one for sending work to a background worker. There was one for events inside the process, and one for compensation when a series of operations failed partway through. These were separate projects. Each one came from work I was already doing, and if the next application needed the same thing I could take it with me. For a while that was enough.

You can still see how I wired a handler in [go-module-router](https://github.com/mirkobrombin/go-module-router). Register a struct, tell it where the input comes from, then give it the service it needs. It looks straightforward, and it is, until you take a working handler out of one project and discover how much of the reason it works is in code the handler has never seen.

The handler itself was often the easy part. Take a route that looks up a user. It needs an ID, a service that can look them up and some way to report the result. In an ordinary function I can see the first two things in the parameters. In an application I also need to know where the ID comes from and who supplies the service. Put those decisions near the handler and the file starts to answer questions I used to answer by looking in several places.

The router had its own dependencies too. Look at its module file and you can see three libraries with jobs that make sense on their own: Go Relay runs background jobs, Go Revert deals with compensation, and Go Signal publishes events inside a process. None of those jobs belongs exclusively to an HTTP router. When I wanted those pieces in an application, I had to decide how they should meet, and then do the work that made them meet. Looking back, that is the part I kept working on.

All of this grew out of work I was already doing in Go. The libraries came first, the grouping came later, and some of the pieces are easier to trace today than others. The router is a good starting point because its old repository is still there and the Go Foundation migration guide gives us both sides. A package map is a surprisingly good way to read a project's history. Each row says something was useful enough to keep, and each change of boundary tells you where the older arrangement made you do extra work.

I would keep the old repositories open as we go. The temptation when telling a story like this is to make the destination look inevitable. It feels different when you open the source and find a working project that had users and an entirely reasonable way of doing things. Each step solved a problem I had at the time. Some problems kept coming back even after the code that surrounded them changed.

[go-module-router source](https://github.com/mirkobrombin/go-module-router) · [Go Foundation migration guide](https://github.com/mirkobrombin/go-foundation/blob/main/docs/go-module-router-migration.md)

## 2. Putting the pieces together

The first revision in the Go Foundation repository is dated January 14, 2026. Open its tree and look at the names: adapters, DI, hooks and tags. A revision the next day expands that set with collections, errors, locking, options, reflection helpers, resiliency, results and a map. The tree gets bigger quickly. The reason to look at it now is to see the kind of code that was accumulating: things an application uses repeatedly and that make very little sense to reimplement every time.

Take the router migration. HTTP code moves to `app/web`. The container gets a home in `app/di`. Binding and OpenAPI have their own packages. There is an actions package you can use on its own or through the application. An application can use those packages together, and a programmer can still recognize the job of the individual pieces.

This is a simplified handler in the shape used by that migration guide:

```go
type GetUser struct {
    _     struct{}     `method:"GET" path:"/users/{id}"`
    ID    string       `path:"id"`
    Users *UserService `inject:"Users"`
}
```

I like reading a declaration like this because the questions arrive in the order I ask them. Where is the request going? Where does the ID come from? Who knows how to find a user? If all I wanted was to make a bigger collection of packages, none of those questions would become easier to answer.

There is a choice here that still matters in Go Foundation. A relationship may live in a tag when that is the most natural way to describe the boundary. Inside Go code it can also live in a typed API. The current DI package has typed keys, and actions have a typed dispatch path. Different jobs need different tools. A library should let you use the ordinary type system wherever it already says what you mean.

There is also a cost. A name inside a tag can have consequences beyond the field where you wrote it. After grouping the libraries it became easier to use those declarations. That made checking them more important.

[First Go Foundation revision](https://github.com/mirkobrombin/go-foundation/commit/4f85be31fd) · [Early core packages](https://github.com/mirkobrombin/go-foundation/commit/6b7344f904) · [Typed APIs](https://github.com/mirkobrombin/go-foundation#typed-apis)

## 3. The dependency I had already renamed

I could rename a dependency, compile the project and still have the old name in a tag. Nothing about the field's Go type had become invalid. Somewhere else in the application, the name of the provider had changed. The field still asked for the name I had just removed.

You can try the same kind of change. Keep the Go type of `Users` and change only the name in the provider registration. A call to `go build` can accept both strings with no difficulty. Then start the app and exercise the place that needs the service. Exactly when you see the failure depends on when that app composes the dependency. If it checks during startup you can catch it there. If the relationship is resolved on the relevant request, you have to reach that request.

This is a small example and I think that is why it is worth keeping. You do not need a huge system for it to be irritating. A migration, a name that means one thing in a package and another thing in config, and a test that stopped just before registration is exercised are enough. And the next time you read the handler, the name still looks perfectly reasonable.

There were several ways to improve that in Go. I could make the local name a typed key, get rid of the string in the places that did not need it, or add a check that understood the pieces the application assembled. Each option changes where you learn that something went wrong. That became the question I paid attention to. I wanted to open the file, make the change I had in mind and be told what I had forgotten while the change was still in my head.

If you try this with Go Foundation v2, use the [quickstart](https://github.com/mirkobrombin/go-foundation/tree/main/examples/quickstart). First run the checks on the untouched example. Then change the literal provider name wherever it is supplied and keep the injected name on the request. Run `foundation check ./examples/quickstart` again from the Go Foundation checkout. Restore the provider name before following the rest of the example. With the revision used here, changing the provider to `customers` leaves `go build ./examples/quickstart` green. The analyzer points to the injection fields in both the HTTP handler and the action, with the same reason: `dependency "users" is not provided in this package`.

## 4. How far Go could take it

Go Foundation v2 gave those declarations an analyzer and a generator. The analyzer can point to missing named dependencies, invalid contracts or mismatched route fields. The generator can write the Go type assertions and static registration code. Once that assertion is Go source, the Go compiler can enforce it in a build that has never installed the analyzer. I still think this is a good arrangement for a Go project. The tool that checks it during development can stay outside the runtime module.

The more useful part for me was what it did to the editor. If a declaration names a dependency, I want to be able to go to its provider. I should be able to go the other way and see who asks for it. A feature like that sounds small until you spend your day working on an application with several packages and half of the people changing it are seeing it for the first time.

Then there was the price of extending the arrangement. A convention had to mean the same thing to the runtime, the analyzer, the generator and the editor. Giving the relation a form the language itself understands changes who has to understand it. In Foundation Lang, the compiler parses the declaration, checks the parts it can prove and supplies the checked information to tools that need it. A state diagram, for example, comes from the same graph you compile.

You will still write regular functions in Foundation. A function that extracts the first line of a file has no reason to become an application declaration. When the application needs to say which states exist, or which transitions are allowed, there is a concrete gain in giving that information a dedicated form. We can check and inspect it while it is still visible as a rule.

If your codebase is Go and your problem is the one we just walked through, try Go Foundation. If you want to explore what happens when the same ideas become language features, open a terminal. The next chapter starts at the most ordinary program I know how to write.

[Go Foundation v2 rewrite](https://github.com/mirkobrombin/go-foundation/commit/97d57a0daa) · [Foundation application declarations](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md#application-declarations)
