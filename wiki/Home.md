# ByteFlow Wiki

ByteFlow is a compact binary protocol family for batching fields under a command in small transport frames such as CAN FD.

## Start Here

- [How To Use ByteFlow](How-To-Use-ByteFlow.md)

## Core Topics

- packet layout
- message layout
- protocol variants
- routing modes
- command and count packing
- field tagging
- parsing and validation
- versioning

## Quick Facts

- packet header: `protocol_id + length`
- `BF1` has 4 `protocol_id` variants
- `HeaderRouted` uses `MsgHeader.group_addr`
- `TagRouted` uses field tag routing
- field tag length is defined by the command contract
- all fields in one message must have equal total size
