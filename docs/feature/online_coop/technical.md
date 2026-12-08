# Online co-op: technical notes

**Status:** open PR #278 (phases 1 and 2 of the plan below) · **Commits:** none · **Last checked against:** 4e2d87e

## Goal

Let a second player join a Fable II session **from another machine**, using the
game's own co-op netcode rather than a new one: the GOTY executable this
project recompiles still contains the whole online co-op and Orb
implementation, and it still asks the runtime for the network it needs.

This folder covers the whole route. The change in it is only phase 1 (the
trace and the names); every later phase gets its own commit and its own
section here.

## Why the game's own netcode is the route

Three findings, all read in the generated code and the SDK, decide the design:

**1. The netcode is in the binary.** The recompiled XEX imports the full Xbox
360 secure-socket surface -- not just BSD sockets but `XNetRegisterKey`,
`XNetXnAddrToInAddr`, `XNetConnect`, `XNetGetConnectStatus`, `XNetQosListen`
and the overlapped `WSASendTo`/`WSARecvFrom` pair. Above them sit the game's
own layers, some already named: `Network_HandleMessage_8237DE18` is a switch on
**270** message types reached from `"CECNetwork"`, with
`Network_DropClient_8230FEB0`, `Coop_MoveGoldToPlayer1_82413620` and
`OrbGift_Apply_8238D4A8` around it. Nobody has to write entity replication for
two players: it is already compiled in, and it is host-authoritative (the
partner's gold moves to player 1 at the end, dropping a client saves).

**2. Only nine calls are missing.** Of the 35 net entry points the game uses,
six are `REX_EXPORT_STUB` in the runtime and three more answer "no":

| Entry point | State in `thirdparty/rexglue-sdk/src/kernel/xam/xam_net.cpp` |
| --- | --- |
| `XNetRegisterKey`, `XNetUnregisterKey` | `REX_EXPORT_STUB` (line 1047, 1055): log a line and return **without setting r3** |
| `XNetConnect`, `XNetGetConnectStatus` | `REX_EXPORT_STUB` (line 1036, 1041): same -- the status the game polls is whatever r3 held |
| `XNetUnregisterInAddr` | `REX_EXPORT_STUB` (line 1054) |
| `WSAGetOverlappedResult` | `REX_EXPORT_STUB`: how the game collects an overlapped send or receive |
| `XNetXnAddrToInAddr` | implemented, returns 1 (failure) and writes no out parameter (line 481) |
| `XNetInAddrToXnAddr` | implemented, returns 1 (line 488) |
| `XNetGetTitleXnAddr` | implemented, answers `127.0.0.1` with a constant `0xCC` MAC (line 438) |
| `XNetQosListen` | has an entry, whose whole body is `return X_ERROR_FUNCTION_FAILED` (line 560). Counted as implemented in an earlier version of this table; it is not |

The other 26 -- `socket`, `bind`, `sendto`, `recvfrom`, `select`, the
overlapped send and receive themselves -- are real, over real OS sockets
(`thirdparty/rexglue-sdk/src/system/xsocket.cpp` holds native handles). So the
packets have a stack to travel on; what they lack is an **address**: a peer's
`XNADDR` never becomes an `IN_ADDR`, and the secure association that should
follow never reports connected.

**3. The dynamic path is dead, so the imports are the whole contract.**
`Net_XNetStartupDispatch_82CF99B8` and `Net_WSAStartupDispatch_82CFA970` ask
`XamGetSystemVersion` and, on `0x200A3200` or newer, resolve the export out of
a module handle and call through that pointer instead of the import. This
runtime's `XamGetSystemVersion` returns 0
(`thirdparty/rexglue-sdk/src/kernel/xam/xam_info.cpp:154`), so the branch is
never taken and the static import always runs. Implementing the imports is
therefore sufficient -- there is no second entry point to chase.

## The layer the game reaches the network through

Every net call the game makes goes through one of the XDK's title-side
wrappers: 37 functions for those 35 entry points, all named `Net_*` in
`fable_2_manifest.toml` by this change. 31 of them are the same three
instructions -- shift the arguments up one register, put the `XNCALLER_TITLE`
id (1) in r3, tail-call the import (`XNCALLER_TITLE` is `xam_net.cpp:56`).
`Net_WSASendTo_82CFABD0` and `Net_WSARecvFrom_82CFAB40` do the same but open a
frame, because those calls take nine arguments and the last two travel on the
stack. `XNetStartup` and `WSAStartup` are two functions each, because of the
version dispatch above.

Their callers group into three clusters, which is what phase 1 is meant to
confirm or correct in a running game:

| Cluster | What it calls | Likely role |
| --- | --- | --- |
| `0x822Exxxx` / `0x822Fxxxx` | `sendto`, `recvfrom`, `XNetRegisterKey`, `XNetXnAddrToInAddr`, `XNetQosListen`, `XNetQosRelease`, `XNetGetConnectStatus` | The console-to-console peer layer: session keys, QoS probes, unconnected UDP. This is where co-op and Orbs should live |
| `0x82FExxxx` / `0x82FF3xxx` | overlapped `WSASendTo`/`WSARecvFrom`, `WSAGetOverlappedResult`, `XNetConnect`, `XNetRandom` | A second, overlapped UDP path with its own connect call |
| `0x82C7xxxx` / `0x82D5Cxxx` | `listen`, `accept`, `connect`, `select`, `__WSAFDIsSet` on streams | TCP servers and clients -- the shape of a development/telemetry channel, not of gameplay |

The cluster boundaries are Verified (they are the call graph of the generated
code); which cluster is co-op and which is the dev channel is **Inference** from
the call shapes, and the trace is how it gets settled. One wrapper,
`Net_select_822C5C00`, sits in the game's own address range rather than with
the others at `0x82CFxxxx`, which is a linker detail and nothing more.

`System_XamFrameTick_82184D38` is among the callers of
`XNetGetTitleXnAddr` and `XNetXnAddrToMachineId`, but the run below shows each
of them called exactly once, from the net layer's own startup -- so the frame
tick asks only on some condition, not every frame.

## What a run shows

A Release build started with `FABLE2_NET_TRACE=1` and left at the main menu for
50 seconds, with nobody touching the controls (2026-12-04, Windows, RTX 3080
Ti, `logs/fable_2_025.log`): **16 trace lines, and the game has its gameplay
socket open before the title screen finishes.**

```
[net] #1 XNetStartup dispatch (XNCALLER 1) -> 0x0 from 82C81970
[net] #1 XNetStartup(params=7015FD80) -> 0x0 from 82C81970
[net] #1 WSAStartup(version=0x2) -> 0x0 from 82CF9BB8
[net] #2 WSAStartup(version=0x2) -> 0x0 from 82CF9BB8        (a second thread)
[net] #1 XNetGetTitleXnAddr() -> 0x4 ina=127.0.0.1 online=0.0.0.0:0 enet=CC:CC:CC:CC:CC:CC id=00000000 from 822EB0FC
[net] #1 XNetXnAddrToMachineId(ina=127.0.0.1 ...) -> 0x1 from 822EB114
[net] #3 WSAStartup(version=0x202) -> 0x0 from 82C819C0
[net] #1 socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP) -> 0xf8000040 from 822EB1C0
[net] #1 bind(0xf8000040, 0.0.0.0:1001) -> 0x0 from 822EB1FC
[net] #1 ioctlsocket(0xf8000040, cmd=0x8004667e) -> 0x0 from 822EB234
[net] #2 socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP) -> 0xf80000f4 from 822F9320
[net] #2 bind(0xf80000f4, 0.0.0.0:1002) -> 0x0 from 822F9374
[net] #2 ioctlsocket(0xf80000f4, cmd=0x8004667e) -> 0x0 from 822F93C0
```

What that settles:

- **The net stack comes up on its own, at boot, with nobody asking for co-op.**
  `XNetStartup` and `WSAStartup` succeed.
- **The console-to-console socket is real and bound.** The first socket is
  `IPPROTO_VDP` -- protocol 254, the 360's "voice and data" protocol, which a
  title only opens to play with another console -- bound to port **1001**, and
  the bind **succeeded** (`-> 0x0`). A second plain-UDP socket takes port
  **1002**. `cmd=0x8004667E` is `FIONBIO`: both are put in non-blocking mode.
  So packets arriving on 1001 already have a socket to land on; the layer above
  simply has no peer to talk to.
- **The `0x822Exxxx` cluster is the peer layer.** Every one of those calls comes
  from it (`822EB1C0`, `822EB1FC`, `822F9320`, ...), which turns that row of the
  cluster table from inference into fact. The `0x82C7xxxx`/`0x82D5Cxxx` TCP
  cluster did not open anything in 50 seconds, which fits "development
  channel".
- **The identity is the stub's.** `XNetGetTitleXnAddr` answers `127.0.0.1`, a
  `0xCC` MAC and an all-zero online id, with status `0x4`
  (`XNET_GET_XNADDR_STATIC`), and `XNetXnAddrToMachineId` answers 1 ("not
  signed in to Live"). Two machines doing this would both believe they are
  `127.0.0.1` with identical MACs, which is the first thing phase 2 has to fix.
- **Nothing polls while idle.** No `recvfrom`, no `select`, no
  `WSAGetLastError` in the whole 50 seconds: the receive loop starts with a
  session, not with the process. The trace is quiet enough to leave on.

What it does **not** settle: no `XNetRegisterKey`, `XNetXnAddrToInAddr` or
`XNetConnect` was reached, because nothing asked to join a session. Getting the
game as far as asking -- which may mean getting past the Live sign-in gate
first -- is the next thing to find out.

## The plan

Phases, each its own commit, each answering something before the next starts:

1. **Name the layer and watch it (this change).** 37 manifest names and a
   guest-side trace, because the six calls that decide whether a peer
   connection happens are the quietest ones in the build: a stub logs one line
   and the three `XNet*` association calls never even set a return value. Until
   a run says which cluster wakes up and in what order, every later phase is
   guesswork.
2. **A receive that works, and an identity.** Done here: the overlapped receive
   no longer makes the game shut its own net stack down, and the machine has an
   identity of its own instead of the loopback address and `0xCC` MAC every copy
   is told it has. Still to do, and no longer in the SDK but here: a table
   mapping `XNADDR` to `ip:port` so `XNetXnAddrToInAddr` and its inverse work;
   `XNetRegisterKey` and `XNetConnect` succeeding; `XNetGetConnectStatus`
   reporting connected. No encryption: both ends are emulated, so the payload
   stays plaintext.
3. **Direct connect on a LAN, through the invite door.** A `[net] coop_peer`
   setting, an XN_LIVE_INVITE_ACCEPTED delivered to
   `Live_PumpNotifications_822CAD30`, an `XINVITE_INFO` carrying that peer's
   XNADDR, and the four association calls answered so the address becomes a
   real one. See "The route a join actually takes" below: this replaces the
   earlier idea of answering `Session_Search_82CF96A0`, which nothing calls
   unless the game is already looking for friends. This is the phase that
   proves the thesis: two machines, no server, no accounts.
4. **A second local profile in the runtime.** The joining player has no XUID of
   their own -- the runtime hosts one profile -- so they would play on the
   host's heroes. A guest user with its own `XamUserGetSigninState`, name and
   XUID is what lets them bring their own hero and carry gold and XP home. This
   is already on the follow-up list of `docs/feature/enable-coop/`.
5. **Off the LAN.** A rendezvous service, UPnP or a forwarded port, and a relay
   for the NATs that punching cannot open. Worth speaking an existing
   protocol rather than inventing one.

Phase 5 is a separate project and should stay one, so co-op does not wait on
infrastructure. Everything before it is work in **this** repository alone --
see the next section.

## Why almost none of this needs an SDK change

The first plan for phase 2 was an SDK pull request, which would have meant a
submodule bump before co-op could be built from a clean checkout (the pain
`docs/feature/enable-coop/` records). It turned out to be needed exactly once,
for one bug five lines long, and the reason is worth keeping: everything the
game *asks* goes through a guest function this project can override, but what
the runtime then does with the answer is below that boundary. The byte order of
a destination address is on the far side of it, and phase 3 found it the hard
way ("The one thing below the guest boundary" below).

For everything else:

- The **net calls** go through the 37 `Net_*` wrappers named above, so a strong
  definition in `src/core/hotfunc/net/` replaces any of them and
  `__imp__Net_*` is still the original.
- The **session calls** do too, and this change names all fourteen of them
  `Session_*` (see the manifest section "The guest session layer"). Each resolves
  its handle with `XamSessionRefObjByHandle`, fills a message buffer and posts it
  to app 251 (XGI) with its own `0x000B00xx` id -- the ids
  `xgi_app.cpp` switches on and today only logs. Phase 3 can answer them here
  rather than in the runtime:

  | Wrapper | Message | Wrapper | Message |
  | --- | --- | --- | --- |
  | `Session_Create_82CF8EC8` | `0x000B0010` | `Session_Search_82CF96A0` | `0x000B0016` |
  | `Session_Delete_82CF9130` | `0x000B0011` | `Session_SearchByID_82CF9780` | `0x000B001B` |
  | `Session_JoinLocal_82CF91E0` | `0x000B0012` | `Session_Modify_82CF9078` | `0x000B0018` |
  | `Session_JoinRemote_82CF9288` | `0x000B0012` | `Session_ArbitrationRegister_82CF9480` | `0x000B001A` |
  | `Session_LeaveLocal_82CF9330` | `0x000B0013` | `Session_WriteStats_82CF98F8` | `0x000B0025` |
  | `Session_LeaveRemote_82CF93D8` | `0x000B0013` | `Session_FlushStats_82CF9858` | `0x000B0026` |
  | `Session_Start_82CF9558` | `0x000B0014` | `Session_End_82CF95F0` | `0x000B0015` |

  `Session_JoinRemote_82CF9288` is the one that admits another machine's player.
  The local and remote halves of a pair post the same id and are told apart by
  which slot of the buffer they fill (the XUID array at +8, or the user-index
  array at +12) -- the same test `xgi_app.cpp` makes. **`0x000B0013` has no case
  in the runtime at all**, so both leave calls are silently dropped today.
- When an override needs something the runtime *does* implement, it can call the
  import directly: `rexruntime.def` exports `__imp__NetDll_recvfrom` and the
  rest, and `rex::CallFrame` (`rex/hook.h`) exists for exactly such side calls.
  That is how the receive below works.

The cost is that this stays Fable II's own fix rather than one every ReXGlue
title gets. For `WSARecvFrom` that is worth saying out loud: the runtime's
version is wrong for any title that uses overlapped sockets, and it is still
worth fixing upstream one day. For the rest, "only for Fable II" is the point.

The one exception, `XSocket::SendTo`, could have stayed on this side too -- an
override can write a byte-reversed address into guest memory and let the
runtime reverse it back -- and that is exactly why it did not. A workaround
like that makes the runtime's bug load-bearing: the next person to fix it
upstream breaks co-op, and nothing in this repository would say why.

## Phase 2: the one error code that shuts the net stack down

The trace found the blocker, and it is not any of the stubs. The second peer
layer (`0x82FExxxx`, the VDP socket on port 1000) brings itself up about a
minute after a world loads, issues one overlapped `WSARecvFrom`, and gets

```
[net] #3 socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP) -> 0xf8000154 from 82FEF778
[net] #3 bind(0xf8000154, 0.0.0.0:1000) -> 0x0 from 82FEF7B8
[net] #3 ioctlsocket(0xf8000154, cmd=0x8004667e) -> 0x0 from 82FEF7DC
[net] #1 WSARecvFrom(0xf8000154, 1 buffer(s)) -> -1 ... from 82FEF5AC
[net] #1 WSAGetLastError() -> 0 from 82FEF5B8
[net] #1 closesocket(0xf8000154) -> 0x0 from 82FEF82C
[net] #1 WSACleanup() -> 0x0 from 82FF6104
[net] #1 XNetCleanup() -> 0x0 from 82FF6108
```

-- seven calls, start to finish, in the same millisecond. The runtime's
`NetDll_WSARecvFrom_entry` is a hardcoded `return -1` that sets no last-error
code (`xam_net.cpp`, inherited from Xenia: *"we're not going to be receiving
packets any time soon"*). Its caller `sub_82FEF510`, read in the generated code,
does this with that:

```
if (WSARecvFrom(...) != -1)        -> take the datagram, go round again
error = WSAGetLastError()
if (error == 997)                  -> ERROR_IO_PENDING: outstanding, wait
if (error == 10040 || == 10054)    -> WSAEMSGSIZE / WSAECONNRESET: go again
otherwise                          -> release the buffer and shut it all down
```

`0` is none of those, so every session tears this layer down a minute in. **One
wrong error code is what stops Fable II's online receive loop** -- not the
missing XNADDR registry, not the stubs, which is the opposite of what the plan
assumed.

### What the fix is

`[net] online_coop` (new, default `false`). With it on, three of the 37
overrides do more than forward (`src/core/net_online.h`,
`src/core/net_errors.h`):

- **`Net_WSARecvFrom_82CFAB40`** does the receive out of the parts of the
  runtime that work: it reads the caller's first `XWSABUF`, calls
  `__imp__NetDll_recvfrom` (implemented, and it propagates the real Winsock
  error) through a `rex::CallFrame`, and on success writes the byte count into
  the caller's out parameter and returns 0. The caller's success path reads
  exactly those two things, so completing synchronously is enough and there is
  no overlapped completion to emulate.
- **`Net_WSAGetLastError_82CFAC30`** answers the error that receive armed: 997
  when nothing had arrived (`WSAEWOULDBLOCK`, or the runtime's silence), the
  real code otherwise. The slot is per-thread and one-shot
  (`src/core/net_errors.h`), so a code can never answer a later call.
- **`Net_WSAGetOverlappedResult_82CFAAE8`** answers `FALSE` for the receive's
  own request. The layer polls it with this call, and it is one of the six stubs
  -- it returns without setting r3, so the poller (`sub_82FEF680`, read in the
  generated code) took the leftover `0x1` for "completed", wrote the 0 bytes it
  also got into its buffer's length field and ran its receive handler on an
  empty datagram ~95 times a second. Since the receive above never leaves an
  operation outstanding, "nothing completed" is the true answer, and the poller
  then does the one thing it was going to do anyway: issue the next receive.

  **Only that request**, though. The same layer polls its *sends* through the
  same call with a different `OVERLAPPED` (`sub_82FEE920`, at the object's +356
  where the receive's is at +408) and reads a `FALSE` there as a send failure,
  going on to report an error. So the receive remembers the pointer it was given
  and everything else forwards to the runtime as before. A first attempt
  answered every caller and was wrong for exactly that reason; the send poller
  never ran in a one-machine session (nothing to send without a peer), so a run
  would not have caught it.

With `online_coop` off, both forward to the original and the game behaves
exactly as it did before -- including tearing the stack down.

### What a run shows, with it on

Same scenario as before -- Release build, `FABLE2_NET_TRACE=1`, boot, load save
slot 1 through `tools/run_scenario.py`, then wait past the point where the
teardown used to happen (2026-12-04, `logs/fable_2_027.log`, 126 seconds of
session):

```
[net] #3 socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP) -> 0xf8000184 from 82FEF778
[net] #3 bind(0xf8000184, 0.0.0.0:1000) -> 0x0 from 82FEF7B8
[net] #3 ioctlsocket(0xf8000184, cmd=0x8004667e) -> 0x0 from 82FEF7DC
[net] #1 WSARecvFrom(0xf8000184, 1 buffer(s)) -> -1 ... [online_coop]
[net] #1 WSAGetLastError() -> 997 [online_coop]
[net] #1 WSAGetOverlappedResult(0xf8000184, ov=40071198, wait=0) -> 0x1 (0 bytes)
   ... and round again, 12032 times in 126 seconds
```

(That `-> 0x1` is from before the third override below. A later run with it in
place reads `-> 0x0 (0 bytes) ... [online_coop]`, still with no teardown, 11264
receives and zero `[error]` lines.)

- **No teardown.** Not one `closesocket`, `WSACleanup` or `XNetCleanup` from
  `0x82FEF82C` / `0x82FF6104` / `0x82FF6108` in the whole session, where before
  all three fired within a millisecond of the first receive. The socket stays
  bound on port 1000 with its receive outstanding.
- **The rate is the game's own.** 12032 receives in 126 s is ~95 a second, so
  this is the layer's per-tick poll, not a spin: no measurable cost, and the
  trace's volume rule kept it to 55 printed lines.
- **The session was otherwise healthy:** the scenario passed (save loaded,
  Bowerlake, Lua answering) and the log has zero `[error]` lines.

### What it does not do

Nothing yet routes a *peer* to that socket: `XNetXnAddrToInAddr` still fails,
`XNetGetTitleXnAddr` still answers loopback, and no session is ever created. So
the claim is exactly as narrow as the run: the layer stays up, listening, with
nothing to hear.

The run also newly exposed `WSAGetOverlappedResult` on the hot path, which is
why the third override exists -- that one is fixed here rather than left for
later. What is left:

- **A synchronous completion never signals the `OVERLAPPED`.** The success path
  in `sub_82FEF510` does not wait on it, and the poller is now answered
  directly, but the rest of that layer has not been read, so a third consumer of
  those events would not see them.
- **The other five stubs are still stubs.** None of them has been reached yet,
  because nothing has asked for a peer.

## Phase 2b: an identity of its own

`XNetGetTitleXnAddr` is how a title asks "who am I on the network?", and both
runs above show the runtime's answer: `ina=127.0.0.1`,
`enet=CC:CC:CC:CC:CC:CC`, `id=00000000`. That is the same answer on every
machine, so two copies of the game believe they are the same console -- and the
MAC in particular is what 360 network code derives its own machine identity
from (the runtime's own comment notes that RakNet fails outright on a zero
one). `XNetXnAddrToMachineId` then refuses outright, returning 1 ("not signed
in to Live").

With `online_coop` on, two more overrides fill that in from
`src/core/net_identity.h`:

- the MAC becomes `02:xx:xx:xx:xx:xx` -- `02` is the "locally administered"
  bit, which is exactly what an address this code invents is, where `0xCC`
  claims to be a real vendor's -- with the rest a 64-bit FNV-1a hash of the
  computer name;
- the online id's 20 bytes come from the same hash, mixed per byte and forced
  odd so none of them is zero;
- `XNetXnAddrToMachineId` answers success with that hash as the machine id,
  but **only for an XNADDR carrying this machine's own online id**. Another
  machine's is still refused, because recognising one needs the peer table
  phase 3 brings.

A 45-second main-menu run with it on (`logs/fable_2_030.log`) shows both calls
answered:

```
[net] #1 XNetGetTitleXnAddr() -> 0x4 ina=127.0.0.1 online=0.0.0.0:0
         enet=02:18:31:54:7F:D5 id=A321657B from 822EB0FC [online_coop]
[net] #1 XNetXnAddrToMachineId(... enet=02:18:31:54:7F:D5 id=A321657B)
         -> 0x0 from 822EB114 [online_coop]
```

-- a locally administered MAC where six `0xCC` bytes used to be, a non-zero
online id where zero used to be, and success where the refusal used to be. Zero
`[error]` lines.

Two things it deliberately does not do:

- **The address stays the runtime's loopback.** Finding this machine's LAN
  address needs an API the host does not link today (`iphlpapi` or winsock),
  and a direct-connect design does not need it: the peer's address comes from
  configuration, not from the peer's own XNADDR. Phase 3 can revisit it with a
  reason.
- **The status flags stay as the runtime set them** (`XNET_GET_XNADDR_STATIC`),
  and that is a decision the experiment below settled rather than a thing left
  undone.

### The experiment that says the gate is elsewhere

The status `XNetGetTitleXnAddr` returns is how a title decides whether it is on
Live at all: the runtime answers `XNET_GET_XNADDR_STATIC` (`0x4`) only, where a
console that really is online also sets `ONLINE` (`0x80`). Claiming it is one
line, so it was tried on its own (not committed), with a full run behind it:
boot, save slot 1 through `tools/run_scenario.py` (PASS), 135 seconds,
`logs/fable_2_031.log`.

```
[net] #1 XNetGetTitleXnAddr() -> 0x84 ina=127.0.0.1 online=0.0.0.0:0
         enet=02:18:31:54:7F:D5 id=A321657B from 822EB0FC [online_coop]
```

The game took the `0x84` without complaint -- and did **nothing new with it**.
Across 219 trace lines there was still not one `XNetRegisterKey`,
`XNetXnAddrToInAddr`, `XNetConnect`, `XNetQos*`, `sendto` or `WSASendTo`, and
not one `Session_*` call; the callers that appeared were exactly the same set as
without it. Zero `[error]` lines, so nothing broke either.

So **"the game does not believe it is online" is not what stops it looking for
a peer.** The gate is something else, and the candidates in order of
cheapness to check are:

1. **The sign-in state.** The runtime's `UserProfile::signin_state()` returns a
   hard-coded 1, "signed in locally", never 2, "signed in to Live"
   (`thirdparty/rexglue-sdk/include/rex/system/xam/user_profile.h:221`). A title
   that wants Live asks `XamUserGetSigninState`, and
   `docs/feature/enable-coop/` already shows how much of Fable II's co-op
   depends on that answer. `FABLE2_XAM_TRACE=1` (`xam_diag.h`) logs every
   `XamUser*` call with its user index, which is how to see what it asks and
   what it does with the answer -- without writing any code.
2. **A privilege check.** `XamUserCheckPrivilege` for multiplayer, which the
   runtime answers its own way.
3. **The menus themselves.** No run so far has gone anywhere near a co-op or
   Orb menu entry: the scenario loads a save and sits there.
   `OptionsGame_SetOnlineRowsVisible_828D7470` decides whether the online rows
   are shown at all, out of a `GuiScreens_Find_823381B8` lookup rather than any
   sign-in check (read in the generated code, not yet followed through), and
   the Orb options (`OptionsGame_FillOrbs_828D7808`: Off / Friends / All) are
   the player-facing switch for the feature. Driving those menus and watching
   the trace is the obvious next run.

## Phase 2c: the sign-in state is the gate, and it opens

Both earlier experiments said what the gate is *not*: claiming
`XNET_GET_XNADDR_ONLINE` changed nothing, and nothing in four runs ever reached
for a peer. The remaining candidate was the one `docs/feature/enable-coop/`
already names: the runtime's `UserProfile::signin_state()` returns a hard-coded
**1**, "signed in locally", and never 2, "signed in to Live".

So `Xam_GetSigninState_82CBC150` -- the game's `XamUserGetSigninState` thunk,
named by this change -- now answers 2 for user 0 while `[net] online_coop` is
on (`src/core/hotfunc/net/OnlineSignIn.cpp`). Users 1-3 keep the runtime's
answer, so nothing here invents a second player.

**It opens the gate.** The comparison needs no control run, because the line
that gives it away is logged at *error* level and would have shown in the
earlier logs if it had happened:

| Run | `online_coop` | sign-in | XLiveBase failures | `XGIUserSetContextEx` | peer calls |
| --- | --- | --- | --- | --- | --- |
| `fable_2_029` ... `032` | on | 1 (untouched) | **0** | 0 | none |
| `fable_2_033` | on | **2** | **1778** | 126 | **`XNetQosListen`** |

What the game does once it believes it is on Live, in order:

1. **Publishes presence.** `XGIUserSetContextEx` for three contexts, 57 times
   each: title contexts `4` and `5` both set to `0x10`, and `0x00008001`
   (`X_CONTEXT_PRESENCE`) set to 0.
2. **Polls its sign-in state.** `XamUserGetSigninState` goes from 2 calls in a
   session to **2264**, about 25 a second: this is an online state machine
   turning over, not a one-off check.
3. **Advertises itself for QoS.** `XNetQosListen(kid=0, data=820A0420, len=14,
   bps=0, flags=0x5)` from `0x822EFA68` -- **the first peer-facing call this
   project has ever seen the game make.** `flags=0x5` is
   `XNET_QOS_LISTEN_ENABLE | XNET_QOS_LISTEN_SET_DATA`: "answer probes, and
   here are 14 bytes to answer them with". That is a title saying *I am here,
   come and find me*.
4. **Asks Xbox Live something, 21 times a second, for ever.** XLiveBase message
   `0x00058035`, which `xlivebase_app.cpp` does not handle: it falls through to
   the default, logs `Unimplemented XLIVEBASE message` at error level and
   returns `X_E_FAIL`. The game retries and retries.

### Gate one answered: the advertise is accepted, and nothing else moves

`Net_XNetQosListen_82CF9B28` now returns success while `online_coop` is on
instead of forwarding to the runtime's one-line failure. The trace says so:

```
[net] #1 XNetQosListen(kid=0000000000000000, data=820A0420, len=14, bps=0,
         flags=0x5) -> 0x0 from 822EFA68 [online_coop]
```

And that is the whole of it. Comparing the two runs call for call
(`fable_2_033`, the advertise refused, against `fable_2_034`, accepted), every
other count is the same: the same callers, the same 14 `recvfrom` polls, the
same 31 `select`s, no session message, no key, no connect. The XLiveBase
message keeps going out 21 times a second.

So this is a prerequisite removed rather than a domino falling: a console that
cannot advertise could never be found, but the advertise is not what the state
machine is waiting on. (An earlier reading of this run claimed `recvfrom` was
new; it was not -- it is in both runs, and the comparison above is the one that
settles it.)

### What the XLiveBase message is, as far as it is known

The one the game repeats is posted by `XLiveBase_Call58035_82CFAFF0`, named
here along with three of its neighbours: it marshals seven arguments into a
40-byte block and posts message `0x00058035` to app 252 (`0xFC`, XLiveBase)
through `XMsgInProcessCall`, with a buffer length of 0.

Its only caller is a 529-line state machine at `0x8238E7D8`, switching on a
state field at its argument's +32, which in state 3 builds a query with a
1024-byte result buffer. It sits among the Orb code (`OrbGift_Apply_8238D4A8`
is at `0x8238D4A8`, and the "gift failed" path just below it), which makes the
**Orb system** -- "see your friends' worlds" -- the likely owner of this loop:
with the game believing it is on Live, it asks about friends, is refused, and
asks again. That attribution is Inference from the address neighbourhood and
the caller chain; the state machine itself has not been read.

Two of its neighbours are worth having named too:
`XLiveBase_GetAcceptedInviteInfo_82CFA080` posts `0x00058023`, which is how a
title collects an invite accepted from the Guide -- the route an invited player
would arrive by -- and the runtime refuses that one as well.

### Gate two answered: the loop moves on, and asks the next question

`XLiveBase_Call58035_82CFAFF0` is answered here rather than refused
(`src/core/hotfunc/net/OnlineXLiveBase.cpp`): the result buffer is zeroed, the
written-size set to 0, and the call succeeds -- the answer a console with
nothing to say would give. The copy that follows then copies an empty string,
the index moves on, and the state machine finishes its pass instead of
returning `E_FAIL`.

**It advances.** The refusals did not stop; they changed message:

| Run | answered | refused message | count |
| --- | --- | --- | --- |
| `fable_2_033`, `034` | nothing | `0x00058035` | 1778, 1968 |
| `fable_2_035` | `0x00058035` | **`0x0005000A`** | 3572 |

Three distinct keys went through the answered call (`820A8440`, `820A8454`,
`820A84C4`) before the machine moved to its next question. Nothing else
changed: still no session message, still no peer call beyond the QoS
advertise, no crash, the save loaded normally.

`0x0005000A` goes out through a different wrapper, `sub_82CFA6E8`, which the
same Orb state machine calls and which builds its message id at runtime
(`r4 = (r8 << 16) | low`) rather than from a constant -- so it is a general
XLiveBase sender the Orb code drives, not a one-message wrapper like the four
named above. What `0x0005000A` asks has not been read.

### What this method is, and its limit

Three gates have now been opened the same way: find the call the game is stuck
on, answer it the way the console would, run, and see which question comes
next. It has produced a real map of Fable II's online start-up -- sign-in,
presence, QoS advertise, a string fetch, and now whatever `0x0005000A` is --
and each step was confirmed against a control run.

What it is not is a working Live. Each answer after the sign-in state is a
guess at the *shape* of a reply, not its meaning: the strings are empty, the
QoS probe nobody answers, and the game is being told a service exists behind
calls that have nothing behind them. The honest reading of
`fable_2_035` is "the game got further", not "co-op is closer to working" --
that only becomes true when a second machine is on the other end, which is
phase 3. Walking further down this chain is worth doing to find where it
leads, but every answer added this way is a debt to be repaid with a real
implementation or removed.

## The route a join actually takes, and why phase 3 should use it

Walking the Orb chain one answer at a time raises a fair question: where does
it end? The Orb feature is *presence* -- seeing friends' worlds -- and there
are no friends behind any of these stubs, so it may well finish initialising
and stop. Reading upwards from `Session_Create_82CF8EC8` says the same thing
from the other side: its callers dissolve into the net layer's own state
machine and the frame tick within four levels, so there is no "host a co-op
game" function to call.

There is a third way in, and it is the one the console itself used:
**an invite**.

`Live_PumpNotifications_822CAD30` (named by this change) pumps
`XNotifyGetNext` and switches on the notification id --
`0x02000001` XN_LIVE_CONNECTIONCHANGED, `0x02000003`
XN_LIVE_LINK_STATE_CHANGED, and `0x02000002`
**XN_LIVE_INVITE_ACCEPTED**, which does this:

```
XLiveBase_GetAcceptedInviteInfo_82CFA080(user, obj+1380)   // fill the invite
[obj+1464] = the user index
if ([obj+1396] == 0x4D5307F1) [obj+1468] = 1               // an invite is pending
```

`0x4D5307F1` is Fable II's own title id -- the game's save folder is named
after it -- and `obj+1396` is `obj+1380 + 16`, which in the XDK's
`XINVITE_INFO` is `dwTitleID`. So the structure the game fills at `obj+1380`
is an `XINVITE_INFO`, and the field right after the title id is an
`XSESSION_INFO`: a session id, **the host's XNADDR**, and the key exchange key.

That is the whole of what a joining console needs, delivered through the
game's own front door:

| Step | What it needs | Where it stands |
| --- | --- | --- |
| 1. Deliver XN_LIVE_INVITE_ACCEPTED | A notification the game's pump will see | `Live_PumpNotifications_822CAD30` is a guest function, so it can be answered here |
| 2. Fill the `XINVITE_INFO` | Title id (known), a session id and key (ours to pick), and the host's XNADDR (from a setting) | `XLiveBase_GetAcceptedInviteInfo_82CFA080` is already named and already refused by the runtime, so answering it is the same kind of override as the others |
| 3. Turn that XNADDR into an address | The peer table phase 2 left undone: `XNetXnAddrToInAddr`, `XNetRegisterKey`, `XNetConnect`, `XNetGetConnectStatus` | All four are overrides in the same file |
| 4. Carry the traffic | `sendto`/`recvfrom`, already real | Already working |

None of it needs the Orb chain, the friends list, or a menu -- and none of it
needs an SDK change. **This is what phase 3 should build**, and the
`[net] coop_peer = "<host>"` setting the plan has carried since the start is
exactly the one piece of information step 2 is missing.

### The gates this leaves

- **XLiveBase `0x0005000A` is refused**, 3572 times in a run, and that is what
  the Orb state machine is waiting on now. Its sender is `sub_82CFA6E8`, which
  the same machine calls.
- **Nothing answers a QoS probe.** The advertise is accepted now, but no code
  in this project replies to a peer's probe with those 14 bytes. That only
  matters once there is a peer, which is phase 3.

Both are answerable in this repository: the message senders are guest wrappers
(`sub_82CF6B60`, `sub_82CF9D38`, `sub_82CFA080`, `sub_82CFAD60`, `sub_82CFAFF0`
call `XMsgInProcessCall`), and `Net_XNetQosListen_82CF9B28` is already an
override.

### The cost, and why it stays off by default

2606 error-level log lines in 90 seconds, almost all of them that one XLiveBase
message. Nothing crashed and the save loaded normally, but a build with
`online_coop` on now fills its log with a failing Live call -- which is the
honest state of things: the game is trying to go online and the runtime has
nothing behind it. It is a reason to keep the switch off until the two gates
above are answered, not a reason to stop telling the truth about the sign-in
state.

## Phase 3: the invite, and what came back

Phase 3 builds the route the section above describes, and it is in three
pieces: tell the game an invite was accepted, answer the question it asks next,
and stop saying no to the calls that turn an invite into a peer.

`[net] coop_peer` carries the one thing none of that can invent -- where the
other machine is. `"host"` or `"host:port"`, empty by default, read only while
`online_coop` is on.

### Telling the game an invite was accepted

`fable2_hook_coop_invite_notification` is a mid-asm hook at `0x822CAD50`, the
instruction after the pump's `XNotifyGetNext` in
`Live_PumpNotifications_822CAD30`. When the pump polls and the runtime says
"nothing", the hook answers `0x02000002` XN_LIVE_INVITE_ACCEPTED instead:
notification id into the pump's own id slot, zero into its parameter slot, and
`r3 = 1` so the pump reads it as a notification it got.

It fires once per session, and not before 20 seconds after the first poll, so
the world and the net layer are up when the join starts. A hook is the right
shape here: the pump is a loop the frame tick drives, and the notification has
to appear *between* two of its instructions, not around the whole function.

### Answering what it asks next

`XLiveBase_GetAcceptedInviteInfo_82CFA080` is what the pump calls on seeing
that notification, and the runtime refuses it. The override fills the
`XINVITE_INFO` the pump reads:

| Field | Offset | What goes in it |
| --- | --- | --- |
| `xuidInvitee` | +0 | this machine's own id |
| `xuidInviter` | +8 | the peer's, derived from its address |
| `dwTitleID` | +16 | `0x4D5307F1`, which is the test the pump makes |
| `XSESSION_INFO` | +20 | `XNKID` session id (8), the host's `XNADDR` (36), `XNKEY` (16) |
| `fFromGameInvite` | +80 | 1 |

The session id and key are meant to be derived from **both** machines, sorted,
so two pointed at each other compute the same ones without anything to agree
through -- no matchmaking service, no handshake before the handshake.
`src/core/net_invite.h` has the layouts and that derivation.

**That part does not work yet, and the loopback runs could not show it.**
`WriteInvite` calls `SessionIdFor(peer.address, Identity().machine_id)`, and
`machine_id` is a hash of the *computer name* (`src/core/net_identity.h`), not
an address. So machine A computes `sorted(B's address, hash("PC-A"))` and
machine B computes `sorted(A's address, hash("PC-B"))` -- two different session
ids. With one machine there is only one of them, so every run so far agreed
with itself.

What it needs is the pair of *addresses*, which means a machine knowing its own
-- and it does not: the runtime answers `XNetGetTitleXnAddr` with `127.0.0.1`,
which phase 2b deliberately left alone. The cheap way to get it needs no
library: a UDP socket `connect()`ed to the peer sends nothing, and
`getsockname()` on it reports the local address the routing table would use to
reach that peer. Resolved once at startup in host context (the way
`InitializeGameLocales()` is) and cached, so the hook and the override stay
free of I/O, that gives both sides `sorted(own, peer)` and the same id.

Until then the two-machine case has a known reason to fail at the handshake,
since the session id is how both ends tell which conversation a packet belongs
to.

### Letting the association succeed

With an invite in hand the game walks the peer table, and every call in it was
answering "no". While `online_coop` is on:

- `XNetXnAddrToInAddr` answers with the address the `XNADDR` carries. On a
  console the answer is an opaque handle the secure stack resolves; here the
  sockets underneath are real, so that address *is* where the packets have to
  go.
- `XNetRegisterKey`, `XNetUnregisterKey`, `XNetUnregisterInAddr` and
  `XNetConnect` are accepted. There is nothing to secure -- both ends are
  emulated and the payload is plain -- so "done" is the honest answer, and the
  runtime's stubs do not even set a result.
- `XNetGetConnectStatus` reports `XNET_CONNECT_STATUS_CONNECTED` (2), which is
  what the game polls for after `XNetConnect`.

### What the runs showed, in order

With `coop_peer` pointed at a port on this machine, three runs in a row each
moved the join one step further.

**The invite arrives (`fable_2_036`).** The game asked for the invite, which
means the notification reached the pump; the `XNADDR` and session id came back
to `XNetXnAddrToInAddr` exactly as written, which means the `XINVITE_INFO`
layout is right; and it sent eight 3-byte datagrams at the configured peer.
Its `recvfrom` polling went from a few calls a session to thousands: the co-op
receive loop was running and waiting.

**The association succeeds (`fable_2_037`).** With the peer-table calls
answered:

```
[net] #1 XNetXnAddrToInAddr(ina=127.0.0.1 online=127.0.0.1:7777
         enet=02:01:00:00:7F:00 id=0101017F, kid=0F0000017F543118)
         -> 0x0 ina=127.0.0.1 from 822EFB28 [online_coop]
[net] #1 sendto(0xf8000040, 304 bytes, 127.0.0.1:1001) -> 304 from 822EB998
[net] #2 sendto(0xf8000040, 136 bytes, 127.0.0.1:1001) -> 136 from 822EB998
```

The 3-byte probes became a 304-byte message and a 136-byte one. That is the
game's own co-op protocol, not a retry: it had an address it believed in and
sent the real thing at it. And still nothing came back, through two and a half
minutes of polling.

Two things that run settled for a two-machine test, both from the trace rather
than from guesswork:

- **The port is not negotiable and does not need to be configured.** The game
  sends to port **1001**, the title's own play port, which is also the port its
  co-op socket binds -- not the `wPortOnline` the invite carries. So
  `coop_peer` only has to name the other machine's address.
- **The derived session id arrives intact**, which is what makes two machines
  able to agree on a session with no service between them.

### The one thing below the guest boundary

Nothing came back because nothing could: the datagrams were not going where the
trace said they were.

`XSocket::SendTo` in the runtime built its destination by copying the members
of an `N_XSOCKADDR_IN` into a native `sockaddr_in` one at a time. Those members
are `rex::be`, so the bytes in that struct are *already* in network order --
which is why `Bind()` and `Connect()` hand the struct to the socket call
unchanged. Reading a `be<>` member instead converts it to host order, and the
copy reversed both fields: **127.0.0.1:1001 left the process as
1.0.0.127:59651**. UDP has nothing to report back, so `sendto` returned the
full byte count and the game saw a successful send every time.

`RecvFrom` had the matching half: it converted the sender's address (`ntohl`)
but not the sender's port, so a peer on 1001 would have been reported on 59651
-- and anything the game replied to that peer would have gone to the wrong
port.

This is the kind of bug that hides: every layer reports success, the trace
(which reads the guest's own buffer, before the runtime touches it) prints the
address the game asked for, and only the far end knows it never heard anything.
It was proven before it was fixed, by compiling the runtime's three assignment
lines against the real `rex::be` and printing the bytes that came out:

```
what the guest asked for:  port bytes=03 E9 (port 1001)  addr bytes=7F 00 00 01  -> 127.0.0.1
Bind()/Connect() cast:     port bytes=03 E9 (port 1001)  addr bytes=7F 00 00 01  -> 127.0.0.1
SendTo() builds:           port bytes=E9 03 (port 59651) addr bytes=01 00 00 7F  -> 1.0.0.127
SendTo() with the swap:    port bytes=03 E9 (port 1001)  addr bytes=7F 00 00 01  -> 127.0.0.1
```

The fix is in the SDK (`thirdparty/rexglue-sdk`, rexglue-sdk#54):
`SendTo` casts the struct through like `Bind` and `Connect` do, so there is no
conversion left to get wrong; four `static_assert`s pin the layout agreement
that cast rests on; `RecvFrom` gains the `ntohs`; and
`tests/unit/system/xsocket_address_test.cpp` checks the invariant from the raw
bytes. `LoadSockaddr` and `StoreSockaddr` in the runtime's `xam_net.cpp` have
the same mistake but are unreferenced, so they were left alone.

**With that fixed (`fable_2_038`), the exchange completes:**

```
[net] #1 sendto(0xf8000040, 304 bytes, 127.0.0.1:1001) -> 304
[net] #2 sendto(0xf8000040, 136 bytes, 127.0.0.1:1001) -> 136
[net] #1 recvfrom(0xf8000040, up to 1277 bytes) -> 304 from peer 127.0.0.1:1001
[net] #2 recvfrom(0xf8000040, up to 1277 bytes) -> 136 from peer 127.0.0.1:1001
[net] #3 sendto(0xf8000040, 404 bytes, 127.0.0.1:1001) -> 404
[net] #3 recvfrom(0xf8000040, up to 1277 bytes) -> 404 from peer 127.0.0.1:1001
```

All six lines inside one millisecond. The peer is this machine -- `coop_peer`
is the loopback address and 1001 is the port the game's own socket binds -- so
the game received its own handshake, and **answered it**: a 404-byte message it
only sends in reply to something. The transport is end to end: an invite the
game believes, an association it accepts, and its own protocol running over
real UDP in both directions.

After that it falls back to a 3-byte probe once a second, which is what should
happen. The peer is itself: the same machine id, the same session, its own
hello coming back. There is nothing further one machine can show.

Because of this run, `recvfrom` now prints **any** receive that returned a
payload, whatever the sampling rule says. The loop polls thousands of times a
session and nearly always gets nothing, so at first-8-then-every-256 the three
lines above would have been invisible -- and a count of them in a log is a
floor, not a total.

## Phase 4: a way to ask, and two peers on one machine

Phase 3 left two things that any amount of reading could not settle. A player
had no way to start a co-op session -- the join fired on a timer, which is a
surprise rather than a feature -- and the session id was derived wrongly in a
way only a second machine could expose. Both are answered here, and the second
one needed a second machine, so one was built out of the machine there was.

### Asking for it: the game's own main menu

`src/menu/main_menu.cpp` already adds items to the front-end menu
(`FrontMenu_Populate`, one `ExpandableMenu_SpawnButton` per item, chosen items
coming back through `FrontMenu_HandleEvent`). That is the right surface: on a
console the invite came from the Guide, which is not here, so the player needs
somewhere to ask.

Two items, because a direct connect has two sides that need different things
(`src/menu/coop_menu.h`):

| Item | What it does |
| --- | --- |
| **Host Online Co-op (`<address>`)** | Nothing but be read. The game is already listening; a host joins nobody. The label carries this machine's address, which is the one thing a friend cannot work out for themselves |
| **Join Online Co-op (`<peer>`)** | Asks for the invite. The pump hands it over at its next poll and the game joins `[net] coop_peer` |

Both are hidden unless `[net] online_coop` is on, so a normal build's menu is
untouched. The join item reads **"set [net] coop_peer first"** when there is no
readable peer, rather than being a button that does nothing, and
**"Joining `<address>`..."** once it has been asked for -- one join per session.

Two small additions to the menu mechanism made that possible: a `MenuItem` may
now carry a `text(locale)` hook, for a label that can only be built at runtime,
and a `visible()` predicate, for an item that belongs to a feature nobody
turned on.

### Asking for it from the console

`coop [join|host]` in the f2 console does the same, and exists for two
reasons: a scenario cannot choose a main-menu button, and "nothing happened"
needs somewhere to look.

```
f2> coop
[coop] online_coop on, this machine 192.168.0.12, peer 192.168.0.40,
       sending at port 1001, binding with shift 0, join not asked for
```

That one line is the answer to almost every co-op question, which is why it
says all of it: whether the feature is on, the address to give a friend, the
peer this machine will join, the two ports, and whether a join has been asked
for. The same line is logged once at startup by `InitializeNetEndpoint()`, so a
log from someone else's machine answers it too.

### Knowing our own address, and the session id that needed it

Phase 2b left this machine's *address* at the runtime's `127.0.0.1` on purpose:
nothing needed it, because a peer's address comes from configuration. The
session id needed it, and `WriteInvite` had papered over that by mixing the
peer's address with this machine's **id** -- a hash of the computer name. So A
computed `sorted(B's address, hash("PC-A"))` and B computed
`sorted(A's address, hash("PC-B"))`: different sessions, and invisible to every
run, because every run was one machine pointed at itself.

`src/core/net_endpoint.h` answers it without the adapter-enumeration API that
comment was waiting for. A UDP socket `connect()`ed to an address sends nothing
at all -- on a datagram socket `connect` only records where sends would go --
and `getsockname()` then reports the local address the routing table picked for
that destination. That is also the right answer on a machine with several
addresses: it is the one the packets will leave from.

Two of them are worked out, once, in host context
(`Fable2App::OnConfigurePaths`, where `InitializeGameLocales()` already runs)
and cached in atomics, so the guest-thread callers touch nothing:

- `OwnAddress()` -- toward the configured peer, for the session id.
- `HostAddress()` -- toward `198.51.100.1`, which is TEST-NET-2 (RFC 5737) and
  routed nowhere, so it picks the default route without pretending to talk to
  anyone. This is what the Host menu item shows.

`SessionFor(peer)` is now `SessionIdFor(OwnAddress(), peer.address)`, and when
the lookup failed the peer's address stands in for both halves: both sides know
*that*, so they still agree, and a join is not refused over a socket call that
did not work. `tests/native/test_net_endpoint.cpp` checks the symmetry that the
first version broke -- a property of two addresses, which no single-machine run
can show.

### Two instances on one machine, as two peers

The remaining question -- does a real peer answer? -- needed two machines.
There is one, so the test makes two peers out of it. Three environment
variables, test instrumentation like `FABLE2_NET_TRACE` and not configuration,
because a second machine needs none of them:

| | What it does |
| --- | --- |
| `FABLE2_COOP_PORT_SHIFT=10` | every port this process binds, plus 10. Two instances cannot both bind 1001 |
| `FABLE2_COOP_PEER_PORT=1011` | send co-op traffic at this port instead of 1001, so it reaches the other instance |
| `FABLE2_COOP_AUTO_INVITE=1` | join without a player asking, 20 s in -- what stands in for choosing the menu item |

The shift is applied in the `bind` override and the destination in the `sendto`
override, each writing the port into the guest's own `XSOCKADDR_IN`, calling the
original, and putting the game's value back -- the game may read its own buffer
again and should find what it wrote. The destination is only ever moved for the
configured peer's address, never for other traffic.

The shift also goes into the machine identity hash, or both instances would
claim to be the same console -- which is the exact bug `net_identity.h` exists
to fix, and it would have been reintroduced by the test harness rather than
tested by it.

Each instance needs its own folder, because the f2 console's transport is a
file (`<root>/console/in.txt`), the log names are sequential, and both would
otherwise write the same saves. The second root is a handful of copied files
plus a **junction** for `data`, which is 6.6 GB and identical.

One thing the harness nearly recorded as a fact and should not have: a run
where the `boot` scenario helper failed was blamed on the two new main-menu
items moving the rows it navigates. They do not. `boot` presses Down until the
highlight actually moves (it watches `onDirtyHighlight` bursts) and gives up
after ten tries, so extra items cost it nothing -- and a run with co-op on
loaded a save perfectly well once the instance was not sharing a boot with a
second one. The failures were two instances starting together and the scenario
arriving before the menu did.

### What two peers showed, and the two bugs only they could show

The first run with two instances got further than any before it and then stuck
in a way that was new: the guest sent its handshake, **the host received it from
the right port, and never answered**. Nothing failed; the host simply had
nothing to say. Two derivations were wrong, and one machine pointed at itself
could not have shown either.

**The session id** (above): the two sides computed different ones.

**The identities**, which is what kept the host silent. `net_identity.h`
derived this machine's MAC and online id from the computer name's hash, while
`WriteXnAddr` derived the *peer's* from its address -- and its comment said the
two were "the same way", which was an intention rather than the truth. So the
invite described a console that would never call. The host was told its peer
had one identity, the guest's packets carried another, and the host dropped
them.

In a direct connect **every shared value has to be a function of what both
sides already know**, which is the pair of endpoints. So there is now one
derivation, `IdentityFor(address, port)`, used for this machine *and* for the
peer the invite describes. The port is in it so two instances on one machine
are two consoles; on two real machines the ports are both 1001 and the
addresses differ. Either way the pair is unique and either way both sides
compute it identically.

With that, two instances completed an exchange (`fable_2_043` and
`coop-b/fable_2_005`, both joins asked for through `coop join` once both were
up):

```
A  sendto  304 bytes -> 127.0.0.1:1011 [peer_port]
A  sendto  136 bytes -> 127.0.0.1:1011 [peer_port]
B  recvfrom 304 bytes <- 127.0.0.1:1001
B  recvfrom 136 bytes <- 127.0.0.1:1001
B  sendto  404 bytes -> 127.0.0.1:1001        <- the answer
A  recvfrom 404 bytes <- 127.0.0.1:1011
```

Two processes, two identities, real UDP, and a reply. Both derived the same
session id, `0F0000017F000001`, and each described the *other* distinctly --
`enet=02:53:48:FE:AB:B7 id=1993EFF9` on one side and
`enet=02:31:BE:15:9D:82 id=7BC9E91B` on the other.

And then the 3-byte message, which every earlier run also ended in -- but for
the opposite reason. Before, one side sent it once a second into the void and
nothing ever came back. Here **both sides send it and both sides receive it**,
alternating: in this run A logged 6 sent and 10 received, B 5 and 10. (The
counts differ because `recvfrom` prints every receive that carried a payload
while `sendto` still prints its first 8 and then one in 256, so the sends are
undercounted in a log, not in reality.) An unanswered retry has become a
heartbeat with a peer that answers.

### What that still is not, and one thing that was not evidence

Two games agree on a session and talk to each other, and **nobody has joined
anybody**. No second player appears in a world.

The first guess was that the host needed a world loaded, since the run above
had both instances in the front end. It does not: the same test with the host
on a loaded save (`fable_2_044` and `coop-b/fable_2_006`) produced exactly the
same thing -- the handshake, the 404-byte answer, the mutual heartbeat, and
nothing above the transport.

And the claim that "no `Session_*` call is made" was, for several runs, **not
evidence at all**: it was read off a log, and nothing in this project logs
those fourteen wrappers. The project's own function tracer filters by name and
every one of them is named `Session_*`, which is what settles it; that run is
below.

The flag the pump sets when it accepts an invite (`obj+1468`) is read by two
functions, `0x82D3A8C0` and `0x82D36258`. Neither is named here because
neither has been read far enough to name honestly: both read a spread of
fields around it and divide, which looks more like a status or statistics
reader than the thing that starts a join. Finding what actually consumes a
pending invite is the next question.

And two instances on one machine are not two machines. They share a CPU, a
clock and a loopback interface with no latency and no loss, and their addresses
are identical -- so the session id they agree on is the degenerate
`sorted(127.0.0.1, 127.0.0.1)`, and the symmetry that matters on two real
machines is covered by `tests/native/test_net_endpoint.cpp` rather than by this
run.

### The session layer, once something was looking at it

Tracing the fourteen `Session_*` wrappers (which nothing did until now) turned
"no session call is made" from an assumption into a measurement -- and the
measurement says the opposite. With two peers talking, **each side makes
exactly three calls and then stops**:

```
[net] Create(session 0x2e)          -> 0x3e5 from 82334654
[net] Start(session 0xcafedead)     -> 0x3e5 from 82334CAC
[net] JoinLocal(session 0xcafedead) -> 0x0   from 82334820
```

Three things in three lines:

- **`0x3e5` is 997, `ERROR_IO_PENDING`** -- "started, ask again later". The
  runtime's `xgi_app.cpp` answers message `0x000B0010` with success and writes
  nothing; the guest wrapper still reports pending, and nothing on the host
  side owns an `XOVERLAPPED` that could ever complete it. It is the same shape
  as the phase 2 bug one layer down: an asynchronous operation with no
  completion behind it.
- **`0xcafedead` is a placeholder handle**, which is what the game then uses
  for the next two calls. So the session object is not real, and the game does
  not mind.
- **`Session_JoinRemote_82CF9288` is never called.** That is the call that
  admits a player on the *other* console, and it is the difference between two
  connected games and a game with two players in it. Each side creates a
  session, starts it, puts its own player in it, and stops.

`82334654`, `82334CAC` and `82334820` are the three callers, all inside one
function block -- the game's own session manager, which is where the next
reading has to go.

#### What the pending result is not

The obvious guess was that the state machine above these calls was waiting for
`Create` and `Start` to complete before it would admit anyone -- the same shape
as the phase 2 bug. **It is not.** Both were answered `0` instead of `997`,
both sides reported `0`, the handshake carried on exactly as before, and
`JoinRemote` still never came. So that is ruled out, and the experiment is not
kept: `SessionOverrides.cpp` only watches (the same decision as commit 9bae6a9,
which recorded what the sign-in gate was not).

What is left to read is the three callers -- `82334654`, `82334CAC` and
`82334820` -- which sit together in one block: the game's own session manager.
Something there decides there is nobody to admit, and whatever it reads to
decide that is the next gate.

So the honest statement of where this stands: **the transport works and the
session layer does not**. Everything below `Session_*` has been brought up and
verified between two peers; everything above it stops at a local player.

## What this change adds

| File | What |
| --- | --- |
| `fable_2_manifest.toml` | 37 `Net_*` names for the title-side net wrappers and 14 `Session_*` names for the XSession ones, each with what it does, its arguments, and the import or XGI message it ends in |
| `src/core/net_trace.h` (new) | `FABLE2_NET_TRACE`, the per-site call counters, and the decoders for `XSOCKADDR_IN`, `XNADDR`, socket families, types and protocols |
| `src/core/hotfunc/net/NetOverrides.cpp` (new) | One override per wrapper, all 37: capture the arguments and the caller's LR, call the original, print what came back. Three of them also carry phase 2's behaviour, because a guest function can only have one override |
| `src/core/net_online.h` (new) | Phase 2: the overlapped receive, and the WSABUF and argument layouts it reads |
| `src/core/net_errors.h` (new) | Phase 2: which error a failed receive is reported as, and the one-shot per-thread slot it travels in |
| `src/core/net_identity.h` (new) | Phase 2b: this machine's MAC, online id and machine id, from a hash of the computer name |
| `src/core/hotfunc/net/OnlineSignIn.cpp` (new) | Phase 2c: player 1 is reported as signed in to Live while `online_coop` is on |
| `src/core/fable2_config.cpp` | `net` added to the known-section list, so the new section stops being reported as `unknown section [net] ignored` |
| `src/core/hotfunc/net/OnlineXLiveBase.cpp` (new) | Answers XLiveBase `0x00058035` empty instead of letting the runtime refuse it, so the Orb state machine finishes its pass |
| `src/core/net_invite.h` (new) | Phase 3: the `XINVITE_INFO` and `XNADDR` layouts, the peer address parse, and the session id and key both machines derive from the pair of addresses |
| `src/core/hotfunc/net/OnlineInvite.cpp` (new) | Phase 3: `XLiveBase_GetAcceptedInviteInfo_82CFA080` hands back that invite |
| `src/core/fable2_hooks.cpp`, `fable_2_manifest.toml` | Phase 3: `fable2_hook_coop_invite_notification` at `0x822CAD50`, the instruction after the pump's `XNotifyGetNext` |
| *(not in this change)* | `XSocket::SendTo`'s destination byte order is a separate SDK pull request. Its fix is the one part of this below the guest boundary, and the submodule pin can only move once that is merged -- so with the pin as it is, the co-op handshake still sends to a reversed address |
| `config/fable2_config.toml`, `src/core/fable2_config.{h,cpp}`, `launcher/Fable2.Launcher/Fable2ConfigFile.cs` | `[net] online_coop`, default `false`, and `[net] coop_peer`, default empty. No cvar for either: they are read on the net layer's own thread, and flipping one mid-session would leave half a torn-down stack |
| `tests/native/test_net_trace.cpp`, `tests/native/test_net_errors.cpp`, `tests/native/test_net_identity.cpp` (new) | The trace's volume rule and decoders; the error rule and its slot; the identity's shape and the hash two machines are told apart by |
| `docs/feature/online_coop/` (new) | This folder |

### The trace

`FABLE2_NET_TRACE=1` turns it on; there is no config key, no cvar and no
launcher row, the same way the SDK's own `FABLE2_XAM_TRACE` works
(`thirdparty/rexglue-sdk/src/kernel/xam/xam_diag.h`). Off, each override is one
cached bool and the original call, which is why it can stay in Release builds:
unlike the remote-control server it opens nothing and listens on nothing.

Lines look like

```
[net] #1 socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP) -> 0x1 from 822F91F8
[net] #1 XNetRegisterKey(kid=..., key=...) -> 0x0 (STUB) from 822FD338
[net] #3 XNetXnAddrToInAddr(ina=... enet=CC:CC:CC:CC:CC:CC ..., kid=...) -> 0x1 ina=0.0.0.0 from 822EF408
```

-- the running count at that call site, the decoded arguments, the result, and
the LR of the game function that called, which is what turns the cluster table
above from inference into fact. `IPPROTO_VDP` (254) in particular is the 360's
console-to-console protocol: a line with it is the game trying to play with
someone.

The structural calls (startup, `socket`, `bind`, `listen`, `accept`, every
`XNet*`) print every time. The per-packet ones (`send`/`recv` and friends,
`select`, `WSAGetLastError`, and the two the frame tick makes) print their
first 8 calls and then one in 256, so a packet loop leaves a readable trail
instead of filling the log. `(STUB)` is printed by hand on the six calls that
are stubs, so a reader does not have to know the SDK to see why a sequence
stopped.

## How it was verified

- **The wrapper shapes:** every one of the 37 was read in the generated code
  and classified by a script (argument shifts, the `XNCALLER` id it inserts,
  the import it calls). 31 are the three-instruction thunk; `WSARecvFrom` and
  `WSASendTo` are the same with a frame for their stack arguments;
  `XNetStartup` and `WSAStartup` are the two-part version dispatch described
  above. Spot-read by hand: `Net_socket_82CFAA30`,
  `Net_XNetXnAddrToInAddr_82CF9AB8`, `Net_sendto_82CFABB0`,
  `Net_XNetStartupDispatch_82CF99B8` and `Net_WSASendTo_82CFABD0` -- the last
  of which corrected the trace: `lpTo` is the sixth argument, in r8, not r7.
- **The caller map:** the call graph of the generated code, both hops.
- **The stub inventory:** each of the 35 imports checked against
  `xam_net.cpp`'s entry points and `REX_EXPORT_STUB` list.
- **The dead dispatch:** `XamGetSystemVersion` returns 0 in the SDK, and the
  compare in `Net_XNetStartupDispatch_82CF99B8` is against `0x200A3200`.
- **Build:** Release (`build.cmd -release fable_2`) on Windows, so codegen
  re-emitted all 37 names and the overrides link against them. No warnings.
- **In game:** the 50-second main-menu run under "What a run shows" above. The
  trace prints, the decoders read the guest's `XNADDR` and `XSOCKADDR_IN`
  correctly (a plausible address, port and MAC came out), and the volume rule
  keeps 50 seconds of boot down to 16 lines.
- **The trace's own logic:** `tests/native/test_net_trace.cpp` (new, in
  `tests/run_native_tests.cmd`) covers the volume rule and the decoders.
- **The byte order of a destination address:** the runtime's three assignment
  lines compiled against the real `rex::be` and the resulting bytes printed
  (the table under "The one thing below the guest boundary"), before anything
  was changed. Then four `static_assert`s in the runtime, which the build
  compiles, and `tests/unit/system/xsocket_address_test.cpp` in the SDK's own
  Catch2 suite.
- **The join, as far as one machine can show it:** `fable_2_036` through
  `fable_2_038`, each with `coop_peer` pointed at this machine. The invite
  reaching the game, the association being accepted, and finally a complete
  304/136/404-byte exchange in both directions over real UDP -- the game
  answering its own handshake, since the peer is itself.
- **Test suites:** the baseline before the change and the same commands after
  (`tools/generate_game_versions.py --check`,
  `tools/check_manifest_names.py --base origin/master`,
  `tools/check_manifest_collisions.py` against `rexruntime.dll`, `pytest`, the
  native Catch2 tests, the launcher config tests).

## Not tested

- **A second machine.** This is the one that matters and the one that is left.
  Every run has been a single machine with `coop_peer` pointing at itself, so
  what is proven is that the game sends its co-op protocol, receives it, and
  replies to it -- not that two copies agree. The things only two machines can
  answer: whether the derived session id and key match on both sides in
  practice, whether the handshake gets past its own identity checks when the
  peer really is someone else, and whether a `Session_JoinRemote_82CF9288`
  follows.
- **Any `Session_*` call.** None has been seen being made yet; the join has not
  reached the point where the game registers a remote player.
- **A long session with `online_coop` on.** 126 seconds, one region, no combat,
  no save, no region change, no quit to the front end.
- **The menu.** Nothing here goes through the game's own UI. The join starts
  from a notification this project invents, not from a player choosing an
  online row, and whether those rows now appear is still unread
  (`OptionsGame_SetOnlineRowsVisible_828D7470`).
- **A long session, or anything beyond the handshake.** No combat, no save, no
  region change, no quit to the front end with `online_coop` on.
- **Linux.** The trace and the phase 3 code are plain C++ with an `#ifdef
  _WIN32` only around `getenv_s` and the computer-name lookup, but none of it
  has been built there.

## Open questions

- Which of the two UDP clusters carries co-op and which carries Orbs -- or
  whether one of them is neither.
- **What the 304, 136 and 404-byte messages are.** The sizes are stable across
  runs, which says they are fixed-shape handshake records rather than anything
  world-dependent, and `822EB998` sends all of them. Reading them would say
  what the handshake expects of a peer -- the next useful thing to know, and
  cheaper than guessing from a second machine.
- Whether the game's net layer has timeouts that a recompiled frame hitch would
  trip (`Network_DropClient_8230FEB0` exists for a reason).
- Whether two machines must run the same executable and data: a version
  handshake out of `constants/game_versions.json` looks cheap and worth having
  before anyone pairs mismatched dumps.
- Voice: the XEX imports no `XHV` at all, so Fable II's co-op chat went through
  the console's own party system, not the title. There is nothing to revive
  here; voice would have to be a host-side feature.
