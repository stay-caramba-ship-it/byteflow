# ByteFlow

ByteFlow is a compact binary protocol family for packing multiple fixed-shape fields into a single transport frame.

```text
ByteFlow is source-available for noncommercial use.
Commercial use requires a separate paid license.
```

The `BF1` family targets `CAN FD` payloads up to 64 bytes and favors:

- low framing overhead
- simple parsing on microcontrollers
- batching multiple fields under one command
- explicit protocol variants selected by `protocol_id`
- command-defined field tags with lengths `0/8/16`

This `publish/` directory is a ready-to-export skeleton for a standalone public repository.

## License

This project is source-available for noncommercial use.

- Noncommercial use: see [LICENSE](LICENSE)
- Commercial use: see [COMMERCIAL.md](COMMERCIAL.md)

This is not an OSI open source license, because commercial use requires a separate paid license.

## Repository Layout

- [SPEC.md](SPEC.md) - protocol specification
- [LICENSE](LICENSE) - noncommercial source-available license notice
- [COMMERCIAL.md](COMMERCIAL.md) - commercial licensing path
- [wiki/Home.md](wiki/Home.md) - wiki landing page
- [wiki/How-To-Use-ByteFlow.md](wiki/How-To-Use-ByteFlow.md) - getting started guide

## BF1 Variants

The `BF1` family currently defines four protocol variants:

- `0x01 = BF1-Std-HeaderRouted`
- `0x02 = BF1-Dense8-HeaderRouted`
- `0x03 = BF1-Std-TagRouted`
- `0x04 = BF1-Dense8-TagRouted`

## Routing Model

ByteFlow is intended for composite devices with transport-level addressing outside the protocol and one or more additional internal routing levels inside the device.

- Transport routing is handled by the outer transport, for example `CAN FD ID`.
- `HeaderRouted` stores the first internal route in `MsgHeader.group_addr`.
- `TagRouted` stores the second internal route in the field tag.

## Field Contract Rule

`tag_len` is defined by the command contract.

That rule is the same for all four `BF1` variants:

- untagged field
- tag8 field
- tag16 field

The current C API exposes message payload as raw field bytes. Tag extraction remains command-specific.

## Example

Example `MsgHeader` for `0x01 = BF1-Std-HeaderRouted`:

```text
length      (u8)
group_addr  (u16)
info        (u16)   // [9:0]=command, [15:10]=count
```

Note:

- `protocol_id = 0` in the C API selects the default profile `0x01`
- `group_addr` in the C API is used only by `HeaderRouted` variants

## Status

This draft reflects the current implementation and the protocol notes captured in `The Byte-Flow Protocol (BF).docx`.
