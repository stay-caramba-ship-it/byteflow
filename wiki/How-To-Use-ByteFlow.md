# How To Use ByteFlow

## 1. Understand the Model

ByteFlow has three levels:

1. transport frame
2. ByteFlow packet
3. ByteFlow messages and fields

A packet contains one or more messages. A message contains one command and one or more same-sized fields.

In composite devices, transport routing happens first, and ByteFlow provides additional in-device routing.

## 2. Choose a Variant

`BF1` currently defines four wire formats:

- `0x01 = BF1-Std-HeaderRouted`
- `0x02 = BF1-Dense8-HeaderRouted`
- `0x03 = BF1-Std-TagRouted`
- `0x04 = BF1-Dense8-TagRouted`

`HeaderRouted` stores the first internal routing level in `MsgHeader.group_addr`.

`TagRouted` stores the second internal routing level in the field tag.

## 3. Packet Structure

```text
[PackHeader][MsgHeader][fields...][MsgHeader][fields...] ...
```

Packet header:

```text
protocol_id : u8
length      : u8
```

Example `MsgHeader` for `0x01 = BF1-Std-HeaderRouted`:

```text
length      : u8
group_addr  : u16
info        : u16
```

Where:

- `info[9:0]` is `command`
- `info[15:10]` is `count`

Dense8 variants use explicit `u8 command` and `u8 count`.

TagRouted variants omit `group_addr` from `MsgHeader`.

## 4. Choose a Command Contract

Each command defines the field shape.

Examples:

- untagged fields for simple payload arrays
- `tag8 + data` for compact indexed values
- `tag16 + data` for larger key spaces

ByteFlow does not encode tag mode in the message header. Sender and receiver must agree on the command contract.

Rule:

- `tag_len` is defined by the command contract
- this rule is the same for all four `BF1` variants

The current C API returns raw field bytes. If your command uses tags, tag extraction is still command-specific.

## 5. Encode a Message

To build a message:

1. choose the `protocol_id` variant
2. choose `command`
3. choose routing mode data:
   `group_addr` for `HeaderRouted`, or field tag routing for `TagRouted`
4. append one or more fields of identical total size

Example logic for `BF1-Std-HeaderRouted`:

```text
group_addr = 0x1234
command    = 0x0021
count      = 3
fields     = [tag8 + u16_value] x 3
```

## 6. Parse a Packet

Receiver flow:

1. check `protocol_id`
2. validate packet `length`
3. select the corresponding message layout
4. iterate over messages
5. read routing data, `command`, and `count`
6. derive `field_len` from payload size and `count`
7. decode each field according to the command contract

For `TagRouted` variants, this includes decoding the route key from the field tag bytes.

## 7. Important Rule

All fields in one message must have the same total size.

That means this is valid:

```text
tag8 + u16
tag8 + u16
tag8 + u16
```

And this is not valid:

```text
tag8 + u16
tag8 + u32
```

## 8. Routing Guidance

- Use `HeaderRouted` when one message belongs to one internal group.
- Use `TagRouted` when fields inside one message need individual route keys.
- Use `Std` when you need `group_addr:u16`, `command:10`, or `tag16`.
- Use `Dense8` when compactness matters more than range.

## 9. Practical Guidance

- keep commands stable once published
- document every command's field contract clearly
- reserve command ranges before public adoption
- treat changes to binary layout as protocol-version changes
- keep parsing defensive on embedded targets
- document clearly when `group_addr` is ignored by the selected profile
