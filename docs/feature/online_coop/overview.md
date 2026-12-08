# Online co-op: overview

**Status:** open PR #278 (first steps of a longer plan) · **Commits:** 8689dc9, 3a1965f, 4b6157a, 9bae6a9 · **Last checked against:** 4e2d87e

## The idea

Fable II had co-op over Xbox Live: a friend joined your world from their own
console. The co-op work so far in this project is the *local* kind -- two
players, two controllers, one computer (`docs/feature/enable-coop/`). This is
the start of the other kind: your friend on their own machine, over a network.

The good news, and the reason this is worth trying at all: **the game's own
online co-op code is still in there.** It was never removed from the
executable. The handler that applies network messages understands 270 different
kinds of them; the code that pays a co-op henchman, moves their gold to you at
the end, and sends gifts between worlds is all present and already recompiled.

What is missing is not the co-op. It is the phone line. The part of the Xbox 360
system software that turns "my friend's console" into "an address I can send
packets to" is not implemented in the runtime this project uses: a handful of
calls either politely answer "no" or do nothing at all. Nine calls, out of the
thirty-five the game uses.

So the plan is to supply those nine, not to write new co-op.

## What's different now

Nothing you can see or play yet. This first step is a measuring instrument, not
a feature:

- Every one of the game's network and session entry points now has a **real
  name** in the project's function list instead of `sub_82CFAA30`, with a note
  on what it does. That is 51 more functions mapped out of the game, which is
  the project's long-term goal in its own right.
- A **network trace** that a developer can switch on to watch exactly what the
  game's networking asks for and what it is told. It is off unless someone sets
  `FABLE2_NET_TRACE=1`, and when it is off it changes nothing about how the
  game runs.

The trace exists because the calls that matter most are the ones that currently
say the least: three of them return without even setting a result, so the game
reads leftover garbage as its answer. Nobody can fix a connection sequence they
cannot see, and this is how it becomes visible.

And it has already found something encouraging. Switched on and left at the
title screen for fifty seconds, it shows the game **starting its network and
opening the socket it would play over, all by itself, before the menu even
appears** -- the specific kind of socket the Xbox 360 used for
console-to-console play, successfully claiming its port. Nothing is listening
on the other end, and the game has no idea what its own address is (it is told
it lives at 127.0.0.1, the machine it is already on, with a made-up network
card). But the plumbing it needs is up and working. That is a much better
starting position than "nothing happens".

## What the trace found

Watching the game with a world loaded turned up the actual blocker, and it is
much smaller and stranger than expected.

Fable II has two network listeners. The first one comes up at boot and is fine.
The second one -- the one that uses the "wait for a message to arrive in the
background" style -- starts about a minute after you load a save, asks the
system "has anything arrived?", and is told: **"that failed, and there is no
reason."** Real network code answers "nothing yet, keep waiting", which the game
is perfectly happy with. "Failed, for no reason" is not an answer it has a case
for, so it concludes the connection is broken, closes the socket, and shuts its
whole network system down. Every session, about a minute in.

That is one wrong answer to one question. Not a missing feature -- a wrong
value, which the game then takes as fatal.

So that answer is now given properly, under a new setting (`[net] online_coop`
in the configuration file, off by default). With it on, the question is answered
the way a real console answers it -- "still waiting", and the message itself
once one actually arrives -- and the listener stays up instead of dismantling
itself.

To be clear about how much that is: there is still nothing to receive, because
there is still no way to find another player. Turning it on does not give you
online co-op. It removes the thing that was guaranteeing you could never have
it.

## The game is now trying to go online

The missing piece turned out to be the simplest question of all. Before any of
its online code does anything, Fable II asks the console one thing: *am I
signed in to Xbox Live?* The runtime could only ever answer "signed in on this
machine, not to Live" -- so the game, quite sensibly, never tried.

With `[net] online_coop` on it is now told yes, and it wakes up. Within seconds
of loading a save it publishes who it is and what it is playing, starts
checking its connection about twenty-five times a second, and -- for the first
time in this project -- **calls out to be found**: it tells the console's
network layer "answer anyone who asks whether I am here, and tell them this
about me". That is a game looking for a partner.

Two things stand between that and an actual stranger knocking:

- the call that would let it answer "yes, I'm here" is not implemented in the
  runtime -- it always fails;
- the game also asks Xbox Live a question the runtime does not recognise, about
  twenty times a second, and gets a shrug every time.

Both are now known precisely, and both can be answered in this project.

To be clear about what this is not: nothing has connected to anything. The game
is calling into an empty room. But it *is* calling, which it never did before.

## A pretend invitation, and a real conversation

On an Xbox 360 you did not go looking for a co-op partner in a menu. Your
friend invited you, the console told the game "an invitation was accepted", and
the game read your friend's address out of it and connected. That route is
still in the executable, intact, and it needs nothing that does not exist: a
notification, and an address to put in it.

So the game is now told an invitation was accepted, twenty seconds after a save
loads, and handed an invitation naming whatever machine the new
`[net] coop_peer` setting points at. It believes it. It reads the address out,
accepts the connection, and starts sending its own co-op messages at it.

### The bug that was swallowing every packet

And nothing came back -- for a reason that had nothing to do with Fable II.

The runtime takes the address a game asks for and hands it to the operating
system. Somewhere in that handover the four bytes of the address and the two of
the port were being reversed. A game asking for `127.0.0.1` port `1001` was
sending to `1.0.0.127` port `59651`. Nothing reports an error when that
happens: this kind of network message has no delivery receipt, so the runtime
said "sent, all of it", the game believed it, and the packets went off to an
address that does not exist. Any game in this engine trying to send to a
specific machine has been doing the same thing.

That is fixed in the runtime itself (the one change in this whole effort that
could not be made inside this project -- rexglue-sdk#54), with a test so it
cannot come back.

### What happened then

With the address finally correct, and the setting pointed at *this* machine --
so the game is both players at once -- the trace shows a conversation:

- the game sends a 304-byte message and a 136-byte one;
- it receives both;
- and it **answers them**, with a 404-byte message it only sends in reply.

All of it inside a single millisecond, over real network sockets. That is
Fable II's own co-op protocol, the code that shipped in 2008, running and
responding. It then settles into a once-a-second "are you still there?", which
is exactly right -- the partner it is talking to is itself, with the same
identity, so there is nothing for it to agree to.

What this is not: two people playing. It is one machine shaking its own hand.
But every piece between "a player wants to join" and "packets are moving in
both directions" now works, and what is left to find out needs a second
computer rather than more code.

## How you would actually start a game

Up to now there was no way to *ask* for co-op: the game joined on a timer,
twenty seconds after it started, which is a surprise and not a feature. Now it
is in the game's own main menu, and only when co-op is turned on:

- **Host Online Co-op (192.168.0.12)** -- the address in brackets is yours.
  That is the one thing your friend cannot work out for themselves, so the menu
  reads it off the machine and shows it. A host has nothing else to do: the
  game is already listening.
- **Join Online Co-op (192.168.0.40)** -- joins the machine you pointed the
  setting at. If you have not set one yet, the item says so rather than being a
  button that does nothing.

So the flow is: one of you turns co-op on and reads their address off the menu;
the other puts that address in their settings and chooses Join. There is also a
`coop` command in the developer console that prints all of it on one line and
can start the join, for anyone who prefers that or wants to see what the game
thinks is going on.

What this is still missing, honestly: the address goes in a settings file by
hand, because there is no text box in the launcher for it yet, and there is no
friends list -- you tell each other the address however you normally would.

## Two copies of the game now answer each other

With no second computer here, the test was two copies running at once on this
one, each given its own identity and its own port so that neither could tell it
was talking to itself. They completed an exchange: one asked to join, the other
received the request and **answered it**. After that they settle into a
once-a-second "still there?" -- which every earlier attempt also ended in, but
sent by one side into silence. Here both send it and both receive it, which is
what a connection that is up looks like rather than one giving up.

Getting there turned up two mistakes that one machine could never have shown,
both the same kind. Two machines that have never met have to work out the same
answers from the only thing they share -- each other's address -- and in two
places they worked them out differently, so each believed the other was someone
else. The worst of it was invisible: the one receiving simply stayed silent,
because it had been told to expect a console that never called.

What has still not happened is a second player appearing in the world, and it
is now clear exactly where that stops. Each game sets up a co-op session, tells
the console to start it, and puts **its own** player in it -- and then neither
ever makes the one call that lets the *other* person in. The console is
supposed to answer two of those three steps with "working on it, ask me again",
and in this runtime nothing ever finishes the job, so the game is left waiting
for a reply that will not come.

That was invisible until now for an embarrassing reason: nothing in the project
was watching those calls, so "the game never even tries" had been written down
several times as though it were a finding. It does try. Watching them was the
fix, and it is in place.

## What comes next

In order, and each one has to work before the next makes sense:

1. Give the runtime a real notion of "this machine" and of a peer's address, so
   a connection can be established at all. The first half is done: each machine
   now has a network identity of its own (derived from its computer name), where
   before every copy of the game was told it had the same invented network card.
   The address itself is still the loopback one, which only matters once there
   is a peer to reach -- and in the plan below that address comes from a setting,
   not from the game.
2. Two machines on the same home network, connecting directly to each other.
   This is the step that will show whether the game's own co-op really comes
   back to life, and it is where things now stand: everything up to it has been
   done and tested as far as one computer allows, and one computer cannot tell
   you whether two of them agree.
3. Let the joining player have their own profile, so they bring their own hero
   and keep the gold and experience they earn instead of borrowing the host's.
4. Only then, playing over the internet rather than a home network -- which
   needs a small service to introduce the two machines to each other, and is
   really a separate project.

That warning about step 2 -- that the game might never ask for a partner
because it is not on Live -- turned out to be exactly right, and is answered
above: it was the sign-in state, and the game asks now.

## What players need to do

Nothing yet, and nothing breaks if you ignore all of this: `[net] online_coop`
is off by default, `[net] coop_peer` is empty, and with co-op off the two menu
items do not appear at all. Local co-op is unaffected either way.

If you want to try it: turn `online_coop` on in both copies, put each machine's
address in the other's `coop_peer`, open UDP port 1001 in both firewalls, and
use the menu. Whether a second player actually appears in the world is the
open question -- the two games do talk to each other now, which they could not
before.
