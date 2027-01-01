# `std.net`

`std.net` provides portable TCP streams, UDP datagrams, and local interface discovery. Host names,
local IP addresses, and transmitted text are UTF-8 Foundation Strings. Native addresses and socket
handles remain private to the runtime.

```foundation
task Connect($host String, port u64) Result<own TcpConnection, Error>
fn DeadlineAfter(duration time.Duration) Result<Deadline, Error>
task ConnectUntil($host String, port u64, deadline Deadline) Result<own TcpConnection, Error>
fn Listen($address String, port u64) Result<own TcpListener, Error>
fn OpenDatagram($address String, port u64, reuse bool) Result<own UdpSocket, Error>
fn UdpSocket.JoinIPv4Multicast(&self, group String) Result<void, Error>
task SendDatagram($socket own UdpSocket, $host String, port u64,
                  $value own bytes.Bytes) DatagramSendOutcome
task ReceiveDatagramUntil($socket own UdpSocket, limit u64,
                          deadline Deadline) DatagramReceiveOutcome
fn UdpSocket.SplitControlled($self) Result<ControlledDatagrams, Error>
fn UdpSender.ResolvePeer(self, $host String, port u64) Task<Result<UdpPeer, Error>>
fn UdpSender.SendReady(&self, peer UdpPeer, value [u8]) Result<bool, Error>
task ReceivePeerUntil($receiver own UdpReceiver, limit u64, deadline Deadline) PeerReceiveOutcome
fn UdpController.Abort(&self) bool
fn UdpPeer.Address(self) Result<String, Error>
task LocalAddresses(includeLoopback bool) Result<own collections.List<String>, Error>
fn TcpListener.Control(self) Result<own TcpListenerController, Error>
fn TcpListenerController.Close(&self) bool
task Accept(listener own TcpListener) AcceptOutcome
fn TcpConnection.Split($self) Result<StreamPair, Error>
fn TcpConnection.SplitControlled($self) Result<ControlledStream, Error>
task ReadLine(reader own TcpReader) ReadLineOutcome
task ReadLineLimited(reader own TcpReader, limit u64) ReadLineOutcome
task ReadLineLimitedUntil(reader own TcpReader, limit u64, deadline Deadline) ReadLineOutcome
task ReadLines(
    reader own TcpReader,
    limit u64,
    most u64,
    deadline Option<Deadline>
) ReadLinesOutcome
fn LineAt(lines [u8], start usize) Line
task ReadExact(reader own TcpReader, length u64) ReadOutcome
task ReadExactUntil(reader own TcpReader, length u64, deadline Deadline) ReadOutcome
task ReadExactBytes(reader own TcpReader, length u64) ReadBytesOutcome
task ReadExactBytesUntil(reader own TcpReader, length u64, deadline Deadline) ReadBytesOutcome
task ReadSomeBytes(reader own TcpReader, limit u64) ReadSomeBytesOutcome
task ReadSomeBytesUntil(reader own TcpReader, limit u64, deadline Deadline) ReadSomeBytesOutcome
task WriteAll(writer own TcpWriter, $text String) WriteOutcome
task WriteAllUntil(writer own TcpWriter, $text String, deadline Deadline) WriteOutcome
task WriteAllBytes(writer own TcpWriter, value own bytes.Bytes) WriteOutcome
task WriteAllBytesUntil(writer own TcpWriter, value own bytes.Bytes, deadline Deadline) WriteOutcome
fn ParseEndpoint(value String) Result<Endpoint, Error>
```

`ParseEndpoint` accepts `host:port` and bracketed `[IPv6]:port` strings. It rejects an empty host,
an absent or zero port, ports above 65535, trailing data, and unbracketed IPv6. `Endpoint.Address`
renders the same portable form and adds IPv6 brackets when required.

`Connect` resolves the host on the bounded blocking executor, then attempts the returned addresses
through the callback reactor. A successful call owns one connection. `Split` consumes that
connection and returns independently owned read and write halves, so one read task and one write
task can run at the same time without sharing mutable Foundation state.

`SplitControlled` also returns a `TcpController`. Its `Abort` method shuts down both socket
directions and releases the controller, which lets a full-duplex relay unblock both pending halves
before joining their tasks. Dropping the controller without aborting leaves the two halves active.

`DeadlineAfter` converts one positive duration into an absolute monotonic `Deadline`. The four
`Until` operations share that value, so a protocol can enforce one deadline across connection,
write, and multiple reads instead of resetting a relative timeout at each suspension. Reactor poll
time is derived from the nearest active deadline. `Timeout` is distinct from task `Cancelled`.
Name resolution runs on the bounded blocking executor and cannot be interrupted inside a platform
resolver call, but an expired deadline prevents the following connection attempt.

`Listen` binds one IPv4 or IPv6 address. An empty address binds the IPv4 wildcard and port zero
asks the operating system to choose an available port. `TcpListener.Port` reports the actual bound
port. `Accept` waits through the callback reactor and returns the still-owned listener beside the
accepted connection, so repeated acceptance never relies on a hidden shared lifetime.

`TcpListener.Control` creates an independently owned stop capability before the listener moves
into an accept loop. `TcpListenerController.Close` closes the listening socket, wakes every pending
accept with `Error.Closed`, and releases the controller. Dropping the controller without closing it
leaves the listener active. Servers can therefore close the controller, wait for their accept task,
and release the returned listener in that order.

`OpenDatagram` binds one IPv4 or IPv6 UDP socket. An empty address selects the IPv4 wildcard, port
zero asks the operating system to choose a port, and `UdpSocket.Port` reports the result. The
`reuse` argument enables local-address reuse before binding, as required by multicast discovery.
`JoinIPv4Multicast` accepts only a numeric IPv4 multicast address and joins it on the default
interface.

`SendDatagram` transmits one owned byte value as a single datagram and restores the socket in
`DatagramSendOutcome`. UDP payloads above 65,507 bytes return `InvalidLimit`. Host resolution and
the platform send call run on the bounded blocking executor.

`ReceiveDatagramUntil` receives at most the requested number of bytes before one absolute
monotonic deadline. Its `Datagram` contains the exact bytes plus the sender's numeric address and
port. The limit must be between 1 byte and 16 MiB. A datagram larger than the limit is truncated by
the operating system; the unread suffix is not retained.

`UdpSocket.SplitControlled` consumes the socket and returns a `Sender`, a `Receiver` and a
`Controller`, so one task can wait for datagrams while another one sends on the same socket. They
can move to other threads. A half works without the other one, and the last one closes the socket.
`UdpController.Abort` ends a receive that waits, on any thread, and every later send and receive
with `Error.Closed`. Dropping the controller without aborting leaves the two halves active.

`UdpSender.ResolvePeer` looks a host up once, in the address family of the socket, and takes the
first address. A number needs no lookup. The `UdpPeer` holds the address and the port as numbers,
can be copied and compared with `==`, and is also what a received datagram names as its sender.

`UdpSender.SendReady` sends one datagram at once and never waits. It returns false when the system
has no room for it now. No failure closes the sender, and nobody reports that the other side was not
there. An empty datagram is valid in both directions.

`ReceivePeerUntil` waits through the callback reactor, without a worker thread. Its limit and the
truncation are those of `ReceiveDatagramUntil`, and a datagram that came before the call is returned
even when the deadline is over. The outcome restores the receiver beside a `PeerDatagram` with the
bytes and the `Peer`.

`LocalAddresses` returns usable numeric addresses from active interfaces. Link-local, multicast,
and unspecified addresses are excluded. Loopback addresses are optional. Results are deduplicated
and ordered as private IPv4, public IPv4, private IPv6, public IPv6, then loopback.

`ReadLine` strips LF and one preceding CR, validates UTF-8, and caps the returned line at 16 MiB.
`ReadLineLimited` uses the caller's byte limit. The limit covers returned UTF-8 bytes, excluding
the removed line ending. `Option.None` means EOF before another line; `Some("")` is an empty line.
Invalid UTF-8 and oversized lines close the read half before returning an error.

`ReadLines` reads lines up to an empty one, at most `most` of them, each within the byte limit, and
returns them as one text with their line endings. `End` says why it stopped: the empty line came, the
stream was closed, `most` lines came, or an error. `LineAt` finds the line that starts at a place of
that text: the bytes from `Start` to before `End` are the line, and `Next` is where another one
starts.

`TcpWriter.WriteReady` writes as many bytes as the connection takes at once and returns how many
that was. It never waits. `WriteAllBytes` writes the rest.

`ReadExact` waits for exactly the requested number of UTF-8 bytes. It consumes only those bytes
and preserves any following bytes for the next read. EOF before the requested length is an error.
The zero-length operation succeeds without waiting for the peer.

`ReadExactBytes` returns an owned `std.bytes.Bytes` value and never applies UTF-8 validation. It
preserves NUL, invalid UTF-8, and every other octet exactly. `ReadBytesOutcome` restores the reader
beside the owned payload or typed error. The deadline variant has the same exact-length and EOF
rules as the text operation.

`ReadSomeBytes` waits for at least one byte and returns no more than the caller's limit. It never
validates text and preserves unread bytes for the next operation. `Option.None` means clean EOF
before another byte; a successful `Some` value is always non-empty. A zero or
platform-unrepresentable limit returns `InvalidLimit` without reading the stream. The deadline
variant applies the same contract before one absolute monotonic deadline.

`WriteAll` completes only after the whole String was transmitted. Cancellation or an I/O failure
may happen after a prefix reached the peer. Any non-success result closes the returned write half,
so callers cannot accidentally reuse a stream with an unknown protocol position.

`WriteAllBytes` transfers one owned byte value into the task, keeps its native storage alive until
the callback reactor finishes, and releases it before returning the writer. No text conversion or
copy is inserted by `std.net`. The caller can retain an independent replay value with
`bytes.Bytes.Copy` before starting the task.

`ReadLineOutcome`, `ReadOutcome`, `ReadBytesOutcome`, `ReadSomeBytesOutcome`, and `WriteOutcome`
return the owned half beside the operation result. Dropping a task still closes every owned handle
through normal deterministic cleanup. The runtime service is created on first use and stops after
its final address, connection, and request are released.

The error enum distinguishes `InvalidAddress`, `ResolveFailed`, `Refused`, `Closed`, `Cancelled`,
`InvalidUtf8`, `LineTooLong`, `AddressInUse`, `Timeout`, `InvalidLimit`, and `Io`. Connect ports must
be in the range 1 through 65535. Listen ports may also be zero. Allocation failure remains a fatal
panic.

TLS streams use the same controlled split model through `foundation.tls`.
`OpenSSLListener.Control` provides an independently owned stop capability for TLS accept loops;
closing it wakes a pending `OpenSSLAccept` before the server joins its tasks.
