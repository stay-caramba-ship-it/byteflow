
# ByteFlow Protocol Specification

## 1. Scope

ByteFlow is a compact binary framing family for transporting multiple command fields inside a single payload.

It is designed around:

- small transport frames
- MCU-friendly parsing
- compact batching
- command-defined field contracts
- multi-level routing on composite devices

This specification defines the `BF1` family with four wire-format variants.

## 2. Addressing Model

ByteFlow is intended for systems with multiple addressing levels.

- Transport-level routing is handled outside ByteFlow, for example by `CAN FD ID`.
- ByteFlow then provides additional in-device routing.

In the `BF1` family:

- `HeaderRouted` means the first internal routing level is stored in `MsgHeader.group_addr`.
- `TagRouted` means the second internal routing level is carried by the field tag.

These routing modes are defined on top of the transport frame. They do not replace transport addressing.

## 3. Protocol Family

The `BF1` family defines four protocol identifiers:

| `protocol_id` | Name                        | Message routing          | Command/count encoding                  | `group_addr` width |
| --------------- | --------------------------- | ------------------------ | --------------------------------------- | -------------------- |
| `0x01`        | `BF1-Std-HeaderRouted`    | `MsgHeader.group_addr` | packed `10-bit command + 6-bit count` | 16-bit               |
| `0x02`        | `BF1-Dense8-HeaderRouted` | `MsgHeader.group_addr` | `u8 command + u8 count`               | 8-bit                |
| `0x03`        | `BF1-Std-TagRouted`       | field tag                | packed `10-bit command + 6-bit count` | absent               |
| `0x04`        | `BF1-Dense8-TagRouted`    | field tag                | `u8 command + u8 count`               | absent               |

## 4. Packet Structure

All `BF1` variants use the same packet header.

### 4.1 Packet Layout

| Order | Element | Size | Description |
|---|---|---:|---|
| 1 | `PackHeader` | 2 bytes | Common packet header |
| 2 | `MsgHeader #1` | variant-specific | First message header |
| 3 | `Fields #1` | variable | First message fields |
| 4 | `MsgHeader #2` | variant-specific | Second message header |
| 5 | `Fields #2` | variable | Second message fields |
| ... | ... | ... | Repeats until packet end |

One ByteFlow packet may contain one or more messages.

### 4.2 Packet Header

| Field | Size | Description |
|---|---:|---|
| `protocol_id` | 1 byte | Selects the exact `BF1` wire format |
| `length` | 1 byte | Total packet length in bytes, including the packet header |

### 4.3 Packet Composition Example

| Element | Example Content |
|---|---|
| `PackHeader` | `protocol_id = 0x01`, `length = ...` |
| `MsgHeader #1` | `command = ...`, `count = ...`, optional `group_addr` |
| `Fields #1` | command-defined field payloads |
| `MsgHeader #2` | `command = ...`, `count = ...`, optional `group_addr` |
| `Fields #2` | command-defined field payloads |

Where:

- each message has its own `command`
- in `HeaderRouted` variants, each message also has its own `group_addr`
- all fields inside one message must have equal total field size

## 5. Message Structures

The message header depends on `protocol_id`.

### 5.1 `0x01 = BF1-Std-HeaderRouted`

| Order | Field | Size | Description |
|---|---|---:|---|
| 1 | `length` | 1 byte | Total message length |
| 2 | `group_addr` | 2 bytes | First internal route |
| 3 | `info.command` | 10 bits | Command identifier |
| 4 | `info.count` | 6 bits | Number of fields |

### 5.2 `0x02 = BF1-Dense8-HeaderRouted`

| Order | Field | Size | Description |
|---|---|---:|---|
| 1 | `length` | 1 byte | Total message length |
| 2 | `group_addr` | 1 byte | First internal route |
| 3 | `command` | 1 byte | Command identifier |
| 4 | `count` | 1 byte | Number of fields |

### 5.3 `0x03 = BF1-Std-TagRouted`

| Order | Field | Size | Description |
|---|---|---:|---|
| 1 | `length` | 1 byte | Total message length |
| 2 | `info.command` | 10 bits | Command identifier |
| 3 | `info.count` | 6 bits | Number of fields |

### 5.4 `0x04 = BF1-Dense8-TagRouted`

| Order | Field | Size | Description |
|---|---|---:|---|
| 1 | `length` | 1 byte | Total message length |
| 2 | `command` | 1 byte | Command identifier |
| 3 | `count` | 1 byte | Number of fields |

## 6. Field Contract

Field payload format is not globally encoded in the message header.

Instead, each command defines its own field contract, including:

- whether fields are untagged, tag8, or tag16
- data payload layout
- semantic meaning of each field

Supported field forms across the `BF1` family:

- untagged: `data`
- tag8: `tag:u8 + data`
- tag16: `tag:u16 + data`

Rule:

> `tag_len` is defined by the command contract.

This rule applies to all four `BF1` variants.

The current C API does not expose parsed tag metadata as a generic field iterator.
It exposes raw field bytes, and tag extraction remains command-specific.

All fields within one message must have the same total field size:

```text
field_len = tag_len + data_len
```

## 7. Routing Semantics

### 7.1 `HeaderRouted`

Use when one message targets one logical first-level internal route.

- routing source: `MsgHeader.group_addr`
- all fields in one message share the same `group_addr`
- field tag is optional and command-defined

### 7.2 `TagRouted`

Use when each field may carry its own second-level internal route.

- routing source: field tag
- `MsgHeader` does not carry `group_addr`
- tag format is still command-defined

For commands that require tag-based routing, untagged fields are not meaningful unless the command contract explicitly allows them.

In the current C API, `TagRouted` payload is still returned as raw field bytes. A consumer must interpret tag bytes from the command contract.

## 8. Parsing Rules

### 8.1 Packet validation

A packet is valid if:

- total buffer length is at least one packet header plus one minimal message
- `protocol_id` matches a supported `BF1` variant
- packet `length` does not exceed the received buffer length

### 8.2 Message validation

A message is valid if:

- `length` is at least header size plus one data byte
- `count > 0`
- message length fits inside the remaining packet area
- payload size is divisible by `count`

Derived field length:

```text
field_len = (message_length - sizeof(MsgHeader)) / count
```

The actual maximum `count` is always constrained by message length, even if the encoded field is 8-bit.

## 9. Endianness

All multi-byte integers are little-endian.

This includes:

- `group_addr` in `HeaderRouted` variants
- `tag16` values
- command-specific multi-byte payload values

## 10. Recommended Use

### `BF1-Std-HeaderRouted`

Use as the default general-purpose profile when:

- you need `group_addr:u16`
- you need `command:10`
- you need `tag16`

### `BF1-Dense8-HeaderRouted`

Use when:

- `group_addr <= 255`
- `command <= 255`
- dense packing is more important than range

### `BF1-Std-TagRouted`

Use when:

- fields in one message may belong to different internal targets
- you want the richer `Std` command space

### `BF1-Dense8-TagRouted`

Use when:

- you want the most compact tag-routed batch form
- `command <= 255`
- routing and field identity still fit the command-specific tag contract

## 11. Compatibility Rules

- Different `protocol_id` values define different wire formats.
- Implementations must select the parser layout from `protocol_id`.
- Commands may share semantic meaning across variants, but binary layout differs.
- Changing header layout or packed field meaning requires a new `protocol_id`.

## 12. Current C API Notes

- `protocol_id = 0` selects the default profile `0x01 = BF1-Std-HeaderRouted`
- `group_addr` in the writer context is used only by `HeaderRouted` variants
- parsed `group_addr` is reported as `0` for `TagRouted` variants
