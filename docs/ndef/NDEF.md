# NDEFlib

Static-memory NDEF message builder for Arduino-compatible projects.

## Overview

`NDEFLib` builds NFC Data Exchange Format (NDEF) records and messages using fixed-size buffers. It has no Arduino dependency and can also be compiled on a standard PC, making it suitable for unit testing.

The library separates NDEF message construction from tag-specific communication:

- **Input and conversion:** accepts application strings or binary `ByteArray` data.
- **Record construction:** adds the NDEF metadata and any required RTD-specific prefixes.
- **Message encoding:** serializes records into an NDEF message, including record flags, lengths and optional chunking.
- **Tag formatting:** optionally wraps the message in a supported tag container.

The library does not communicate with an NFC reader or write data to a physical tag.

## Design and architecture

Application data is supplied to record builders. The selected builder creates the corresponding NDEF record metadata and stores the record in an internal shared buffer.

The message encoder later serializes all stored records into the final NDEF byte stream.

The main responsibilities are:

| Component | Responsibility |
|---|---|
| Input | Application strings or binary data |
| Payload converter | Optional string-to-byte conversion |
| Record builders | TNF, Type, RTD prefixes and payload |
| Message encoder | NDEF record headers, lengths and flags |
| Tag formatter | Raw NDEF or Type 2 Tag container |

Payload data is treated as opaque bytes unless a record builder needs to prepend specific metadata.

## Memory model

The implementation uses fixed-size buffers and does not use:

- `String`
- `malloc()` or `new`
- STL containers
- Dynamic memory allocation

### ByteArray

`ByteArray` is a non-owning view of a byte sequence:

```cpp
struct ByteArray {
    const uint8_t *data;
    size_t length;
};
```

It does not allocate or own memory.

When a record is created through a `ByteArray` API, the supplied Type, ID and payload data are copied into the library's internal storage. The caller can therefore reuse its original buffer after the record creation call returns.

### Configurable buffer sizes

The following macros can be overridden before including `NDEFlib.h`:

| Macro | Default | Description |
|---|---:|---|
| `NDEF_MAX_PAYLOAD_SIZE` | 512 | Maximum payload size of a record |
| `NDEF_MAX_CONVERTED_SIZE` | 512 | Payload converter output buffer |
| `NDEF_MAX_MESSAGE_SIZE` | 2048 | Encoded NDEF message buffer |
| `NDEF_MAX_RAW_SIZE` | `NDEF_MAX_MESSAGE_SIZE + 16` | Tag output buffer |
| `NDEF_MAX_RECORDS` | 8 | Maximum number of records |
| `NDEF_MAX_TYPE_SIZE` | 127 | Maximum Type field size |
| `NDEF_MAX_ID_SIZE` | 32 | Maximum Record ID size |
| `NDEF_MAX_ARENA_SIZE` | 2048 | Shared storage for record Type, ID and payload data |

All records share the same arena. The total stored data must fit in `NDEF_MAX_ARENA_SIZE`.

## Payload conversion

The library provides a replaceable converter for string-based record creation.

```cpp
typedef bool (*PayloadConverter)(
    const ByteArray *input,
    uint8_t *output,
    size_t outputCapacity,
    size_t *outputLength,
    void *userData
);
```

Register a custom converter with:

```cpp
ndef.setPayloadConverter(myConverter, myContext);
```

The converter receives:

- `input`: input byte view.
- `output`: destination buffer provided by the library.
- `outputCapacity`: maximum writable output size.
- `outputLength`: exact number of bytes produced.
- `userData`: optional caller-owned context.

The converter must not write beyond `outputCapacity`, must set `outputLength`, and must return `false` on failure.

Passing `NULL` restores the default converter:

```cpp
ndef.setPayloadConverter(NULL);
```

The default converter copies the input bytes without changing them.

### Conversion behavior

String-based record APIs use the configured converter. `ByteArray`-based APIs copy the supplied bytes directly and do not invoke the converter.

The conversion methods are also available independently:

```cpp
bool convertBytes(const ByteArray *input, ByteArray *output);
bool convertString(const char *input, ByteArray *output);
```

The returned `ByteArray` points to the internal conversion buffer. Its contents are overwritten by the next conversion, so they must be consumed or copied before another conversion is performed.

The input must not point into the conversion buffer.

### String representation

The default converter performs a plain byte copy. It does not perform UTF-8 or UTF-16 conversion.

For a Text RTD created with `utf16 == false`, provide valid UTF-8 payload bytes. When `utf16 == true`, the caller is responsible for supplying appropriately encoded UTF-16 bytes.

## Supported NDEF record types

The library provides builders for the following record types.

### Text RTD

```cpp
bool createTextRecord(
    const ByteArray *payload,
    const char *language = "en",
    bool utf16 = false
);

bool createTextRecord(
    const char *text,
    const char *language = "en",
    bool utf16 = false
);
```

Creates a Well Known record with Type `T`.

The payload is preceded by a Text RTD status byte and language code:

- Bit 7 of the status byte indicates UTF-16 when set, or UTF-8 when clear.
- The remaining status bits contain the language-code length.
- The language code follows the status byte.
- The text data follows the language code.

The language code must contain between 1 and 63 bytes.

### URI RTD

```cpp
bool createUriRecord(
    const ByteArray *payload,
    UriIdentifierCode identifier
);

bool createUriRecord(
    const char *uriSuffix,
    UriIdentifierCode identifier
);
```

Creates a Well Known record with Type `U`.

The URI payload consists of:

1. One URI Identifier Code byte.
2. The supplied URI suffix bytes.

The `UriIdentifierCode` enumeration provides the NFC Forum URI prefix codes, including `URI_HTTP_WWW`, `URI_HTTPS_WWW`, `URI_HTTP`, `URI_HTTPS`, `URI_TEL`, `URI_MAILTO` and other defined identifiers.

`URI_NONE` represents an empty prefix.

### MIME record

```cpp
bool createMimeRecord(
    const ByteArray *payload,
    const char *mimeType
);

bool createMimeRecord(
    const char *text,
    const char *mimeType
);
```

Creates a MIME Media record (`TNF MIME`).

The MIME type is stored in the Type field. The supplied payload is copied without interpretation.

The MIME type must be non-empty and contain `/`.

### External record

```cpp
bool createExternalRecord(
    const ByteArray *payload,
    const char *domainType
);

bool createExternalRecord(
    const char *text,
    const char *domainType
);
```

Creates an External Type record (`TNF External`).

The Type field contains the supplied `domain:type` value. The payload is opaque.

The domain/type string must be non-empty and contain `:`.

### Absolute URI record

```cpp
bool createAbsoluteUriRecord(
    const ByteArray *payload,
    const char *uriType
);

bool createAbsoluteUriRecord(
    const char *text,
    const char *uriType
);
```

Creates an Absolute URI record (`TNF Absolute URI`).

The supplied URI is stored in the Type field. The payload is copied as-is.

### Unknown record

```cpp
bool createUnknownRecord(const ByteArray *payload);
bool createUnknownRecord(const char *text);
```

Creates an Unknown record (`TNF Unknown`) with an empty Type field.

### Smart Poster

```cpp
bool createSmartPosterRecord(
    const ByteArray *uriPayload,
    UriIdentifierCode uriIdentifier,
    const ByteArray *titlePayload = NULL,
    const char *titleLanguage = "en"
);

bool createSmartPosterRecord(
    const char *uriSuffix,
    UriIdentifierCode uriIdentifier,
    const char *title = NULL,
    const char *titleLanguage = "en"
);
```

Creates a Well Known Smart Poster record with Type `Sp`.

The payload is a nested NDEF message containing:

- A URI RTD subrecord.
- An optional Text RTD title subrecord.

The nested records are encoded directly into the shared arena. The outer Smart Poster record is committed only after its construction succeeds.

The string overload uses the configured converter for the URI and optional title.

### vCard helper

```cpp
bool createVCardRecord(const ByteArray *vcard);
bool createVCardRecord(const char *vcard);
```

Creates a MIME record using the MIME type `text/vcard`.

## Record IDs

An optional Record ID can be assigned to the most recently created record:

```cpp
bool setLastRecordId(const uint8_t *id, size_t idLength);
bool setLastRecordId(const char *id);
```

The maximum ID length is controlled by `NDEF_MAX_ID_SIZE`.

The ID is stored in the shared arena and is serialized in the record header when present.

## NDEF message encoding

After creating the records, call:

```cpp
bool buildMessage();
```

The encoder serializes the stored logical records into the NDEF message buffer.

Each physical record contains the NDEF header, Type Length, Payload Length, optional ID Length, Type, ID and Payload fields.

The encoder handles the following header flags:

| Flag | Meaning |
|---|---|
| MB | Message Begin |
| ME | Message End |
| CF | Chunk Flag |
| SR | Short Record |
| IL | ID Length present |

For short records, the payload length is encoded in one byte. For longer records, the encoder uses the four-byte payload length field.

MB is set on the first physical record and ME on the last physical record.

The encoded message can be retrieved with:

```cpp
const uint8_t *getNDEFMessage(size_t *length = NULL) const;
```

The returned pointer refers to the internal message buffer.

## NDEF chunking

Chunking can be enabled by setting a maximum payload size per chunk:

```cpp
ndef.setChunkSize(64);
```

A value of zero disables chunking.

When a record payload exceeds the configured chunk size, the encoder splits it into multiple physical records.

- The first chunk uses the original TNF, Type and optional ID.
- Continuation chunks use TNF Unchanged (`0x06`).
- Continuation chunks do not contain Type or ID fields.
- CF is set on every non-final chunk.
- MB is set only on the first physical record of the complete message.
- ME is set only on the final physical record of the complete message.

Chunking does not change the logical record stored by the builder.

## Tag formatting

After building the NDEF message, it can optionally be formatted for a supported tag type:

```cpp
bool formatForTag(NDEFTagType tagType);
```

Supported formats can be checked with:

```cpp
static bool isTagTypeSupported(NDEFTagType tagType);
```

The current implementation supports:

| Tag type | Support | Output |
|---|---|---|
| `TAG_RAW_NDEF` | Yes | Bare NDEF message |
| `TAG_TYPE_2` | Yes | Capability Container + NDEF TLV + terminator |
| `TAG_TYPE_1` | No | Explicit error |
| `TAG_TYPE_3` | No | Explicit error |
| `TAG_TYPE_4` | No | Explicit error |
| `TAG_TYPE_5` | No | Explicit error |

Unsupported formats return `false` with an explicit error. They do not silently return a bare NDEF message.

### Raw NDEF

`TAG_RAW_NDEF` copies the encoded NDEF message into the raw output buffer without adding a tag container.

### Type 2 Tag

`TAG_TYPE_2` generates:

1. A four-byte Capability Container (CC).
2. An NDEF TLV (`0x03`).
3. The NDEF message length.
4. The encoded NDEF message.
5. The Terminator TLV (`0xFE`).

The default Capability Container data-area size byte is `0x12`, corresponding to 144 bytes (18 × 8 bytes), commonly used by NTAG213.

Set the capacity byte for the actual tag:

```cpp
ndef.setType2CapacityByte(0x12);
```

The data-area size is calculated as:

```cpp
availableDataArea = capacityByte * 8;
```

The formatter checks that the NDEF TLV, its length field, the message and the terminator fit in the configured data area.

For NDEF TLV lengths below `0xFF`, a one-byte length field is used. Larger messages use the extended TLV length representation.

The Type 2 output is not padded to four-byte pages. The returned data begins with the Capability Container, corresponding to page 3 on NTAG/Ultralight tags, and the user data begins at page 4.

The caller or tag adapter is responsible for completing the final four-byte page when writing to physical tag memory.

### Raw tag data

Retrieve the formatted output with:

```cpp
const uint8_t *getRawTagData(size_t *length = NULL) const;
```

The returned pointer refers to the internal raw output buffer.

The formatter does not calculate a tag-specific memory layout, perform RF communication or write pages to the tag.

## Main API reference

| Method | Description |
|---|---|
| `NDEFLib()` | Initializes the builder |
| `reset()` | Clears records and built output |
| `setPayloadConverter()` | Sets or restores the payload converter |
| `convertBytes()` | Converts a byte view |
| `convertString()` | Converts a C string |
| `stringToArray()` | Creates a non-owning C-string byte view |
| `isTagTypeSupported()` | Checks supported tag formats |
| `createTextRecord()` | Creates a Text RTD |
| `createUriRecord()` | Creates a URI RTD |
| `createMimeRecord()` | Creates a MIME record |
| `createExternalRecord()` | Creates an External record |
| `createAbsoluteUriRecord()` | Creates an Absolute URI record |
| `createUnknownRecord()` | Creates an Unknown record |
| `createSmartPosterRecord()` | Creates a Smart Poster record |
| `createVCardRecord()` | Creates a vCard MIME record |
| `setLastRecordId()` | Assigns an ID to the most recent record |
| `setChunkSize()` | Configures NDEF chunking |
| `setType2CapacityByte()` | Configures Type 2 CC capacity |
| `buildMessage()` | Encodes the stored records into an NDEF message |
| `formatForTag()` | Creates the selected tag representation |
| `getNDEFMessage()` | Returns the encoded NDEF message |
| `getRawTagData()` | Returns the formatted tag data |
| `getLastError()` | Returns the most recent error message |

## Error handling

Most operations return `bool`:

- `true` indicates success.
- `false` indicates failure.

The most recent error can be retrieved with:

```cpp
const char *error = ndef.getLastError();
```

Errors include invalid arguments, invalid TNF or Type values, exceeded buffer limits, converter failures, missing records and unsupported tag formats.

## Reset behavior

```cpp
ndef.reset();
```

`reset()` discards all stored records and clears the built message and raw output lengths.

The following settings are preserved:

- Payload converter and its user context.
- Chunk size.
- Type 2 capacity byte.

This allows the same builder configuration to be reused for subsequent messages.

## Usage example

```cpp
#include "NDEFlib.h"

NDEFLib ndef;

void setup() {
    // Add a Text RTD.
    if (!ndef.createTextRecord("Hello NFC", "en", false)) {
        return;
    }

    // Add a URI RTD.
    if (!ndef.createUriRecord(
            "example.com",
            URI_HTTPS_WWW)) {
        return;
    }

    // Encode the NDEF message.
    if (!ndef.buildMessage()) {
        return;
    }

    // Format it for a Type 2 Tag.
    ndef.setType2CapacityByte(0x12);

    if (!ndef.formatForTag(TAG_TYPE_2)) {
        return;
    }

    // Retrieve the bytes to be written by a tag adapter.
    size_t dataLength = 0;
    const uint8_t *data = ndef.getRawTagData(&dataLength);

    // 'data' points to the formatted output.
    // The tag adapter is responsible for writing it to the tag.
}

void loop() {
}
```

## Integration with RC522_NTAG21X

`NDEFLib` is independent of the MFRC522 driver and the ISO/IEC 14443-A protocol layer.

Its responsibility ends when it produces the byte sequence representing an NDEF message or a supported tag container.

The NTAG21X layer is responsible for tag-specific operations, including:

- NTAG memory and page management.
- Reading and writing physical pages.
- Handling tag-specific capacity and layout.
- Transferring the formatted NDEF data to the tag.

This separation allows the NDEF builder to be reused with other NFC tag technologies and transports.

## Implementation scope

The current library implements NDEF record creation, message serialization, optional chunking, raw NDEF output and Type 2 Tag formatting.

It does not currently implement:

- NDEF message decoding or parsing.
- Type 1, Type 3, Type 4 or Type 5 tag formatting.
- Tag-specific memory layout calculation.
- RF communication or physical tag writing.
- Automatic character-set conversion in the default converter.

These responsibilities belong to separate parsing, tag-formatting or transport layers.