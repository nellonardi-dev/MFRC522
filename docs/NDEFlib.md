# NDEFlib

Static-memory NDEF message builder for Arduino-compatible projects.

## Files

- `NDEFlib.h` — public API and configuration.
- `NDEFlib.cpp` — record construction and NDEF serialization.
- `Example.ino` — basic usage and custom converter example.

## Design

The library separates four responsibilities:

1. Input: application strings or `ByteArray` data.
2. Conversion: replaceable string-to-byte converter.
3. Record creation: adds NDEF metadata (TNF, Type and RTD-specific prefixes).
4. Encoding: serializes NDEF headers, lengths, IDs, MB/ME and chunk flags.

Payload data is opaque. MIME, External, Absolute URI and Unknown record builders
copy the supplied bytes without interpreting them.

## Memory model

- No `String`, `malloc`, `new`, STL containers or dynamic allocation.
- A `ByteArray` is a non-owning view.
- Every `create...Record()` call copies the payload into the library.
- Buffer sizes are configurable using the macros in `NDEFlib.h`.
- The default string converter copies the input bytes as-is. Pass valid UTF-8
  when creating a Text RTD with `utf16 == false`.

## String converter

```cpp
bool myConverter(const char *input,
                 uint8_t *output,
                 size_t outputCapacity,
                 size_t *outputLength,
                 void *userData);
ndef.setPayloadConverter(myConverter, myContext);
```

The converter must not write beyond `outputCapacity`, and must set
`outputLength` to the exact number of bytes produced. Return `false` on failure.
Passing `NULL` to `setPayloadConverter()` restores the default converter.

## Supported record types

- Text RTD (`TNF Well Known`, Type `T`): status byte + language + data.
- URI RTD (`TNF Well Known`, Type `U`): URI Identifier Code + URI suffix.
- MIME (`TNF MIME`): MIME Type field + opaque payload.
- External (`TNF External`): domain:type field + opaque payload.
- Absolute URI (`TNF Absolute URI`): URI Type field + opaque payload.
- Unknown (`TNF Unknown`): empty Type field + opaque payload.
- Smart Poster (`TNF Well Known`, Type `Sp`): nested NDEF message with URI
  and optional Text subrecord.
- vCard helper: MIME type `text/vcard`.

## Chunking

`setChunkSize(n)` enables NDEF chunking when a record payload exceeds `n`.
The first chunk uses the original TNF/Type/ID. Continuation chunks use TNF
Unchanged and have no Type or ID. MB is set only on the first physical record;
ME only on the last physical record; CF is set on all non-final chunks.

## Tag formatting limitations

- `TAG_RAW_NDEF`: returns the NDEF message.
- `TAG_TYPE_2`: prepends a Type 2 Capability Container and wraps the message
  in an NDEF TLV. The default CC size byte is `0x12` (commonly NTAG213).
  Set `setType2CapacityByte()` for the actual tag. The NDEF TLV size is checked
  against the configured data-area capacity. This helper does not calculate a
  tag-specific memory layout or perform RF writes.
- `TAG_TYPE_1`, `TAG_TYPE_3`, `TAG_TYPE_4`, `TAG_TYPE_5`: currently return the
  NDEF message bytes only. Complete physical formatting requires tag-specific
  memory layout, attribute blocks, files, or APDU handling and belongs in a
  separate tag transport/adapter layer.

Always call `buildMessage()` before `formatForTag()`.
