#include "NDEFlib.h"
#include <string.h>

NDEFLib::NDEFLib()
    : recordCount(0),
      arenaUsed(0),
      messageLength(0),
      rawLength(0),
      chunkSize(0),
      type2CapacityByte(0x12),
      payloadConverter(&NDEFLib::defaultConverter),
      converterUserData(NULL),
      lastError("OK") {
}

void NDEFLib::reset() {
    recordCount = 0;
    arenaUsed = 0;
    messageLength = 0;
    rawLength = 0;
    lastError = "OK";
}

bool NDEFLib::setError(const char *message) {
    lastError = message;
    return false;
}

const char *NDEFLib::getLastError() const {
    return lastError;
}

/* ------------------------------------------------------------------ */
/* Conversion                                                          */
/* ------------------------------------------------------------------ */

bool NDEFLib::defaultConverter(const ByteArray *input, uint8_t *output,
                               size_t outputCapacity, size_t *outputLength,
                               void *userData) {
    (void)userData;

    if (!input || !output || !outputLength) return false;
    if (input->length && !input->data) return false;
    if (input->length > outputCapacity) return false;

    if (input->length) memcpy(output, input->data, input->length);
    *outputLength = input->length;
    return true;
}

void NDEFLib::setPayloadConverter(PayloadConverter converter, void *userData) {
    payloadConverter = converter ? converter : &NDEFLib::defaultConverter;
    converterUserData = userData;
}

ByteArray NDEFLib::stringToArray(const char *input) {
    ByteArray result;
    result.data = reinterpret_cast<const uint8_t *>(input);
    result.length = input ? strlen(input) : 0;
    return result;
}

bool NDEFLib::isTagTypeSupported(NDEFTagType tagType) {
    return tagType == TAG_RAW_NDEF || tagType == TAG_TYPE_2;
}

bool NDEFLib::convertBytes(const ByteArray *input, ByteArray *output) {
    if (!input || !output) return setError("Invalid conversion argument");
    if (input->length && !input->data) return setError("Conversion input pointer is null");

    if (input->length && input->data >= conversionBuffer &&
        input->data < conversionBuffer + sizeof(conversionBuffer)) {
        return setError("Conversion input must not alias the converter buffer");
    }

    size_t convertedLength = 0;
    if (!payloadConverter(input, conversionBuffer, sizeof(conversionBuffer),
                          &convertedLength, converterUserData)) {
        return setError("Payload converter failed or output buffer is too small");
    }

    if (convertedLength > sizeof(conversionBuffer))
        return setError("Converter returned a length larger than its output buffer");

    output->data = conversionBuffer;
    output->length = convertedLength;
    lastError = "OK";
    return true;
}

bool NDEFLib::convertString(const char *input, ByteArray *output) {
    if (!input || !output) return setError("Invalid string conversion argument");
    const ByteArray view = stringToArray(input);
    return convertBytes(&view, output);
}

/* ------------------------------------------------------------------ */
/* Record storage                                                      */
/* ------------------------------------------------------------------ */

bool NDEFLib::addRecord(uint8_t tnf, const uint8_t *type, size_t typeLength,
                        const uint8_t *prefix, size_t prefixLength,
                        const ByteArray *payload) {
    if (recordCount >= NDEF_MAX_RECORDS)
        return setError("Maximum number of records reached");
    if (tnf > 0x05) return setError("Invalid TNF value");
    if (typeLength > NDEF_MAX_TYPE_SIZE)
        return setError("Record Type field exceeds configured maximum");
    if (typeLength && !type) return setError("Record Type pointer is null");

    if ((tnf == 0x01 || tnf == 0x02 || tnf == 0x03 || tnf == 0x04) &&
        typeLength == 0) {
        return setError("This TNF requires a non-empty Type field");
    }
    if (tnf == 0x05 && typeLength != 0)
        return setError("TNF Unknown requires an empty Type field");

    if (!payload) return setError("Payload argument is null");
    if (payload->length && !payload->data)
        return setError("Payload data pointer is null");

    if (prefixLength > NDEF_MAX_PAYLOAD_SIZE ||
        payload->length > NDEF_MAX_PAYLOAD_SIZE - prefixLength) {
        return setError("Payload exceeds configured maximum");
    }
    const size_t payloadTotal = prefixLength + payload->length;

    const size_t free = NDEF_MAX_ARENA_SIZE - arenaUsed;
    if (typeLength > free || payloadTotal > free - typeLength)
        return setError("Record storage is full (NDEF_MAX_ARENA_SIZE)");

    /* Everything is validated: from here on nothing can fail. */
    Record &record = records[recordCount];
    size_t cursor = arenaUsed;

    record.tnf = tnf;
    record.typeOffset = cursor;
    record.typeLength = typeLength;
    if (typeLength) memcpy(arena + cursor, type, typeLength);
    cursor += typeLength;

    record.idOffset = 0;
    record.idLength = 0;

    record.payloadOffset = cursor;
    record.payloadLength = payloadTotal;
    if (prefixLength) memcpy(arena + cursor, prefix, prefixLength);
    cursor += prefixLength;
    if (payload->length) memcpy(arena + cursor, payload->data, payload->length);
    cursor += payload->length;

    arenaUsed = cursor;
    ++recordCount;
    lastError = "OK";
    return true;
}

bool NDEFLib::isValidLanguage(const char *language, size_t *length) {
    if (!language) return false;
    const size_t n = strlen(language);
    if (n == 0 || n > 63) return false;
    *length = n;
    return true;
}

/* ------------------------------------------------------------------ */
/* Record builders (ByteArray)                                         */
/* ------------------------------------------------------------------ */

bool NDEFLib::createTextRecord(const ByteArray *payload, const char *language,
                               bool utf16) {
    if (!payload) return setError("Text payload is null");

    size_t languageLength = 0;
    if (!isValidLanguage(language, &languageLength))
        return setError("NDEF language code must contain 1..63 bytes");

    uint8_t prefix[1 + 63];
    prefix[0] = (uint8_t)(languageLength | (utf16 ? 0x80 : 0x00));
    memcpy(prefix + 1, language, languageLength);

    const uint8_t type = 'T';
    return addRecord(0x01, &type, 1, prefix, 1 + languageLength, payload);
}

bool NDEFLib::createUriRecord(const ByteArray *payload,
                              UriIdentifierCode identifier) {
    if (!payload) return setError("URI payload is null");
    if ((uint8_t)identifier > URI_URN_NFC)
        return setError("URI Identifier Code is not defined by NFC Forum");

    const uint8_t prefix = (uint8_t)identifier;
    const uint8_t type = 'U';
    return addRecord(0x01, &type, 1, &prefix, 1, payload);
}

bool NDEFLib::createMimeRecord(const ByteArray *payload, const char *mimeType) {
    if (!mimeType || !mimeType[0]) return setError("MIME type is empty");
    if (!strchr(mimeType, '/'))
        return setError("MIME type must have the form type/subtype");
    return addRecord(0x02, reinterpret_cast<const uint8_t *>(mimeType),
                     strlen(mimeType), NULL, 0, payload);
}

bool NDEFLib::createExternalRecord(const ByteArray *payload,
                                   const char *domainType) {
    if (!domainType || !domainType[0])
        return setError("External domain:type is empty");
    if (!strchr(domainType, ':'))
        return setError("External type must have the form domain:type");
    return addRecord(0x04, reinterpret_cast<const uint8_t *>(domainType),
                     strlen(domainType), NULL, 0, payload);
}

bool NDEFLib::createAbsoluteUriRecord(const ByteArray *payload,
                                      const char *uriType) {
    if (!uriType || !uriType[0]) return setError("Absolute URI Type is empty");
    return addRecord(0x03, reinterpret_cast<const uint8_t *>(uriType),
                     strlen(uriType), NULL, 0, payload);
}

bool NDEFLib::createUnknownRecord(const ByteArray *payload) {
    return addRecord(0x05, NULL, 0, NULL, 0, payload);
}

bool NDEFLib::createVCardRecord(const ByteArray *vcard) {
    return createMimeRecord(vcard, "text/vcard");
}

/* ------------------------------------------------------------------ */
/* Record builders (string, through the converter)                     */
/* ------------------------------------------------------------------ */

bool NDEFLib::createTextRecord(const char *text, const char *language,
                               bool utf16) {
    ByteArray converted;
    if (!convertString(text, &converted)) return false;
    return createTextRecord(&converted, language, utf16);
}

bool NDEFLib::createUriRecord(const char *uriSuffix,
                              UriIdentifierCode identifier) {
    ByteArray converted;
    if (!convertString(uriSuffix, &converted)) return false;
    return createUriRecord(&converted, identifier);
}

bool NDEFLib::createMimeRecord(const char *text, const char *mimeType) {
    ByteArray converted;
    if (!convertString(text, &converted)) return false;
    return createMimeRecord(&converted, mimeType);
}

bool NDEFLib::createExternalRecord(const char *text, const char *domainType) {
    ByteArray converted;
    if (!convertString(text, &converted)) return false;
    return createExternalRecord(&converted, domainType);
}

bool NDEFLib::createAbsoluteUriRecord(const char *text, const char *uriType) {
    ByteArray converted;
    if (!convertString(text, &converted)) return false;
    return createAbsoluteUriRecord(&converted, uriType);
}

bool NDEFLib::createUnknownRecord(const char *text) {
    ByteArray converted;
    if (!convertString(text, &converted)) return false;
    return createUnknownRecord(&converted);
}

bool NDEFLib::createVCardRecord(const char *vcard) {
    return createMimeRecord(vcard, "text/vcard");
}

/* ------------------------------------------------------------------ */
/* Wire encoding                                                       */
/* ------------------------------------------------------------------ */

bool NDEFLib::append(uint8_t *buffer, size_t *offset, size_t capacity,
                     const uint8_t *data, size_t length) {
    if (!buffer || !offset) return false;
    if (length && !data) return false;
    if (*offset > capacity || length > capacity - *offset) return false;

    if (length) memcpy(buffer + *offset, data, length);
    *offset += length;
    return true;
}

bool NDEFLib::encodePhysicalRecord(uint8_t tnf,
                                   const uint8_t *type, size_t typeLength,
                                   const uint8_t *id, size_t idLength,
                                   const uint8_t *prefix, size_t prefixLength,
                                   const uint8_t *payload, size_t payloadLength,
                                   bool mb, bool me, bool cf,
                                   uint8_t *destination, size_t *offset,
                                   size_t destinationCapacity) {
    if (typeLength > 255 || idLength > 255) return false;
    if (typeLength && !type) return false;
    if (idLength && !id) return false;
    if (prefixLength && !prefix) return false;
    if (payloadLength && !payload) return false;
    if (tnf > 0x06) return false;

    const size_t total = prefixLength + payloadLength;
    const bool shortRecord = total <= 255;
    const uint8_t header = (uint8_t)((mb ? 0x80 : 0x00) |
                                     (me ? 0x40 : 0x00) |
                                     (cf ? 0x20 : 0x00) |
                                     (shortRecord ? 0x10 : 0x00) |
                                     (idLength ? 0x08 : 0x00) |
                                     (tnf & 0x07));

    if (!append(destination, offset, destinationCapacity, &header, 1))
        return false;

    const uint8_t typeLengthByte = (uint8_t)typeLength;
    if (!append(destination, offset, destinationCapacity, &typeLengthByte, 1))
        return false;

    if (shortRecord) {
        const uint8_t lengthByte = (uint8_t)total;
        if (!append(destination, offset, destinationCapacity, &lengthByte, 1))
            return false;
    } else {
        const uint8_t lengthBytes[4] = {
            (uint8_t)((uint32_t)total >> 24),
            (uint8_t)((uint32_t)total >> 16),
            (uint8_t)((uint32_t)total >> 8),
            (uint8_t)total
        };
        if (!append(destination, offset, destinationCapacity, lengthBytes, 4))
            return false;
    }

    if (idLength) {
        const uint8_t idLengthByte = (uint8_t)idLength;
        if (!append(destination, offset, destinationCapacity, &idLengthByte, 1))
            return false;
    }

    return append(destination, offset, destinationCapacity, type, typeLength) &&
           append(destination, offset, destinationCapacity, id, idLength) &&
           append(destination, offset, destinationCapacity, prefix, prefixLength) &&
           append(destination, offset, destinationCapacity, payload, payloadLength);
}

/* ------------------------------------------------------------------ */
/* Smart Poster (encoded straight into the arena, no temp buffers)     */
/* ------------------------------------------------------------------ */

bool NDEFLib::spBegin(SmartPosterBuild *sp) {
    if (recordCount >= NDEF_MAX_RECORDS)
        return setError("Maximum number of records reached");

    static const uint8_t smartPosterType[2] = { 'S', 'p' };
    if (NDEF_MAX_ARENA_SIZE - arenaUsed < sizeof(smartPosterType))
        return setError("Record storage is full (NDEF_MAX_ARENA_SIZE)");

    sp->typeStart = arenaUsed;
    memcpy(arena + arenaUsed, smartPosterType, sizeof(smartPosterType));
    sp->payloadStart = arenaUsed + sizeof(smartPosterType);
    sp->cursor = sp->payloadStart;
    return true;
}

bool NDEFLib::spAppendUri(SmartPosterBuild *sp, const ByteArray *uri,
                          UriIdentifierCode identifier, bool hasTitle) {
    if (!uri) return setError("Smart Poster URI payload is null");
    if ((uint8_t)identifier > URI_URN_NFC)
        return setError("Smart Poster URI Identifier Code is invalid");
    if (uri->length && !uri->data)
        return setError("Smart Poster URI data pointer is null");

    const uint8_t prefix = (uint8_t)identifier;
    const uint8_t type = 'U';
    if (!encodePhysicalRecord(0x01, &type, 1, NULL, 0,
                              &prefix, 1, uri->data, uri->length,
                              true, !hasTitle, false,
                              arena, &sp->cursor, NDEF_MAX_ARENA_SIZE)) {
        return setError("Cannot encode Smart Poster URI subrecord (storage full?)");
    }
    return true;
}

bool NDEFLib::spAppendTitle(SmartPosterBuild *sp, const ByteArray *title,
                            const char *language) {
    if (!title) return setError("Smart Poster title is null");
    size_t languageLength = 0;
    if (!isValidLanguage(language, &languageLength))
        return setError("Smart Poster title language must contain 1..63 bytes");
    if (title->length && !title->data)
        return setError("Smart Poster title data pointer is null");

    uint8_t prefix[1 + 63];
    prefix[0] = (uint8_t)languageLength; /* UTF-8 */
    memcpy(prefix + 1, language, languageLength);

    const uint8_t type = 'T';
    if (!encodePhysicalRecord(0x01, &type, 1, NULL, 0,
                              prefix, 1 + languageLength,
                              title->data, title->length,
                              false, true, false,
                              arena, &sp->cursor, NDEF_MAX_ARENA_SIZE)) {
        return setError("Cannot encode Smart Poster Text subrecord (storage full?)");
    }
    return true;
}

bool NDEFLib::spCommit(const SmartPosterBuild *sp) {
    const size_t payloadLength = sp->cursor - sp->payloadStart;
    if (payloadLength > NDEF_MAX_PAYLOAD_SIZE)
        return setError("Smart Poster exceeds configured maximum payload");

    Record &record = records[recordCount];
    record.tnf = 0x01;
    record.typeOffset = sp->typeStart;
    record.typeLength = 2;
    record.idOffset = 0;
    record.idLength = 0;
    record.payloadOffset = sp->payloadStart;
    record.payloadLength = payloadLength;

    arenaUsed = sp->cursor;
    ++recordCount;
    lastError = "OK";
    return true;
}

bool NDEFLib::createSmartPosterRecord(const ByteArray *uriPayload,
                                     UriIdentifierCode uriIdentifier,
                                     const ByteArray *titlePayload,
                                     const char *titleLanguage) {
    SmartPosterBuild sp;
    if (!spBegin(&sp)) return false;
    if (!spAppendUri(&sp, uriPayload, uriIdentifier, titlePayload != NULL))
        return false;
    if (titlePayload && !spAppendTitle(&sp, titlePayload, titleLanguage))
        return false;
    return spCommit(&sp);
}

bool NDEFLib::createSmartPosterRecord(const char *uriSuffix,
                                     UriIdentifierCode uriIdentifier,
                                     const char *title,
                                     const char *titleLanguage) {
    SmartPosterBuild sp;
    if (!spBegin(&sp)) return false;

    /*
     * The URI is encoded into the arena before the title is converted, so
     * the second conversion may safely reuse the converter buffer.
     */
    ByteArray uriBytes;
    if (!convertString(uriSuffix, &uriBytes)) return false;
    if (!spAppendUri(&sp, &uriBytes, uriIdentifier, title != NULL)) return false;

    if (title) {
        ByteArray titleBytes;
        if (!convertString(title, &titleBytes)) return false;
        if (!spAppendTitle(&sp, &titleBytes, titleLanguage)) return false;
    }
    return spCommit(&sp);
}

/* ------------------------------------------------------------------ */
/* Record ID, options                                                  */
/* ------------------------------------------------------------------ */

bool NDEFLib::setLastRecordId(const uint8_t *id, size_t idLength) {
    if (recordCount == 0) return setError("No record exists to receive an ID");
    if (idLength > NDEF_MAX_ID_SIZE)
        return setError("Record ID exceeds configured maximum");
    if (idLength && !id) return setError("Record ID pointer is null");

    Record &record = records[recordCount - 1];

    /* Re-setting the ID reclaims the previous one if it is at the arena end. */
    size_t base = arenaUsed;
    if (record.idLength && record.idOffset + record.idLength == arenaUsed)
        base = record.idOffset;

    if (idLength > NDEF_MAX_ARENA_SIZE - base)
        return setError("Record storage is full (NDEF_MAX_ARENA_SIZE)");

    if (idLength) memmove(arena + base, id, idLength);
    record.idOffset = base;
    record.idLength = idLength;
    arenaUsed = base + idLength;
    lastError = "OK";
    return true;
}

bool NDEFLib::setLastRecordId(const char *id) {
    if (!id) return setError("Record ID is null");
    return setLastRecordId(reinterpret_cast<const uint8_t *>(id), strlen(id));
}

void NDEFLib::setChunkSize(size_t value) {
    chunkSize = value;
}

void NDEFLib::setType2CapacityByte(uint8_t capacityByte) {
    type2CapacityByte = capacityByte;
}

/* ------------------------------------------------------------------ */
/* Message building                                                    */
/* ------------------------------------------------------------------ */

bool NDEFLib::encodeLogicalRecord(const Record &record, bool firstRecord,
                                  bool lastRecord, size_t *offset) {
    if (!encodePhysicalRecord(record.tnf,
                              arena + record.typeOffset, record.typeLength,
                              arena + record.idOffset, record.idLength,
                              NULL, 0,
                              arena + record.payloadOffset, record.payloadLength,
                              firstRecord, lastRecord, false,
                              messageBuffer, offset, sizeof(messageBuffer))) {
        return setError("NDEF message buffer is full");
    }
    return true;
}

bool NDEFLib::encodeChunkedRecord(const Record &record, bool firstRecord,
                                  bool lastRecord, size_t *offset) {
    if (chunkSize == 0 || record.payloadLength <= chunkSize)
        return encodeLogicalRecord(record, firstRecord, lastRecord, offset);

    const uint8_t *payload = arena + record.payloadOffset;
    size_t position = 0;
    bool firstChunk = true;

    while (position < record.payloadLength) {
        const size_t remaining = record.payloadLength - position;
        const size_t thisChunkLength = remaining > chunkSize ? chunkSize : remaining;
        const bool finalChunk = (position + thisChunkLength == record.payloadLength);

        /* Only the first chunk carries Type and ID; the rest use TNF 0x06. */
        const uint8_t chunkTnf = firstChunk ? record.tnf : 0x06;
        const uint8_t *chunkType = firstChunk ? arena + record.typeOffset : NULL;
        const size_t chunkTypeLength = firstChunk ? record.typeLength : 0;
        const uint8_t *chunkId = firstChunk ? arena + record.idOffset : NULL;
        const size_t chunkIdLength = firstChunk ? record.idLength : 0;

        if (!encodePhysicalRecord(chunkTnf, chunkType, chunkTypeLength,
                                  chunkId, chunkIdLength,
                                  NULL, 0,
                                  payload + position, thisChunkLength,
                                  firstChunk && firstRecord,
                                  finalChunk && lastRecord,
                                  !finalChunk,
                                  messageBuffer, offset, sizeof(messageBuffer))) {
            return setError("NDEF message buffer is full while encoding chunks");
        }

        position += thisChunkLength;
        firstChunk = false;
    }

    return true;
}

bool NDEFLib::buildMessage() {
    messageLength = 0;
    rawLength = 0;

    if (recordCount == 0) return setError("Cannot build an empty NDEF message");

    for (size_t i = 0; i < recordCount; ++i) {
        if (!encodeChunkedRecord(records[i], i == 0,
                                 i == recordCount - 1, &messageLength)) {
            messageLength = 0;
            return false;
        }
    }

    lastError = "OK";
    return true;
}

bool NDEFLib::formatForTag(NDEFTagType tagType) {
    rawLength = 0;

    if (messageLength == 0)
        return setError("Call buildMessage() before formatForTag()");

    if (tagType == TAG_RAW_NDEF) {
        if (!append(rawBuffer, &rawLength, sizeof(rawBuffer),
                    messageBuffer, messageLength)) {
            return setError("Raw tag output buffer is too small");
        }
        lastError = "OK";
        return true;
    }

    if (tagType == TAG_TYPE_2) {
        /*
         * CC byte 2 expresses the Type 2 data area in 8-byte units.
         * Check the NDEF TLV (type + length + message + terminator) fits.
         * The output is deliberately NOT padded to 4-byte pages.
         */
        const size_t tlvLengthFieldSize = (messageLength < 0xFF) ? 1 : 3;
        const size_t requiredDataArea = 1 + tlvLengthFieldSize +
                                        messageLength + 1;
        const size_t availableDataArea = (size_t)type2CapacityByte * 8U;
        if (requiredDataArea > availableDataArea)
            return setError("NDEF TLV does not fit the configured Type 2 capacity");
        if (messageLength > 0xFFFF)
            return setError("Type 2 extended TLV length exceeds 65535 bytes");

        const uint8_t capabilityContainer[4] = {
            0xE1, 0x10, type2CapacityByte, 0x00
        };
        const uint8_t ndefTlvType = 0x03;
        const uint8_t terminatorTlv = 0xFE;

        bool ok = append(rawBuffer, &rawLength, sizeof(rawBuffer),
                         capabilityContainer, sizeof(capabilityContainer)) &&
                  append(rawBuffer, &rawLength, sizeof(rawBuffer),
                         &ndefTlvType, 1);

        if (ok && messageLength < 0xFF) {
            const uint8_t shortLength = (uint8_t)messageLength;
            ok = append(rawBuffer, &rawLength, sizeof(rawBuffer),
                        &shortLength, 1);
        } else if (ok) {
            const uint8_t extendedLength[3] = {
                0xFF,
                (uint8_t)(messageLength >> 8),
                (uint8_t)messageLength
            };
            ok = append(rawBuffer, &rawLength, sizeof(rawBuffer),
                        extendedLength, sizeof(extendedLength));
        }

        ok = ok &&
             append(rawBuffer, &rawLength, sizeof(rawBuffer),
                    messageBuffer, messageLength) &&
             append(rawBuffer, &rawLength, sizeof(rawBuffer),
                    &terminatorTlv, 1);

        if (!ok) {
            rawLength = 0;
            return setError("Type 2 output buffer is too small");
        }

        lastError = "OK";
        return true;
    }

    /* Types 1, 3, 4, 5 need their own containers (Type 4: NLEN file prefix,
     * Type 5: CC + TLV, Type 1: CC + TLV, Type 3: Attribute Information
     * Block with checksum). Refuse instead of emitting data no reader
     * would recognise. */
    return setError("Tag type not implemented yet (supported: TAG_TYPE_2, TAG_RAW_NDEF)");
}

const uint8_t *NDEFLib::getNDEFMessage(size_t *length) const {
    if (length) *length = messageLength;
    return messageBuffer;
}

const uint8_t *NDEFLib::getRawTagData(size_t *length) const {
    if (length) *length = rawLength;
    return rawBuffer;
}