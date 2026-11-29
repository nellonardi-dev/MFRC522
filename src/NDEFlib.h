#ifndef NDEFLIB_H
#define NDEFLIB_H

#include <stddef.h>
#include <stdint.h>

/*
 * NDEFlib
 * Static-memory NDEF message builder. No heap, no Arduino dependency
 * (builds on a PC too, so it can be unit-tested against known vectors).
 *
 * Application payloads are opaque byte arrays. Record builders add only the
 * metadata required by the selected NDEF record type.
 *
 * Supported tag formats in formatForTag():
 *   TAG_RAW_NDEF  - bare NDEF message                (implemented)
 *   TAG_TYPE_2    - CC + NDEF TLV + terminator       (implemented)
 *   TAG_TYPE_1/3/4/5                                 (NOT implemented yet:
 *                  formatForTag() returns false with an explicit error)
 */

#ifndef NDEF_MAX_PAYLOAD_SIZE      /* max payload bytes of a single record   */
#define NDEF_MAX_PAYLOAD_SIZE 512
#endif

#ifndef NDEF_MAX_CONVERTED_SIZE    /* output buffer of the payload converter */
#define NDEF_MAX_CONVERTED_SIZE 512
#endif

#ifndef NDEF_MAX_MESSAGE_SIZE      /* encoded NDEF message                   */
#define NDEF_MAX_MESSAGE_SIZE 2048
#endif

#ifndef NDEF_MAX_RAW_SIZE          /* message + tag container overhead       */
#define NDEF_MAX_RAW_SIZE (NDEF_MAX_MESSAGE_SIZE + 16)
#endif

#ifndef NDEF_MAX_RECORDS
#define NDEF_MAX_RECORDS 8
#endif

#ifndef NDEF_MAX_TYPE_SIZE
#define NDEF_MAX_TYPE_SIZE 127
#endif

#ifndef NDEF_MAX_ID_SIZE
#define NDEF_MAX_ID_SIZE 32
#endif

/*
 * Shared storage for type + id + payload of ALL records (instead of fixed
 * per-record buffers). Total bytes stored by the records must fit here.
 */
#ifndef NDEF_MAX_ARENA_SIZE
#define NDEF_MAX_ARENA_SIZE 2048
#endif

enum NDEFTagType : uint8_t {
    TAG_TYPE_1,
    TAG_TYPE_2,
    TAG_TYPE_3,
    TAG_TYPE_4,
    TAG_TYPE_5,
    TAG_RAW_NDEF
};

/* NFC Forum URI RTD, URI Identifier Codes (Table A-3). */
enum UriIdentifierCode : uint8_t {
    URI_NONE          = 0x00,
    URI_HTTP_WWW      = 0x01,  /* http://www.                   */
    URI_HTTPS_WWW     = 0x02,  /* https://www.                  */
    URI_HTTP          = 0x03,  /* http://                       */
    URI_HTTPS         = 0x04,  /* https://                      */
    URI_TEL           = 0x05,  /* tel:                          */
    URI_MAILTO        = 0x06,  /* mailto:                       */
    URI_FTP_ANONYMOUS = 0x07,  /* ftp://anonymous:anonymous@    */
    URI_FTP_FTP       = 0x08,  /* ftp://ftp.                    */
    URI_FTPS          = 0x09,  /* ftps://                       */
    URI_SFTP          = 0x0A,  /* sftp://                       */
    URI_SMB           = 0x0B,  /* smb://                        */
    URI_NFS           = 0x0C,  /* nfs://                        */
    URI_FTP           = 0x0D,  /* ftp://                        */
    URI_DAV           = 0x0E,  /* dav://                        */
    URI_NEWS          = 0x0F,  /* news:                         */
    URI_TELNET        = 0x10,  /* telnet://                     */
    URI_IMAP          = 0x11,  /* imap:                         */
    URI_RTSP          = 0x12,  /* rtsp://                       */
    URI_URN           = 0x13,  /* urn:                          */
    URI_POP           = 0x14,  /* pop:                          */
    URI_SIP           = 0x15,  /* sip:                          */
    URI_SIPS          = 0x16,  /* sips:                         */
    URI_TFTP          = 0x17,  /* tftp:                         */
    URI_BTSPP         = 0x18,  /* btspp://                      */
    URI_BTL2CAP       = 0x19,  /* btl2cap://                    */
    URI_BTGOEP        = 0x1A,  /* btgoep://                     */
    URI_TCPOBEX       = 0x1B,  /* tcpobex://                    */
    URI_IRDAOBEX      = 0x1C,  /* irdaobex://                   */
    URI_FILE          = 0x1D,  /* file://                       */
    URI_URN_EPC_ID    = 0x1E,  /* urn:epc:id:                   */
    URI_URN_EPC_TAG   = 0x1F,  /* urn:epc:tag:                  */
    URI_URN_EPC_PAT   = 0x20,  /* urn:epc:pat:                  */
    URI_URN_EPC_RAW   = 0x21,  /* urn:epc:raw:                  */
    URI_URN_EPC       = 0x22,  /* urn:epc:                      */
    URI_URN_NFC       = 0x23   /* urn:nfc:                      */
};

/* Non-owning byte view. Record creation copies its contents immediately. */
struct ByteArray {
    const uint8_t *data;
    size_t length;
};

/*
 * Converter contract:
 * - input is a byte view (may contain 0x00; NOT necessarily NUL-terminated).
 *   String APIs pass the string bytes without the terminating NUL.
 * - output is supplied by NDEFLib and has outputCapacity bytes.
 * - write the number of bytes produced to outputLength.
 * - return false on failure; never write beyond outputCapacity.
 * - userData is an optional caller-owned context pointer.
 */
typedef bool (*PayloadConverter)(
    const ByteArray *input,
    uint8_t *output,
    size_t outputCapacity,
    size_t *outputLength,
    void *userData
);

class NDEFLib {
public:
    NDEFLib();

    /*
     * Discards records and built output. Settings (converter, chunk size,
     * Type 2 capacity byte) are preserved on purpose.
     */
    void reset();

    /* Replaceable converter. NULL restores the default (plain byte copy). */
    void setPayloadConverter(PayloadConverter converter, void *userData = NULL);

    /*
     * Run the configured converter. The result is a view into an internal
     * buffer that is OVERWRITTEN by the next conversion: use or copy it
     * before converting again. The input must not point into that buffer.
     */
    bool convertBytes(const ByteArray *input, ByteArray *output);
    bool convertString(const char *input, ByteArray *output);

    /* Zero-copy view of a C string (without the NUL). Does not own it. */
    static ByteArray stringToArray(const char *input);

    /* True if formatForTag() can produce this tag format. */
    static bool isTagTypeSupported(NDEFTagType tagType);

    /*
     * ByteArray APIs: payload bytes are copied into the library as-is
     * (use these for binary data; the converter is NOT applied).
     */
    bool createTextRecord(const ByteArray *payload, const char *language = "en",
                          bool utf16 = false);
    bool createUriRecord(const ByteArray *payload, UriIdentifierCode identifier);
    bool createMimeRecord(const ByteArray *payload, const char *mimeType);
    bool createExternalRecord(const ByteArray *payload, const char *domainType);
    bool createAbsoluteUriRecord(const ByteArray *payload, const char *uriType);
    bool createUnknownRecord(const ByteArray *payload);

    /*
     * String APIs: the string passes through the configured converter first
     * (meant for text-like content; for binary use the ByteArray overloads).
     */
    bool createTextRecord(const char *text, const char *language = "en",
                          bool utf16 = false);
    bool createUriRecord(const char *uriSuffix, UriIdentifierCode identifier);
    bool createMimeRecord(const char *text, const char *mimeType);
    bool createExternalRecord(const char *text, const char *domainType);
    bool createAbsoluteUriRecord(const char *text, const char *uriType);
    bool createUnknownRecord(const char *text);

    /* Smart Poster: nested NDEF message containing URI and optional Text RTD. */
    bool createSmartPosterRecord(const ByteArray *uriPayload,
                                 UriIdentifierCode uriIdentifier,
                                 const ByteArray *titlePayload = NULL,
                                 const char *titleLanguage = "en");
    bool createSmartPosterRecord(const char *uriSuffix,
                                 UriIdentifierCode uriIdentifier,
                                 const char *title = NULL,
                                 const char *titleLanguage = "en");

    bool createVCardRecord(const ByteArray *vcard);
    bool createVCardRecord(const char *vcard);

    /* Assign an optional NDEF record ID to the most recently created record. */
    bool setLastRecordId(const uint8_t *id, size_t idLength);
    bool setLastRecordId(const char *id);

    /* 0 disables chunking; otherwise it is the maximum payload bytes per chunk. */
    void setChunkSize(size_t chunkSize);

    /*
     * Type 2 Capability Container data-area size byte (data area = value * 8).
     * Default 0x12 is the common NTAG213 value; set it for the actual tag.
     */
    void setType2CapacityByte(uint8_t capacityByte);

    bool buildMessage();
    bool formatForTag(NDEFTagType tagType);

    const uint8_t *getNDEFMessage(size_t *length = NULL) const;

    /*
     * Raw tag data, NOT padded to the tag's page size.
     * TAG_TYPE_2: starts with the Capability Container (page 3 on NTAG/
     * Ultralight, user data begins at page 4) and ends with the 0xFE
     * terminator TLV. The writer is responsible for completing the last
     * 4-byte page.
     */
    const uint8_t *getRawTagData(size_t *length = NULL) const;
    const char *getLastError() const;

private:
    struct Record {
        uint8_t tnf;
        size_t typeOffset;
        size_t typeLength;
        size_t idOffset;
        size_t idLength;
        size_t payloadOffset;
        size_t payloadLength;
    };

    /* In-progress Smart Poster; nothing is committed until spCommit(). */
    struct SmartPosterBuild {
        size_t typeStart;
        size_t payloadStart;
        size_t cursor;
    };

    Record records[NDEF_MAX_RECORDS];
    size_t recordCount;

    uint8_t arena[NDEF_MAX_ARENA_SIZE];
    size_t arenaUsed;

    uint8_t messageBuffer[NDEF_MAX_MESSAGE_SIZE];
    size_t messageLength;

    uint8_t rawBuffer[NDEF_MAX_RAW_SIZE];
    size_t rawLength;

    uint8_t conversionBuffer[NDEF_MAX_CONVERTED_SIZE];
    size_t chunkSize;
    uint8_t type2CapacityByte;

    PayloadConverter payloadConverter;
    void *converterUserData;
    const char *lastError;

    static bool defaultConverter(const ByteArray *input, uint8_t *output,
                                 size_t outputCapacity, size_t *outputLength,
                                 void *userData);

    bool setError(const char *message);

    /* Stores type + (prefix || payload) in the arena. All-or-nothing. */
    bool addRecord(uint8_t tnf, const uint8_t *type, size_t typeLength,
                   const uint8_t *prefix, size_t prefixLength,
                   const ByteArray *payload);

    static bool isValidLanguage(const char *language, size_t *length);

    bool spBegin(SmartPosterBuild *sp);
    bool spAppendUri(SmartPosterBuild *sp, const ByteArray *uri,
                     UriIdentifierCode identifier, bool hasTitle);
    bool spAppendTitle(SmartPosterBuild *sp, const ByteArray *title,
                       const char *language);
    bool spCommit(const SmartPosterBuild *sp);

    static bool append(uint8_t *buffer, size_t *offset, size_t capacity,
                       const uint8_t *data, size_t length);

    /* Payload on the wire is prefix || payload (either may be empty). */
    static bool encodePhysicalRecord(uint8_t tnf,
                                     const uint8_t *type, size_t typeLength,
                                     const uint8_t *id, size_t idLength,
                                     const uint8_t *prefix, size_t prefixLength,
                                     const uint8_t *payload, size_t payloadLength,
                                     bool mb, bool me, bool cf,
                                     uint8_t *destination, size_t *offset,
                                     size_t destinationCapacity);
    bool encodeLogicalRecord(const Record &record, bool firstRecord,
                             bool lastRecord, size_t *offset);
    bool encodeChunkedRecord(const Record &record, bool firstRecord,
                             bool lastRecord, size_t *offset);
};

#endif