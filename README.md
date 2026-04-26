# JLU-Scribe
Juno's Lab Utilities: Scribe; A self contained module providing an API for performant logging

## Purpose
This module, while portable, is designed with embedded applications in mind, priortizing small memory footprint and CPU impact. Often times the most signicant bottle neck for a program is the serial interface, blocking a resource restricted system (e.g. a program running on a single 48Mhz core).

That being said, portability is still a core feature; The purpose is for this module to be available for any processor requiring compact yet performant logging.

Data integrity is _not_ a feature of this module. It is assumed that the Message structure will be wrapped in such a way as to reasonably ensure data integrity (e.g. TCP, ECC, J2)

## Theory of Operation
### Overview
There's generally 3 parts of logging that is responsible for the lion's share of performance issues:
- slow print/transmit speeds
- expensive formatting operations
- blocking operation

This logger has configurable features that address each of these parts:
- minimized redundancy in transmission
- deferred formatting
- asynchronous / thread-safe / reentrant design

<br>
The overall structure of the system is defined by 2 core components, and a protocol linking them: The Logger module running as part of the target application(s) that generates messages, the Interpreter module that processes and renders messages, and the protocol the two use to encode and decode messages. Most of this documentation will focus on the protocol as that is core to the behavior of Scribe, and defines how the two modules interact.

The asynchronous, thread-safe, reentrant design is achieved by populating a data structure with the necessary log data, and storing that structure in a queue to be processed later / by another thread.

deferred formatting is achieved by saving logs as in structure form, without any string formatting, processing, or immediate printing/transmitting (i.e. looks like a printf statement that is saved to shared memory).

Finally, minimized redundancy is achieved by sending the format of repetive logs as few times as possible. For example, if a log statement was present in a loop such as ```printf("Loop #: %d\n", i)```. The first time this statement is reached, two messages are generated: a Format message and an Entry message:
```
// NOTE: This is an illustrative representation, not the true structure
{
    {
        index: {FILE_INDEX << 8 | LINE_INDEX}
        format: "Loop #: %d\n",
    },
    {
        index: {FILE_INDEX << 8 | LINE_INDEX}
        arguments: {i_0},
    }
}
```

However, subsequent iterations of the same log can instead reference the format by referencing the index while omitting the Format message:
```
// NOTE: This is an illustrative representation, not the true structure
{
    {
        index: {FILE_INDEX << 8 | LINE_INDEX}
        arguments: {i_1},
    },
    {
        index: {FILE_INDEX << 8 | LINE_INDEX}
        arguments: {i_2},
    },
    {
        ...
    },
    {
        index: {FILE_INDEX << 8 | LINE_INDEX}
        arguments: {i_n},
    },
}
```

This has the added benefit of compressing integral data values aswell. UINT32_MAX is ~4 billion, which would take 9 bytes as decimal value using raw ASCII (excluding separators) to represent, despite being optimally stored in 4 bytes. This applies to floating point values equally as well.

There are three categories of operation available to the logger:
- Write Log; for the data-of-interest logged by the system
- Query Logger; For querying run-time information, and information about the logger itself
- Update Epoch; For defining and broadcasting the current state of the time-tracking epoch

Because logs are stored in structures that often are populated with only partial information, a dedicated logging utility is required to parse and log capture messages. This is meant to be possible in real-time, as log messages are coming in, or after the fact using captured and saved messages (saved either from a serial transmission, or in local flash). These logging utilities are free to render and export processed log files at their discretion.

### Log Message

The specific structure of each Message varies by the type:

#### Log Structure
| Byte index    | Name                  | Type      | Description
|--------------:|-----------------------|-----------|-
|             0 | Config                | uint8     | Metadata about the Message.
|             1 | Index                 | uint16    | Index associated with the log
|             3 | Arg Count             | uint8     | Field describing the length of the Message
|             4 | Arguments             | uint8[]   | Packed array of log arguments; <br> The first argument is a timestamp <br> If type is LONGHAND, the second argument is the format string. <br> The rest of the arguments are present in the order they appear in.

##### Payload Config Field

| Bit Index     | Name                  | Description
|--------------:|-----------------------|-
|      [02:00]  | Type                  | Describes the way the log contents are encoded
|           3   | Query                 | Paired with the Type field, it can request the logger answer certain queries
|           4   | RESERVED4             | Reserved for future use
|      [07:05]  | Level                 | Describes the severity level of the log

#### Type enum
| Value         | Name                  | Description
|--------------:|-----------------------|-
|           0x0 | VERSION               | Sent to define what version the logger adheres to
|           0x1 | FORMAT GLOBAL         | Used to define the _intended_ rendering appearance; Client implementation optional
|           0x2 | FORMAT INDEX          | Used to link a format to a given index
|           0x3 | FORMAT EPOCH          | Used to update the time stamp format
|           0x4 | CONCAT                | Renders the body of this message as an ENTRY (with the format, minus the header) and concatonates it onto the end of the last _valid_ log
|           0x5 | CONTROL               | Allows the logger to send commands to augment the rendering client (e.g. where to log certain indecies, switch files, deleting logs, etc); Client implementation optional
|           0x6 | ENTRY                 | Creates a log entry using provided index and arguments; Used with an already defined format
|           0x7 | EPOCH UPDATE          | Sent to update the time stamp reference

#### Level enum
| Value         | Name                  | Description
|--------------:|-----------------------|-
|           0x0 | CRITICAL              | Highest priority events; Catastrophic errors and important successes
|           0x1 | ERROR                 | Marks failure to accomplish certain non-critical tasks
|           0x2 | WARNING               | Warnings about abnormal behavior or low priority malfunctions
|           0x3 | INFO                  | Logs low priority informational events (e.g. something new happened)
|           0x4 | DEBUG0                | Low priority messages used for debugging; Level 0
|           0x5 | DEBUG1                | Low priority messages used for debugging; Level 1
|           0x6 | DEBUG2                | Low priority messages used for debugging; Level 2
|           0x7 | DEBUG3                | Low priority messages used for debugging; Level 3


#### Argument Structure
| Byte index    | Name                  | Type      | Description
|--------------:|-----------------------|-----------|-
|             0 | Metadata              | uint8     | Contains info on how data is stored; May be optimized into format in future
|             1 | Count                 | uint8     | Number of elements in argument structure
|             2 | Head                  | uint8     | Start of raw argument data

_NOTE: If length is set to zero, it is assumed that another array structure is concatenated onto the end_


##### Argument Metadata
| Bit Index     | Name                  | Description
|--------------:|-----------------------|-
|             7 | Type                  | 0 for numerical, 1 for text (UTF)
|             6 | Endian                | 0 for big, 1 for little (numerical types only)
|             5 | Point                 | 0 for integer, 1 for floating point (numerical types only)
|       [04:00] | Pitch                 | Size/Sub-type of data elements (e.g. u8 vs u64, utf-8 vs utf-32, f32 vs f64)

Format data specifies things such as how argument data is scaled, rounded, and/or truncated for rendering (i.e. 'how to make it pretty'), while arguments supply the metadata necessary to interpret the data itself (i.e. 'how to interpret the byte stream'). The data within each argument structure is readable and well-typed, even without knowing its corresponding format. This allows the format to concern itself with how the end user should see the rendered data, without concern of exactly how said data will arrive (e.g. as a u8, u64, float, or even numerical data rendered as text).

When the logger encounters an argument incompatible with the associated format, a warning is generated displaying the raw format and the arguments before resuming processing

### Format Strings

Format strings are responsible for determining how argument data is transformed and rendered before being placed into the final log string. Because formats are sent over as basically just strings, there are many different styles of format strings can take (C-style printf, C#-style positional formatting, etc).

The default format string specification is encoded below, but may be extended in future using CONTROL type log messages.

#### Juno Format

Inspired by various different formatting styles, without adhering to any one specific style. Best for portability across many different Scribe interpreters.


#### Format Structure

Fomats are sent in standard Log Message structs:

_Example of a format Log Message containing a format string and P-1 styles_ <br>
_NOTE:_<br>
$n_m = \text{Total Length of Argument Field m in Bytes}$ <br>
$h_m = \text{Starting byte of Argument Field m} = \sum_{i=0}^{m-1} n_i$

| Byte index        | Name                  | Type      | Description
|------------------:|-----------------------|-----------|-
|                 0 | Config                | uint8     | Set to 0x02
|                 1 | Index                 | uint16    | Set to the desired format index <br> If it is already set it will be overwritten
|                 3 | Argument Count        | uint8     | Number of arguments (including format)
|             $h_0$ | Format String         | Argument (string) | Contains a raw sequence of UTF-8 bytes. <br>Total length of this argument is $n_0$ bytes
| ...               | ...                   | ...       | ...
|             $h_P$ | Argument Style P-1    | Argument (string) | Contains formatting data for Style p <br>Total length of this argument is $n_P$ bytes

_Example of a FORMAT\_INDEX Log Message and ENTRY Log Message:_

```
[
    {
        config:
        {
            type: FORMAT_INDEX
            query: False
            level: N/A
        },

        index: 0xDE, // NOTE: arbitrary
        count: 3,
        args:
        [
            {
                metadata:
                {
                    type: UTF,
                    pitch: 1
                },
                count: 51,
                head: "A {0:0} costs ${1:1} and is stored at {2:2} degrees"
            },
            {
                metadata:
                {
                    type: UTF,
                    pitch: 1
                },
                count: 1,
                head: "p",  // Plain-text
            },
            {
                metadata:
                {
                    type: UTF,
                    pitch: 1
                },
                count: 4,
                head: "dr-2",   // decimal, round to the nearest 2 digits after the decimal point
            },
            {
                metadata:
                {
                    type: UTF,
                    pitch: 1
                },
                count: 5,
                head: "+dr+1",  // include sign, decimal round to the nearest 1 digit before the decimal
            },
        ]
    },
    {
        config:
        {
            type: ENTRY
            query: False
            level: N/A
        },

        index: 0xDE, // NOTE: arbitrary
        count: 3,
        args:
        [
            {
                metadata:
                {
                    type: UTF,
                    pitch: 1
                },
                count: 1,
                head: "banana"
            },
            {
                metadata:
                {
                    type: NUMBER,
                    point: FLOATING_POINT,
                    pitch: 4
                },
                count: 1,
                head: 0x3FF03E42    // 1.8769 in IEEE-754
            },
            {
                metadata:
                {
                    type: NUMBER,
                    point: FIXED_POINT,
                    pitch: 2
                },
                count: 1,
                head: 0xFEEF    // -273 in twos complement
            },
        ]
    },
]

output: "A banana costs $1.87 and is stored at -270 degrees"
```

## API

This proposed API uses va_lists to make arbitrary length function calls, and the _Generic macro available in C11 and later to identify argument type for Argument Structure construction.

```LOG_DEBUG ("A {0:0} costs ${1:1} and is stored at {2:2} degrees", "banana", cost_usd, temp_k);```


## Change Log

| Date          | Version | Author                  | Description
|--------------:|---------|-------------------------|--
| 2026-04-20    | 0.1     | Brooke Juno Leinberger  | Initial MVP Plan