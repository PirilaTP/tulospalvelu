# Tulospalvelu live results API (MQTT)

A **read-only** feed of a running competition, meant for building announcer
tools, TV/stream graphics, scoreboards and anything else that needs to know
what is happening on the course right now.

The feed is published by **live-mqtt**, a program of its own: a workstation of
the competition network (like webadmin, which it shares its network code with)
that needs no user interface or web server. The model is live-mqtt's own, not
the Pirilä wire format: epoch-millisecond
timestamps, string class ids, splits as a list. You do not need to know
anything about KILP.DAT or the UDP protocol to consume it.

> Writing to the competition is a separate, deliberately narrow REST API — see
> [webadmin's API.md](../webadmin/API.md). Nothing you publish over MQTT will ever change the race.

**Scope.** Results and intermediate timing points ("väliaikapisteet"). Raw Emit
punches and Emit-derived leg times are out of scope.

## Contents

- [Quick start](#quick-start)
- [Broker: external or embedded](#broker-external-or-embedded)
- [Enabling the feed](#enabling-the-feed)
- [How the topic tree works](#how-the-topic-tree-works)
- [Topics](#topics)
- [Payloads](#payloads)
- [Relay competitions](#relay-competitions)
- [Times and timestamps](#times-and-timestamps)
- [Ordering, delivery and reconnects](#ordering-delivery-and-reconnects)
- [Client examples](#client-examples)

## Quick start

```bash
# 1. A broker with both a TCP and a WebSocket listener
cd mqtt && docker compose up -d

# 2. live-mqtt, publishing to it. The data directory is that of a workstation:
#    KILP.DAT, KilpSrj.xml and a laskenta.cfg with the connection to the result
#    service (Kone=..., yhteys1=udp:...), as for webadmin.
cd pirila-station && mvn install && cd ../live-mqtt && mvn package
java -jar target/live-mqtt.jar --tulospalvelu.data-dir=/path/to/data \
                               --tulospalvelu.mqtt.url=tcp://localhost:1883 \
                               --tulospalvelu.mqtt.username=tulospalvelu \
                               --tulospalvelu.mqtt.password=tulospalvelu

# 3. Watch everything — consumers need no credentials
mosquitto_sub -h localhost -t 'tp/#' -v
```

The development credentials above are the ones in `mqtt/passwords`. **Change
them for a real event** — see the comment in `mqtt/mosquitto.conf`.

Or skip step 1 entirely and let live-mqtt be the broker — see
[Broker: external or embedded](#broker-external-or-embedded).

## Broker: external or embedded

The feed is identical either way — same topics, same payloads, same guarantees.
Pick on operations, not on features:

| | External (mosquitto) | Embedded in live-mqtt |
|---|---|---|
| Processes to run at an event | two | **one** |
| MQTT protocol versions | 5 and 3.1.1 | **3.1.1 only** |
| Retained state across a live-mqtt restart | survives | lost, then republished |
| `meta/online: false` when live-mqtt crashes | via last will | connection simply drops |
| Read-only enforcement | `mqtt/acl` | built in, no client may publish |

**Use the external broker unless you have a reason not to.** The embedded one
exists for the case it is good at: a competition centre laptop where installing
and configuring a second service is a real cost.

### The MQTT 5 caveat

Moquette 0.17, the embedded broker, answers an MQTT 5 CONNECT with a CONNACK
that v5 clients reject — they cannot connect at all. Browser clients are
unaffected (mqtt.js speaks 3.1.1), and so is anything that asks for 3.1.1
explicitly. But if consumers are outside your control, or you want to hand
someone a broker address and not think about it again, run mosquitto.

A second, smaller consequence: when the embedded broker refuses a client's
publish it drops the message silently rather than replying, so a QoS 1 publish
from a misbehaving client waits for a PUBACK that never arrives.

### Running embedded

```bash
java -jar live-mqtt.jar --tulospalvelu.data-dir=/path/to/data \
                        --tulospalvelu.mqtt.embedded=true
```

That is the whole setup: MQTT on 1883, WebSockets on 8083, consumers may
connect anonymously and cannot publish. Set `tulospalvelu.mqtt.allow-anonymous=false`
with a `username`/`password` to require credentials from consumers.

## Enabling the feed

On by default in live-mqtt (its `application.properties`); without `embedded`
it connects to the broker at `tulospalvelu.mqtt.url`.

| Property | Default | Meaning |
|---|---|---|
| `tulospalvelu.mqtt.enabled` | `true` | Master switch |
| `tulospalvelu.data-dir` | `.` | Data directory of this workstation |
| `tulospalvelu.mqtt.embedded` | `false` | Run the broker in-process instead of connecting out |
| `tulospalvelu.mqtt.topic-prefix` | `tp` | First topic level |
| `tulospalvelu.mqtt.state-flush-millis` | `200` | Coalescing window for state updates |
| `tulospalvelu.live.event-date` | today | Date wall-clock timestamps are anchored to |
| `tulospalvelu.live.timezone` | system zone | Zone for the same |

External broker only:

| Property | Default | Meaning |
|---|---|---|
| `tulospalvelu.mqtt.url` | `tcp://localhost:1883` | Broker, `tcp://` or `ssl://` |
| `tulospalvelu.mqtt.username` / `.password` | empty | The account live-mqtt publishes with |
| `tulospalvelu.mqtt.client-id` | `tulospalvelu-live-mqtt` | MQTT client identifier |

Embedded broker only:

| Property | Default | Meaning |
|---|---|---|
| `tulospalvelu.mqtt.port` | `1883` | Plain MQTT port |
| `tulospalvelu.mqtt.ws-port` | `8083` | WebSocket port |
| `tulospalvelu.mqtt.ws-path` | `/` | WebSocket path — matched exactly, unlike mosquitto |
| `tulospalvelu.mqtt.bind-address` | `0.0.0.0` | Interface to listen on |
| `tulospalvelu.mqtt.allow-anonymous` | `true` | Whether consumers need credentials |
| `tulospalvelu.mqtt.username` / `.password` | empty | The account consumers may log in with |

As usual with Spring Boot these work as `application.properties` entries,
`--flags`, or environment variables (`TULOSPALVELU_MQTT_ENABLED=true`).

### Access control

With the **embedded** broker this is built in: no connected client may publish
anywhere, ever. live-mqtt's own messages bypass the network layer entirely, so
there is no publishing account to protect.

With an **external** broker, the API is read-only *by contract* and `mqtt/acl`
is what enforces it: only the
account live-mqtt publishes with may write under `tp/#`; everyone else gets read
access only. Consumers may connect anonymously by default, which is what you
want on an event LAN. For an internet-facing broker, set
`allow_anonymous false` in `mqtt/mosquitto.conf` and give each consumer an
account — the ACL already grants any authenticated user read access to the
whole tree.

If you change `tulospalvelu.mqtt.topic-prefix`, update `mqtt/acl` to match.
The grant is `tp/#`, which covers `tp` and everything below it but **not** a
sibling like `tpevent` — publishes outside the grant come back as an error
PUBACK and are logged as warnings.

Browser clients need the WebSocket listener (port 8083 in the shipped config);
browsers cannot open a raw MQTT socket.

## How the topic tree works

Two ideas cover essentially every consumer:

**1. State is retained, so subscribing *is* the snapshot.** Each competitor's
complete current state lives on its own retained topic. Subscribe to
`competitor/H21/+` and the broker immediately hands you every competitor in
H21 as they stand right now, then keeps sending each one whenever it changes.
There is no snapshot endpoint to call first and no replay protocol to
implement — that is the whole reason the API is MQTT rather than a socket.

**2. Class and control are their own topic levels, so filtering is a wildcard.**

```
tp/v1/{event}/passing/H21E/+     every control, one class
tp/v1/{event}/passing/+/3        every class, one control
tp/v1/{event}/passing/+/finish   every finish in the event
tp/v1/{event}/competitor/H21E/+  one class's standings, live
```

A passing (`passing/…`) is *not* retained: "someone just came through control
3" only matters as it happens. Anything you need after the fact is in the
competitor state.

Status changes — retirements, disqualifications, DNS — are **not** separate
events. They appear as a new `status` in the competitor's retained state, so a
client that subscribed to the class sees them with no extra plumbing.

### Identifier sanitising

`{event}` and `{classId}` come from `KilpSrj.xml` and are free text. Anything
outside `A-Z a-z 0-9 - _` is replaced with `_`, and `ä/ö/å` are folded to
`a/o/a`, so `"H21 A"` becomes `H21_A`. The **same** sanitised value appears in
the payloads, so you can always build a topic from a payload field without
reimplementing this.

## Topics

Prefix `tp` and event id `KOODI` in the examples.

| Topic | Retained | QoS | Payload |
|---|---|---|---|
| `tp/v1/KOODI/meta/event` | yes | 1 | [Event](#event) |
| `tp/v1/KOODI/meta/online` | yes | 1 | [Online](#online) |
| `tp/v1/KOODI/meta/summary` | yes | 1 | [Summary](#summary) |
| `tp/v1/KOODI/meta/class/{classId}` | yes | 1 | [Class](#class) |
| `tp/v1/KOODI/competitor/{classId}/{kilpno}` | yes | 1 | [Competitor](#competitor) |
| `tp/v1/KOODI/passing/{classId}/{control}` | no | 1 | [Passing](#passing) |

`{control}` is `finish`, or the intermediate point's 1-based number (`1`, `2`,
…). `start` is reserved for start-line passings.

`{kilpno}` is the competition number, the stable external key — the same one
[API.md](API.md) uses.

An **empty retained payload** on a competitor topic means "this competitor is
no longer here", published when someone changes class so the old topic doesn't
keep serving a stale entry.

## Payloads

All payloads are UTF-8 JSON. Fields are always present; a value that does not
apply is `null` rather than omitted. Unknown fields may be added in a minor
version — ignore what you don't recognise.

### Event

```json
{
  "eventId": "KOODI",
  "name": "Demokilpailu 2013",
  "discipline": "Orienteering",
  "stage": 1,
  "eventDate": "2026-08-15",
  "timezone": "Europe/Helsinki",
  "apiVersion": "1.0",
  "generatedAt": 1786000000000
}
```

`stage` is the 1-based competition day this feed covers. live-mqtt is
single-stage for now and always reports `1`.

### Online

```json
{ "online": true, "connectedToTimingSystem": true, "since": 1786000000000 }
```

`online` is whether live-mqtt is publishing at all — it flips to `false` via the
MQTT last will if the process dies, so a stale feed is detectable.
`connectedToTimingSystem` is whether live-mqtt's link to the Pirilä server is
up. The two together let a client distinguish "the race is quiet" from "we
stopped hearing about it".

### Summary

How far the competition is, for the whole event and by class: how many have
not started, are on the course, have finished, did not start / finish or were
disqualified, and how many results are still open. Counts competitors, or teams
in a relay (`type`). Republished every 5 seconds when it changes, since it also
moves with the clock (a start time passing turns "not started" into "on course").

```json
{ "eventId": "KOODI", "type": "individual",
  "total": { "classId": null, "entries": 1474, "notStarted": 610, "onCourse": 212, "finished": 612,
             "dns": 21, "dnf": 12, "dsq": 7, "open": 822 },
  "classes": [ { "classId": "H21", "entries": 96, ... }, ... ] }
```

- `open` = `notStarted` + `onCourse`: results still to come.
- `notStarted`: the start time is in the future (or there is none); in a relay,
  the class has not started.
- Not-competing entries (vacant places) are not counted.

### Class

```json
{
  "classId": "H21E",
  "competitors": 42,
  "controls": [
    { "order": 1, "code": 107, "distanceKm": 2.2, "isPublic": true },
    { "order": 2, "code": 112, "distanceKm": null, "isPublic": false },
    { "order": 3, "code": 100, "distanceKm": 6.1, "isPublic": true }
  ]
}
```

`controls` lists the intermediate points in course order; the finish is
implicit. `isPublic` mirrors the organiser's `<Public>` setting — respect it in
anything shown to spectators. Classes marked vacant in `KilpSrj.xml` are not
published at all.

### Competitor

```json
{
  "kilpno": 501,
  "classId": "H21E",
  "firstName": "Matti",
  "lastName": "Tahvonen",
  "club": "Paimion Rasti",
  "clubShort": "PaRa",
  "status": "FINISHED",
  "startTime": 1786010460000,
  "finishTime": 1786014060000,
  "totalTimeMs": 3600000,
  "position": 3,
  "behindLeaderMs": 154000,
  "splits": [
    { "order": 0, "code": null, "timeMs": 3600000, "position": 3,
      "timeOfDay": 1786014060000, "behindLeaderMs": 154000 },
    { "order": 1, "code": 107, "timeMs": 780000, "position": 5,
      "timeOfDay": 1786011240000, "behindLeaderMs": 42000 }
  ],
  "updatedAt": 1786014061234,
  "seq": 1234
}
```

`splits` carries **only points the competitor has actually reached**, in course
order. The finish appears there too, as `order: 0`, so you can iterate one list
for a splits table; `totalTimeMs`/`position` duplicate it for convenience.

`timeMs` is elapsed time from the start. `position` and `behindLeaderMs` are
computed per class per point, so they are meaningful at intermediate points and
not just at the finish. Equal times share a placement, and the next distinct
time skips ahead (1, 1, 3).

#### `status`

| Value | Meaning |
|---|---|
| `REGISTERED` | Entered, no finish time yet |
| `FINISHED` | Has a finish time |
| `DNS` | Ei lähtenyt — did not start |
| `DNF` | Keskeyttänyt — retired |
| `DSQ` | Hylätty — disqualified |
| `NOT_COMPETING` | Vacant/withdrawn placeholder entry |

Every value changes only when a message arrives, never with the passing of
time — that is what makes a retained state message safe to cache. **"Out on the
course" is therefore not a status**: derive it as
`status === "REGISTERED" && startTime <= now`.

`DNS`/`DNF`/`DSQ`/`NOT_COMPETING` competitors hold no placement anywhere and are
excluded from every ranking. A retirement mid-race republishes everyone it
promotes.

### Passing

```json
{
  "eventId": "KOODI",
  "control": "1",
  "order": 1,
  "code": 107,
  "kilpno": 501,
  "classId": "H21E",
  "firstName": "Matti",
  "lastName": "Tahvonen",
  "club": "Paimion Rasti",
  "timeMs": 780000,
  "timeOfDay": 1786011240000,
  "position": 5,
  "behindLeaderMs": 42000,
  "leaderKilpno": 505,
  "receivedAt": 1786011241000,
  "seq": 1235
}
```

`order` is `-1` start, `0` finish, `1..N` intermediate — the numeric form of
`control`. `position`, `behindLeaderMs` and `leaderKilpno` describe the
situation *at that point, at that moment*, which is what an announcer reads out.

## Relay competitions

When the data directory holds a relay competition (KilpSrj.xml of ViestiWin or
ViestiMaali), live-mqtt publishes a relay feed in the same tree instead of the
individual one. A consumer tells them apart from `meta/event`:

```json
{ "eventId": "TESTIVIESTI", "name": "SM-viesti 2026", "type": "relay", "stage": 1,
  "eventDate": "2026-05-23", "timezone": "Europe/Helsinki", "apiVersion": "1.0", "generatedAt": 1779526800000 }
```

`type` is absent in an individual competition.

| Topic | Retained | Payload |
|---|---|---|
| `meta/event`, `meta/online`, `meta/summary` | yes | as above ([Summary](#summary) counts teams) |
| `meta/class/{classId}` | yes | the legs of the class |
| `team/{classId}/{bib}` | yes | a team's whole state |
| `passing/{classId}/{leg}/{control}` | no | a team through a point of a leg |

`{control}` is `1`, `2`, ... for the intermediate points of a leg and `finish`
for the changeover (on the last leg, the finish).

### Relay class

```json
{ "classId": "H21", "teams": 68, "startTime": "11:00:00",
  "legs": [ { "leg": 1, "distanceKm": 7.4,
              "controls": [ { "order": 1, "code": 61, "distanceKm": 3.2, "isPublic": true }, ... ] }, ... ] }
```

### Team

```json
{ "eventId": "TESTIVIESTI", "bib": 24, "classId": "H21", "name": "Angelniemen Ankkuri 1",
  "club": "Angelniemen Ankkuri", "status": "RUNNING", "leg": 1, "control": "finish",
  "teamTimeMs": 2594000, "position": 2, "behindMs": 94000,
  "legs": [ { "leg": 1, "firstName": "Paavo", "lastName": "Holopainen", "status": "FINISHED",
              "startTimeOfDay": 1779523200000, "legTimeMs": 2594000, "legPosition": 2,
              "splits": [ { "control": "1", "order": 1, "legTimeMs": 1228000, "teamTimeMs": 1228000,
                            "timeOfDay": 1779524428000, "legPosition": 2, "teamPosition": 2, "behindMs": 28000 },
                          ...,
                          { "control": "finish", "order": 0, ... } ] }, ... ],
  "seq": 1204 }
```

- `leg`/`control` is the latest point the team has reached; `teamTimeMs`,
  `position` and `behindMs` are at that point.
- At every point `teamPosition` ranks the class by team time (from the class
  start) and `legPosition` by leg time (from the leg start); ties share a
  position.
- A leg starts at the previous leg's changeover, the first leg at the class
  start, unless the leg has a start time of its own (a mass start of the
  remaining runners).
- Team `status`: `REGISTERED`, `RUNNING`, `FINISHED`, or `DNF`/`DSQ`/`DNS` when a
  leg has one. Leg `status` also has `OPEN` for a leg with no runner named.
  A team out of the race is not ranked from that leg on.

### Relay passing

```json
{ "eventId": "TESTIVIESTI", "classId": "H21", "bib": 24, "teamName": "Angelniemen Ankkuri 1",
  "leg": 1, "control": "finish", "order": 0, "firstName": "Paavo", "lastName": "Holopainen",
  "legTimeMs": 2594000, "legPosition": 2, "teamTimeMs": 2594000, "teamPosition": 2, "behindMs": 94000,
  "timeOfDay": 1779525794000, "receivedAt": 1779525795120, "seq": 1205 }
```

Positions are those when the passing happened; a later, faster team changes
them in the retained team states, not in passings already sent.

## Times and timestamps

Two distinct kinds, and mixing them up is the classic mistake:

- **Elapsed durations** (`timeMs`, `totalTimeMs`, `behindLeaderMs`) are plain
  milliseconds. Always unambiguous.
- **Wall-clock instants** (`startTime`, `finishTime`, `timeOfDay`, `updatedAt`,
  `receivedAt`) are epoch milliseconds, UTC.

⚠️ **The competition date is an assumption.** `KilpSrj.xml` records a year and
the file's creation time, but not the date the race is run. Wall-clock
timestamps are therefore anchored to the day live-mqtt is running on — correct
during a live competition, wrong when replaying an old dataset. Pin it with
`tulospalvelu.live.event-date=2026-08-15` (and `tulospalvelu.live.timezone`)
when it matters. The date actually used is published in `meta/event`, so a
client can check.

If you only ever need elapsed times and relative gaps, none of this affects you.

## Ordering, delivery and reconnects

- Everything is published at **QoS 1**: at-least-once, so expect the occasional
  duplicate and make your handlers idempotent.
- Every payload carries **`seq`**, a counter that strictly increases across the
  whole event. Use it to drop a stale message that overtook a newer one and to
  notice gaps.
- Competitor state updates are **coalesced over a 200 ms window**. One finish
  re-ranks everyone slower in the class, and this collapses that burst into one
  message per competitor. A state whose payload didn't actually change is not
  republished at all.
- When live-mqtt reconnects to the broker it **republishes the entire state**,
  because the broker may have restarted and lost its retained set. Your client
  needs no special handling — the messages simply arrive again.
- If live-mqtt dies, the broker publishes its last will and `meta/online` flips
  to `{"online": false}`. With the embedded broker there is no will, because
  the broker dies too — your connection drops instead, which is at least as
  clear a signal.

## Client examples

### Shell

```bash
# Everything, as it happens
mosquitto_sub -h localhost -t 'tp/#' -v

# Only finishes, all classes
mosquitto_sub -h localhost -t 'tp/v1/+/passing/+/finish' -v

# One class's standings: retained state arrives immediately, then updates
mosquitto_sub -h localhost -t 'tp/v1/KOODI/competitor/H21E/+' -v

# Everyone through radio control 2
mosquitto_sub -h localhost -t 'tp/v1/KOODI/passing/+/2' -v
```

### Browser (mqtt.js over WebSockets)

```js
import mqtt from 'mqtt';

const client = mqtt.connect('ws://kisakone.local:8083');
const competitors = new Map();

client.on('connect', () => {
  client.subscribe('tp/v1/KOODI/competitor/H21E/+');  // standings + updates
  client.subscribe('tp/v1/KOODI/passing/+/finish');   // live finishes
});

client.on('message', (topic, payload) => {
  if (payload.length === 0) {                          // competitor left the class
    competitors.delete(Number(topic.split('/').pop()));
    return;
  }
  const data = JSON.parse(payload.toString());
  if (topic.includes('/competitor/')) {
    const previous = competitors.get(data.kilpno);
    if (previous && previous.seq > data.seq) return;   // stale duplicate
    competitors.set(data.kilpno, data);
  } else {
    console.log(`${data.firstName} ${data.lastName} finished, position ${data.position}`);
  }
});
```

A complete worked example — live control feed, results per class and a
head-to-head split comparison — is in [`announcer/`](../announcer/), a static
browser app that any web server can serve (the demo container serves it at
`/announcer/`).

### Java (HiveMQ client)

```java
Mqtt5BlockingClient client = MqttClient.builder()
        .useMqttVersion5()
        .serverHost("kisakone.local")
        .buildBlocking();
client.connect();
client.subscribeWith().topicFilter("tp/v1/KOODI/passing/+/finish").send();
try (var publishes = client.publishes(MqttGlobalPublishFilter.ALL)) {
    while (true) {
        var msg = publishes.receive();
        System.out.println(new String(msg.getPayloadAsBytes()));
    }
}
```
