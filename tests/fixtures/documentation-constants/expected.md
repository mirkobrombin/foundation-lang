# Foundation API Reference

## Package `docs.limits`

### Constants

#### `MostUsers`

How many users fit.

```foundation
const MostUsers i32 = 10_000
```

#### `Seats`

```foundation
const Seats i32 = MostUsers * 2
```

### Functions

#### `Listen`

Waits for a connection.

```foundation
fn Listen(port i32 = 8080, host String = "localhost") i32
```
