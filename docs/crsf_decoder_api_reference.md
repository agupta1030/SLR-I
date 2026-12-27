# CRSF Decoder API Reference

## Overview

`crsf_decoder` (by AndiArvy, MIT license) decodes CRSF serial data sent by a receiver to a microcontroller. In this project:

`RadioMaster T8L → (ELRS radio) → RP1 receiver → (CRSF over UART) → STM32F722`

It decodes two frame types: RC channels and link statistics.

The library does **not** configure the UART or DMA, keep time, detect signal loss, arm or disarm, or send telemetry. Your application does those.

## Requirements

- A C compiler with `<stdint.h>`, `<stddef.h>` and `<string.h>`. The library has no HAL dependency.
- For this project: a UART connected to the receiver's TX, with a shared ground.

## Files and Include

| File | Location |
|---|---|
| `crsf_decoder.h` | `Core/Inc/` |
| `crsf_decoder.c` | `Core/Src/` |

```c
#include "crsf_decoder.h"
```

## Serial Configuration

| Parameter | Value |
|---|---|
| Baud rate | 420000 (usual for ELRS; must match the receiver) |
| Data format | 8 data bits, no parity, 1 stop bit |
| Direction used | Receiver TX to STM32 RX |

## Frame Format

| Byte | Field | Description |
|---|---|---|
| 0 | Sync | Must be `0xC8` |
| 1 | Length | Number of bytes that follow (type + payload + CRC) |
| 2 | Type | `0x16` channels, `0x14` link statistics |
| 3 onward | Payload | 22 bytes (channels) or 10 bytes (link statistics) |
| Last | CRC | CRC-8, polynomial `0xD5`, over type and payload |

## Data Types

### `CRSF_FrameType`

Returned by `CRSF_Feed()`.

| Value | Meaning |
|---|---|
| `CRSF_FRAME_NONE` | No new data: frame incomplete, bad CRC or unsupported type |
| `CRSF_FRAME_CHANNELS` | `channels` was updated |
| `CRSF_FRAME_LINK_STATS` | `link` was updated |

`CRSF_FRAME_NONE` is the normal result for most bytes. It is not necessarily an error.

### `CRSF_Decoder`

Holds the state for one receiver.

| Member | Type | Description |
|---|---|---|
| `channels` | `uint16_t[16]` | Latest decoded channel values |
| `link` | `CRSFLinkStatsFrame` | Latest link statistics |
| `_frame` | `uint8_t[64]` | Internal frame buffer. Do not modify |
| `_used` | `uint8_t` | Internal byte count. Do not modify |

Zero-initialize it before use. A `static` or global variable is zeroed automatically.

```c
static CRSF_Decoder receiver;   // static storage
CRSF_Decoder local = {0};       // local variable
```

### `CRSFLinkStatsFrame`

"Uplink" is transmitter to receiver. "Downlink" is receiver to transmitter.

| Member | Type | Description |
|---|---|---|
| `uplink_RSSI_ant1` | `uint8_t` | Signal strength, antenna 1. Magnitude of a negative dBm value (70 means -70 dBm) |
| `uplink_RSSI_ant2` | `uint8_t` | Signal strength, antenna 2, same format |
| `uplink_succes_rate` | `uint8_t` | Uplink link quality, percent |
| `uplink_SNR` | `int8_t` | Uplink signal-to-noise ratio, dB |
| `diversity_active_ant` | `uint8_t` | Antenna in use |
| `RF_Mode` | `uint8_t` | Code for the radio packet rate mode |
| `uplink_TX_power` | `uint8_t` | Code for transmit power (not milliwatts) |
| `downlink_RSSI` | `uint8_t` | Downlink signal strength, dBm magnitude |
| `downlink_succes_rate` | `uint8_t` | Downlink link quality, percent |
| `downlink_SNR` | `int8_t` | Downlink signal-to-noise ratio, dB |

The spelling `succes` comes from the library. Use it as written.

## Functions

### `CRSF_Feed()`

Processes one received byte.

```c
CRSF_FrameType CRSF_Feed(CRSF_Decoder *decoder, uint8_t byte);
```

| Parameter | Description |
|---|---|
| `decoder` | Decoder state for this receiver |
| `byte` | Next byte, in arrival order |

**Returns:** a `CRSF_FrameType`. Returns `CRSF_FRAME_NONE` if `decoder` is `NULL`.

**Behavior:**

1. Ignores bytes until it sees the sync byte.
2. Rejects a length outside 2 to 62.
3. Collects bytes until the frame is complete.
4. Checks the CRC.
5. Updates `channels` or `link` only for a valid, supported frame.

The function does not block or allocate memory.

```c
for (size_t i = 0; i < length; ++i) {
    if (CRSF_Feed(&receiver, data[i]) == CRSF_FRAME_CHANNELS) {
        last_frame_ms = HAL_GetTick();
    }
}
```

### `CRSF_ResetParser()`

Discards a partly received frame.

```c
void CRSF_ResetParser(CRSF_Decoder *decoder);
```

Call it after a UART error or when you know a frame was abandoned. Previously decoded `channels` and `link` values are **kept**, so they may be old. Passing `NULL` does nothing.

## Compatibility API (not recommended)

```c
extern crsf_statusTypeDef crsf_signal_status;
extern CRSFLinkStatsFrame crsf_link;
extern uint16_t crsf_channels[18];
void crsf_handler(uint8_t *crsf_data);
```

`crsf_handler()` takes a pointer to one byte and updates these globals. It supports only one receiver. Only the first 16 entries of `crsf_channels` are written.

`crsf_signal_status` starts as `CRSF_SIGNAL_LOST` and changes to `CRSF_SIGNAL_OK` after a valid channel frame. **It never changes back.** `CRSF_SIGNAL_FAILSAFE` is declared but never assigned. Do not use this status for failsafe.

Defining `CRSF_LEGACY_CH` makes `CH` an alias for `crsf_channels`.

## Constants

| Constant | Value | Meaning |
|---|---|---|
| `CRSF_MAX_FRAME_SIZE` | 64 | Internal buffer size |
| `CRSF_SYNC_BYTE` | `0xC8` | Start of frame |
| `CRSF_PACKET_RC_CHANNELS` | `0x16` | Channel frame type |
| `CRSF_FRAMETYPE_LINK_STATISTICS` | `0x14` | Link statistics type |
| `CRSF_NUM_CHANNELS` | 16 | Channel count |
| `CRSF_RC_LENGTH` | 24 | Length byte of a channel frame |
| `CRSF_LINK_STATS_LENGTH` | 12 | Length byte of a link statistics frame |

`MAX_PACKET_SIZE`, `TELEM_SIZE` and `RC_CH_SIZE` are older aliases for the size constants.

## Channel Values

Channels are 11-bit raw values (0 to 2047).

| Raw | Approximate microseconds | Position |
|---|---|---|
| 172 | 988 | Low |
| 992 | 1500 | Center |
| 1811 | 2012 | High |

```c
int32_t us = ((int32_t)raw - 992) * 5 / 8 + 1500;
```

Project channel map (verify on your radio):

| Array index | Channel | Use |
|---|---|---|
| 0 | CH1 | Roll |
| 1 | CH2 | Pitch |
| 2 | CH3 | Throttle |
| 3 | CH4 | Yaw |
| 4 | CH5 (AUX1) | Arm switch (SE) |

## Failsafe and Concurrency

The library has no timer. A receiver can stop sending channel frames when the link is lost, while the old values stay in memory. Record the time of each channel frame and treat old data as lost.

```c
bool lost = !have_frame || (HAL_GetTick() - last_frame_ms > 300);
```

The library is not protected against concurrent access. If an interrupt feeds the decoder and the main loop reads it, copy the values with that interrupt blocked.

## Basic Testing Procedure

Remove the propellers and keep motor power disconnected.

1. Configure the UART and confirm bytes are arriving.
2. Confirm `CRSF_Feed()` returns `CRSF_FRAME_CHANNELS`.
3. Move each control and check the matching channel.
4. Switch off the transmitter and confirm your timeout triggers.

## Limitations

- Decodes only channel and link statistics frames.
- Accepts only frames starting with `0xC8`.
- No telemetry transmission.
- No timeout or failsafe handling.
- No count of CRC errors or dropped frames.
- After a false sync or a bad CRC, the consumed bytes are not rescanned, so a following frame can be lost.

## References

- Library: https://github.com/AndiArvy/crsf_decoder
- CRSF specification: https://github.com/tbs-fpv/tbs-crsf-spec/blob/main/crsf.md
