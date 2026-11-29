
#include "RC522_Driver.h"
#include "RC522_ISO14443A.h"
#include "RC522_NTAG21X.h"
#include "NDEFlib.h"

#include <string.h>

// ============================================================
// HARDWARE CONFIGURATION
// ============================================================

#define SS_PIN  5
#define RST_PIN 26

RC522_Driver mfrc522_driver(SS_PIN, RST_PIN);
RC522_ISO14443A iso14443a(mfrc522_driver);
RC522_NTAG21x ntag21x(iso14443a);

// ============================================================
// NDEF CONFIGURATION
// ============================================================

NDEFLib ndef;

const char* TEXT_MESSAGE  = "HELLO WORLD!";
const char* TEXT_LANGUAGE = "en";

// ============================================================
// NTAG WRITE CONFIGURATION
// ============================================================

constexpr uint8_t START_PAGE = 0x04;
constexpr uint8_t PAGE_OFFSET = 0;

// NDEFLib raw buffer includes the 4-byte Capability Container.
// The buffer size is defined by NDEFLib itself.

// ============================================================
// DEBUG
// ============================================================

void printHex(const uint8_t* data, size_t length) {
    for (size_t i = 0; i < length; i++) {
        if (data[i] < 0x10) {
            Serial.print('0');
        }

        Serial.print(data[i], HEX);
        Serial.print(' ');
    }

    Serial.println();
}

// ============================================================
// TYPE 2 CAPACITY
// ============================================================

// Type 2 CC capacity values, expressed in units of 8 bytes.
// These describe the NDEF data area, not the physical userBytes
// reported by the NTAG driver.

bool getType2CapacityByte(
    NTAG21x_Model model,
    uint8_t& capacity
) {
    switch (model) {
        case NTAG213:
            capacity = 0x12;
            return true;

        case NTAG215:
            capacity = 0x3E;
            return true;

        case NTAG216:
            capacity = 0x6D;
            return true;

        default:
            return false;
    }
}

// ============================================================
// BUILD NDEF MESSAGE
// ============================================================

bool buildNDEF(size_t& rawLength) {
    Serial.println();
    Serial.println(F("=== BUILD NDEF MESSAGE ==="));

    ndef.reset();

    if (!ndef.createTextRecord(TEXT_MESSAGE, TEXT_LANGUAGE)) {
        Serial.println(F("[ERROR] Text record creation failed"));
        return false;
    }

    if (!ndef.buildMessage()) {
        Serial.println(F("[ERROR] NDEF message build failed"));
        return false;
    }

    // The capacity is set after the tag model is detected.
    // formatForTag() will be called later.

    Serial.print(F("[NDEF] Text: "));
    Serial.println(TEXT_MESSAGE);

    Serial.print(F("[NDEF] Language: "));
    Serial.println(TEXT_LANGUAGE);

    return true;
}

// ============================================================
// FORMAT NDEF FOR THE DETECTED TAG
// ============================================================

bool formatNDEFForTag(
    NTAG21x_Model model,
    size_t& rawLength
) {
    uint8_t capacityByte = 0;

    if (!getType2CapacityByte(model, capacityByte)) {
        Serial.println(F("[ERROR] Unsupported NTAG model"));
        return false;
    }

    ndef.setType2CapacityByte(capacityByte);

    if (!ndef.formatForTag(TAG_TYPE_2)) {
        Serial.println(F("[ERROR] Type 2 formatting failed"));
        return false;
    }

    const uint8_t* rawData = ndef.getRawTagData(&rawLength);

    if (!rawData || rawLength < 4) {
        Serial.println(F("[ERROR] Invalid raw NDEF data"));
        return false;
    }

    Serial.print(F("[NDEF] Raw Type 2 size: "));
    Serial.print(rawLength);
    Serial.println(F(" bytes"));

    Serial.println(F("[NDEF] CC + TLV data:"));
    printHex(rawData, rawLength);

    return true;
}

// ============================================================
// RAW MEMORY WRITE + VERIFY
// ============================================================

bool writeNDEFToTag(size_t rawLength) {
    const NTAG21x_Info& info = ntag21x.getInfo();

    Serial.println();
    Serial.println(F("=== NDEF MEMORY WRITE ==="));

    if (PAGE_OFFSET > 3 || START_PAGE < 0x04) {
        Serial.println(F("[ERROR] Invalid start page or offset"));
        return false;
    }

    // NDEFLib output:
    //
    // rawData[0..3] = Capability Container (page 3)
    // rawData[4..]  = Type 2 TLV and NDEF message (page 4 onward)
    //
    // writeBytes() uses an offset relative to the beginning
    // of the user memory, so the CC must not be written.

    const uint16_t writeOffset =
        ((uint16_t)START_PAGE - 0x04) * 4 + PAGE_OFFSET;

    const uint8_t* rawData = ndef.getRawTagData(&rawLength);

    if (!rawData || rawLength < 4) {
        Serial.println(F("[ERROR] Invalid NDEF buffer"));
        return false;
    }

    const uint8_t* userData = rawData + 4;
    const size_t userDataLength = rawLength - 4;

    Serial.print(F("Detected user memory: "));
    Serial.print(info.userBytes);
    Serial.println(F(" bytes"));

    Serial.print(F("Write offset: "));
    Serial.println(writeOffset);

    Serial.print(F("Data length: "));
    Serial.println(userDataLength);

    if (writeOffset >= info.userBytes ||
        userDataLength > info.userBytes - writeOffset) {
        Serial.println(F("[ERROR] NDEF exceeds user memory"));
        return false;
    }

    Serial.println(F("[NDEF] Data to write:"));
    printHex(userData, userDataLength);

    NTAG21x_Status status = ntag21x.writeBytes(
        writeOffset,
        userData,
        userDataLength,
        true
    );

    if (status != NTAG21X_OK) {
        Serial.print(F("[WRITE ERROR] "));
        Serial.println(ntag21xStatusText(status));
        return false;
    }

    Serial.println(F("[OK] Writing completed"));

    uint8_t readBuffer[NDEF_MAX_RAW_SIZE] = { 0 };

    status = ntag21x.readBytes(
        writeOffset,
        readBuffer,
        userDataLength
    );

    if (status != NTAG21X_OK) {
        Serial.print(F("[READ ERROR] "));
        Serial.println(ntag21xStatusText(status));
        return false;
    }

    Serial.println(F("[NDEF] Read-back data:"));
    printHex(readBuffer, userDataLength);

    if (memcmp(readBuffer, userData, userDataLength) != 0) {
        Serial.println(F("[VERIFY ERROR] Data mismatch"));
        return false;
    }

    Serial.println(F("[SUCCESS] NDEF verification passed"));
    return true;
}

// ============================================================
// WAIT FOR CARD REMOVAL
// ============================================================

void waitForCardRemoval() {
    Serial.print(F("[WAIT] Remove the tag from the reader..."));

    uint8_t consecutiveMisses = 0;
    constexpr uint8_t REQUIRED_MISSES = 3;

    while (consecutiveMisses < REQUIRED_MISSES) {
        ISO14443A_Status status = iso14443a.wakeup();

        if (status == ISO14443A_TIMEOUT ||
            status == ISO14443A_NO_CARD) {
            consecutiveMisses++;
            delay(300);
            continue;
        }

        if (status != ISO14443A_OK) {
            delay(300);
            continue;
        }

        status = iso14443a.selectCard();

        if (status != ISO14443A_OK) {
            delay(300);
            continue;
        }

        consecutiveMisses = 0;
        iso14443a.halt();
        delay(300);
    }

    Serial.println(F(" done."));
    delay(500);
}

// ============================================================
// SETUP
// ============================================================

void setup() {
    Serial.begin(115200);

    while (!Serial) {
        ;
    }

    Serial.println();
    Serial.println(F("=============================="));
    Serial.println(F("       NDEF Type 2 Write"));
    Serial.println(F("=============================="));

    SPI.begin();

    if (!iso14443a.begin()) {
        Serial.println(F("[ERROR] MFRC522 initialization failed"));

        while (true) {
            delay(100);
        }
    }

    Serial.println(F("[OK] MFRC522 initialized"));
    Serial.println(F("Place an NTAG21x tag on the reader"));
}

// ============================================================
// LOOP
// ============================================================

void loop() {
    if (iso14443a.readCardSerial() != ISO14443A_OK) {
        delay(100);
        return;
    }

    Serial.println();
    Serial.println(F("[EVENT] Card detected"));

    const ISO14443A_UID& uid = iso14443a.getUID();

    Serial.print(F("UID: "));

    for (uint8_t i = 0; i < uid.size; i++) {
        if (uid.bytes[i] < 0x10) {
            Serial.print('0');
        }

        Serial.print(uid.bytes[i], HEX);
        Serial.print(' ');
    }

    Serial.println();

    NTAG21x_Status status = ntag21x.begin();

    if (status != NTAG21X_OK) {
        Serial.print(F("[ERROR] "));
        Serial.println(ntag21xStatusText(status));

        iso14443a.halt();
        waitForCardRemoval();
        return;
    }

    const NTAG21x_Info& info = ntag21x.getInfo();

    Serial.print(F("Detected model: "));

    switch (info.model) {
        case NTAG213:
            Serial.println(F("NTAG213"));
            break;

        case NTAG215:
            Serial.println(F("NTAG215"));
            break;

        case NTAG216:
            Serial.println(F("NTAG216"));
            break;

        default:
            Serial.println(F("Unknown"));

            iso14443a.halt();
            waitForCardRemoval();
            return;
    }

    size_t rawLength = 0;

    if (buildNDEF(rawLength) &&
        formatNDEFForTag(info.model, rawLength)) {
        writeNDEFToTag(rawLength);
    }

    iso14443a.halt();
    waitForCardRemoval();
}
