# 0071: Send and receive on one UDP socket

Status: proposed

## User problem

An audio call waits for datagrams and sends one every 20 milliseconds on the same socket.
`SendDatagram` and `ReceiveDatagramUntil` each take the whole `UdpSocket`, so a program cannot send
while it waits. Both also block a worker thread. A process has at most 256 of those, so with more
waiting sockets than that the sends wait as well.

## Design

New names in `std.net`, next to those of a TCP connection:

```foundation
fn SplitControlled($self) Result<ControlledDatagrams, Error>   // a method of UdpSocket

fn ResolvePeer(self, $host String, port u64) Task<Result<UdpPeer, Error>>   // of UdpSender
fn SendReady(&self, peer UdpPeer, value [u8]) Result<bool, Error>           // of UdpSender

task ReceivePeerUntil(
    $receiver own UdpReceiver,
    limit u64,
    deadline Deadline
) PeerReceiveOutcome

fn Abort(&self) bool                       // a method of UdpController
fn Address(self) Result<String, Error>     // a method of UdpPeer
```

`ControlledDatagrams` holds a `Sender`, a `Receiver` and a `Controller`. Each of them can move to
another thread. A half works without the other one, and the last one closes the socket.

`UdpPeer` is a numeric address with its port. It copies, and `==` compares it. A program gets one
from `ResolvePeer`, once for each peer, or from a datagram that came:

```foundation
const sent = sender.SendReady(datagram.Peer, packet) else error { return .Err(error) }
```

`SendReady` is no task and never waits. It returns false when the system has no room for the
datagram, and the program decides whether a later one is worth more. `ReceivePeerUntil` waits with
the other sockets of its thread and keeps no worker.

A socket that was split is gone, so this is rejected:

```foundation
const halves = socket.SplitControlled() else error { return .Err(error) }
const sending = spawn net.SendDatagram($socket, "127.0.0.1", 9, value)   // socket was moved
```

## Compatibility

Only new names. `SendDatagram` and `ReceiveDatagramUntil` keep their shape, their functions in the
runtime and their results.

## Diagnostics

None. A peer of the other family or with numbers that are no address is `InvalidAddress`, more than
65,507 bytes are `InvalidLimit`, and both halves report `Closed` after an abort.

## Implementation

The halves are functions of the runtime, which counts the owners of a socket as it does for a TCP
connection. An abort marks the socket and wakes the thread that waits. It does not use `shutdown`,
which does not end a wait for datagrams on every system, and it leaves the socket open as long as a
half may use it. The historical compiler does not read the new file of the library.

## Tests

`datagram-halves.fn` sends 200 datagrams while the other half waits, on the same thread and on
another one, and covers an abort from another thread, a deadline, a cancelled task, one half alone,
empty and cut datagrams, and peers that cannot be used. The network test of the runtime does the
same for IPv4 and IPv6, sends to a closed port, and lets 200 aborts meet a receive.

## Alternatives

- A task for each send keeps the shape of `WriteAllBytes`. A datagram goes out whole or not at all,
  so the task would never have a rest to wait for.
- A `ResolvePeer` of the package needs the family of the socket as an argument. The sender knows it.
- A `UdpPeer` with an address of `std.ip` reads better, but that one moves and does not copy.
