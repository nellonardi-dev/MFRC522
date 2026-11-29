# RC522_Driver – Hardware Driver

## 1. Overview

`RC522_Driver` is the low-level hardware driver responsible for managing the MFRC522 RFID/NFC reader.

It provides the hardware abstraction required by the upper layers of the library, handling SPI communication, register access, FIFO management, hardware configuration and data transmission.

The driver is independent of higher-level RFID protocols. Protocol-specific operations are implemented by separate components that use the driver interface.

### Main features

- SPI communication with configurable SPI peripheral.
- MFRC522 register read and write operations.
- FIFO buffer management.
- Hardware and software reset.
- Internal hardware timer configuration.
- RF transmission and reception configuration.
- Antenna control and receiver gain adjustment.
- CRC calculation using the internal hardware coprocessor.
- Data transmission and reception.
- Hardware identification and digital self-test.
- Status-code-based error reporting.

## 2. Dependencies

The driver requires the following Arduino libraries:

```cpp
#include <Arduino.h>
#include <SPI.h>
```

The SPI interface is configurable through the constructor, allowing the use of different SPI peripherals supported by the target microcontroller.

## 3. Object Construction

The driver is instantiated using the following constructor:

```cpp
RC522_Driver(
    uint8_t ssPin,
    uint8_t resetPin = 255,
    SPIClass& spi = SPI
);
```

### Parameters

| Parameter | Description |
|---|---|
| `ssPin` | GPIO connected to the MFRC522 SDA/SS pin |
| `resetPin` | GPIO connected to the hardware RESET pin |
| `spi` | SPI peripheral used for communication |

The default value `255` disables the use of a dedicated hardware reset pin.

When no SPI peripheral is explicitly provided, the default Arduino `SPI` interface is used.

### Example

```cpp
#define RC522_SS_PIN  5
#define RC522_RST_PIN 26

RC522_Driver driver(
    RC522_SS_PIN,
    RC522_RST_PIN
);
```

Using an alternative SPI peripheral:

```cpp
RC522_Driver driver(
    RC522_SS_PIN,
    RC522_RST_PIN,
    SPI1
);
```

## 4. Initialization and Reset

### `begin()`

Initializes the MFRC522 hardware and SPI communication interface.

```cpp
void begin();
```

The initialization sequence performs the following operations:

1. Configures the SS pin as an output.
2. Sets SS HIGH to deselect the reader.
3. Initializes the selected SPI peripheral.
4. Executes a hardware reset when a dedicated RESET pin is configured.
5. Executes a software reset.
6. Configures the internal hardware timer.
7. Enables the RF antenna.

The function does not return a status code. Hardware identification and diagnostic checks can be performed separately using `getVersion()` and `selfTest()`.

Example:

```cpp
driver.begin();
```

### `reset()`

Resets the MFRC522.

```cpp
void reset();
```

If a hardware RESET pin has been configured, the driver performs a physical reset by:

1. Setting RESET LOW.
2. Waiting 10 ms.
3. Setting RESET HIGH.
4. Waiting 50 ms.

A software reset is always executed through the MFRC522 command register, followed by an additional 50 ms delay.

**Note:** `reset()` does not automatically reapply the timer and antenna configuration. These settings are explicitly restored by `begin()` and `selfTest()`.

## 5. Hardware Identification and Diagnostics

### `getVersion()`

Reads the MFRC522 firmware version register.

```cpp
uint8_t getVersion();
```

Returns the value stored in `VersionReg`.

Commonly supported identifiers include:

| Version | Device / Firmware |
|---|---|
| `0x88` | FM17522 |
| `0x90` | MFRC522 firmware 0.0 |
| `0x91` | MFRC522 firmware 1.0 |
| `0x92` | MFRC522 firmware 2.0 |

Example:

```cpp
uint8_t version = driver.getVersion();

Serial.print("MFRC522 Version: 0x");
Serial.println(version, HEX);
```

### `selfTest()`

Executes the digital self-test provided by the MFRC522.

```cpp
bool selfTest();
```

The procedure:

1. Performs a software reset.
2. Clears the FIFO.
3. Loads the required test data.
4. Enables the internal digital self-test.
5. Starts the internal test sequence.
6. Waits for 64 bytes of test data, with a maximum timeout of 100 ms.
7. Reads the generated test pattern.
8. Restores the device configuration.
9. Compares the result against the reference sequence associated with the detected chip version.

Supported reference sequences:

- FM17522 (`0x88`)
- MFRC522 firmware 0.0 (`0x90`)
- MFRC522 firmware 1.0 (`0x91`)
- MFRC522 firmware 2.0 (`0x92`)

Returns:

- `true`: test pattern matches the reference sequence.
- `false`: timeout, unsupported version or test pattern mismatch.

**Note:** The self-test verifies the internal digital test functionality. It does not constitute a complete validation of the RF antenna, analog receiver or external hardware connections.

The function resets the device and restores the timer and antenna configuration before returning.

Example:

```cpp
if (driver.selfTest()) {
    Serial.println("MFRC522 self-test passed");
} else {
    Serial.println("MFRC522 self-test failed");
}
```

### `printRFRegisters()`

Prints the main RF configuration registers to the Arduino Serial interface.

```cpp
void printRFRegisters();
```

The diagnostic output includes:

- `TxModeReg`
- `RxModeReg`
- `TxASKReg`
- `ModWidthReg`
- `ModeReg`

Example:

```cpp
driver.printRFRegisters();
```

The Serial interface must be initialized before calling this function.

### `peekRegister()`

Reads the value of a specified MFRC522 register.

```cpp
uint8_t peekRegister(uint8_t reg);
```

Returns the current register value.

Example:

```cpp
uint8_t version = driver.peekRegister(VersionReg);
```

This function is primarily intended for diagnostics and low-level debugging.

## 6. RF Configuration

### `configureRF()`

Configures the main RF transmission and reception registers.

```cpp
void configureRF(
    uint8_t txMode,
    uint8_t rxMode,
    uint8_t txASK,
    uint8_t modWidth,
    uint8_t modeReg
);
```

The function writes the supplied values directly to:

| Parameter | Register |
|---|---|
| `txMode` | `TxModeReg` |
| `rxMode` | `RxModeReg` |
| `txASK` | `TxASKReg` |
| `modWidth` | `ModWidthReg` |
| `modeReg` | `ModeReg` |

This function provides direct configuration of the main RF operating parameters.

**Note:** It overwrites the complete contents of the specified registers. Existing configuration bits are not preserved.

### `setBaudRate()`

Configures the transmission and reception data rates.

```cpp
void setBaudRate(BaudRate rate);
```

The `BaudRate` enumeration is declared inside the `RC522_Driver` class.

Supported values:

| Constant | Data rate |
|---|---|
| `RC522_Driver::BAUD_106KBPS` | 106 kbit/s |
| `RC522_Driver::BAUD_212KBPS` | 212 kbit/s |
| `RC522_Driver::BAUD_424KBPS` | 424 kbit/s |
| `RC522_Driver::BAUD_848KBPS` | 848 kbit/s |

The function updates the data-rate fields in both `TxModeReg` and `RxModeReg`, preserving the remaining register bits.

Example:

```cpp
driver.setBaudRate(
    RC522_Driver::BAUD_106KBPS
);
```

Values outside the supported range are ignored.

### `setModulation()`

Configures the 100% ASK modulation setting.

```cpp
void setModulation(bool ask100);
```

| Parameter | Description |
|---|---|
| `ask100 = true` | Enables 100% ASK modulation |
| `ask100 = false` | Disables 100% ASK modulation |

The function updates bit 6 of `TxASKReg`, preserving the remaining bits.

Example:

```cpp
driver.setModulation(true);
```

### `setCRCMode()`

Changes the CRC preset selection in the MFRC522 `ModeReg`.

```cpp
void setCRCMode(uint8_t preset);
```

The function updates bits [1:0] of `ModeReg`.

Accepted values range from 0 to 3. Invalid values are ignored.

The selected preset determines the initialization value used by the hardware CRC coprocessor.

Example:

```cpp
driver.setCRCMode(1);
```

## 7. Antenna and Receiver Configuration

### `setAntenna()`

Enables or disables the RF antenna driver.

```cpp
void setAntenna(bool enabled);
```

| Parameter | Description |
|---|---|
| `true` | Enables the antenna driver |
| `false` | Disables the antenna driver |

The function controls bits 0 and 1 of `TxControlReg`.

Example:

```cpp
driver.setAntenna(true);
driver.setAntenna(false);
```

### `setAntennaGain()`

Configures the receiver gain through `RFCfgReg`.

```cpp
void setAntennaGain(PCD_RxGain gain);
```

Available configurations:

| Constant | Receiver gain |
|---|---|
| `RxGain_18dB` | 18 dB |
| `RxGain_23dB` | 23 dB |
| `RxGain_18dB_2` | 18 dB |
| `RxGain_23dB_2` | 23 dB |
| `RxGain_33dB` | 33 dB |
| `RxGain_38dB` | 38 dB |
| `RxGain_43dB` | 43 dB |
| `RxGain_48dB` | 48 dB |

Convenience constants are also provided:

- `RxGain_min`
- `RxGain_avg`
- `RxGain_max`

Example:

```cpp
driver.setAntennaGain(RxGain_48dB);
```

### `getAntennaGain()`

Returns the currently configured receiver gain.

```cpp
PCD_RxGain getAntennaGain();
```

Example:

```cpp
PCD_RxGain gain = driver.getAntennaGain();
```

## 8. Communication Functions

### `calculateCRC()`

Uses the MFRC522 internal CRC coprocessor to calculate the CRC of a data buffer.

```cpp
StatusCode calculateCRC(
    const uint8_t* data,
    uint8_t length,
    uint8_t* result
);
```

#### Parameters

| Parameter | Description |
|---|---|
| `data` | Pointer to the input data buffer |
| `length` | Number of bytes to process (1–64) |
| `result` | Destination buffer for the two CRC bytes |

The destination buffer must provide space for at least two bytes.

The function loads the input data into the FIFO, starts the hardware CRC calculation and waits for completion.

The returned CRC bytes are stored in the following order:

- `result[0]`: CRC low byte.
- `result[1]`: CRC high byte.

#### Return values

- `STATUS_OK`: CRC calculation completed successfully.
- `STATUS_TIMEOUT`: Hardware calculation did not complete within 10 ms.
- `STATUS_ERROR`: Invalid input parameters.

Example:

```cpp
uint8_t data[] = {0x30, 0x04};
uint8_t crc[2];

StatusCode status = driver.calculateCRC(
    data,
    sizeof(data),
    crc
);

if (status == STATUS_OK) {
    Serial.print("CRC: ");
    Serial.print(crc[0], HEX);
    Serial.print(" ");
    Serial.println(crc[1], HEX);
}
```

### `transceiveData()`

Implements the low-level RF transmission and reception procedure.

```cpp
StatusCode transceiveData(
    const uint8_t* sendData,
    uint8_t sendLen,
    uint8_t* recvData,
    uint8_t* recvLen,
    uint8_t recvCapacity,
    uint8_t txLastBits = 0,
    uint8_t rxAlign = 0,
    uint8_t* rxLastBits = nullptr,
    uint8_t* collisionPos = nullptr,
    bool checkCRC = false
);
```

This function is the main communication primitive exposed by the hardware driver.

It handles the MFRC522 transceive command, FIFO operations, bit framing, interrupt flags, timeout detection, collision reporting and optional CRC validation.

#### Parameters

| Parameter | Description |
|---|---|
| `sendData` | Pointer to the outgoing data buffer |
| `sendLen` | Number of bytes to transmit (1–64) |
| `recvData` | Destination buffer for received data |
| `recvLen` | Pointer to the actual number of received bytes |
| `recvCapacity` | Maximum capacity of the destination buffer (0–64) |
| `txLastBits` | Number of valid bits in the last transmitted byte (0–7) |
| `rxAlign` | Bit alignment for received data (0–7) |
| `rxLastBits` | Optional pointer to the number of valid bits in the last received byte |
| `collisionPos` | Optional pointer to the detected collision position |
| `checkCRC` | Enables CRC verification of the received frame |

#### Transmission and reception procedure

The function performs the following operations:

1. Validates the input parameters.
2. Stops any previously running command.
3. Clears pending communication interrupt flags.
4. Clears the FIFO buffer.
5. Configures bit framing and alignment.
6. Loads outgoing data into the FIFO.
7. Starts the MFRC522 transceive command.
8. Waits for the transmission/reception operation to complete.
9. Checks the hardware timer and software timeout.
10. Reads the hardware error register.
11. Detects and reports RF collisions.
12. Reads received data from the FIFO.
13. Optionally validates the received CRC.
14. Returns the appropriate status code.

#### Bit framing

The `txLastBits` and `rxAlign` parameters support bit-oriented communication.

They are useful when implementing ISO/IEC 14443-A anti-collision procedures, where frames may contain incomplete bytes or require specific bit alignment.

The optional `rxLastBits` parameter reports the number of valid bits in the last received byte.

#### Collision handling

When the MFRC522 detects an RF collision, the function:

- Reads `CollReg`.
- Extracts the collision position when available.
- Stores the position through `collisionPos`, if provided.
- Returns `STATUS_COLLISION`.

The reported collision position ranges from 1 to 32. A zero value in the relevant register field represents position 32.

#### CRC verification

When `checkCRC` is enabled, the function:

1. Checks that at least two bytes have been received.
2. Calculates the CRC of the received payload, excluding the last two bytes.
3. Compares the calculated CRC against the two received CRC bytes.
4. Returns `STATUS_ERROR` if the CRC does not match.

The received data buffer retains the complete received frame, including the CRC bytes.

#### Timeouts

The operation uses:

- The MFRC522 internal hardware timer, configured for approximately 25 ms.
- A software timeout of 30 ms.

The function returns `STATUS_TIMEOUT` when the operation does not complete within the applicable timeout.

#### Return values

| Status | Description |
|---|---|
| `STATUS_OK` | Transmission/reception completed successfully |
| `STATUS_TIMEOUT` | Hardware or software timeout |
| `STATUS_ERROR` | Invalid parameters, hardware communication error or CRC mismatch |
| `STATUS_COLLISION` | RF collision detected |
| `STATUS_NO_ROOM` | Destination buffer capacity is insufficient |

The function initializes `*recvLen` to zero and initializes the optional output parameters to zero before starting the communication procedure.

**Important:** `sendData`, `recvData` and `recvLen` must not be null. The transmit length must be between 1 and 64 bytes. The destination capacity must not exceed 64 bytes.

Example:

```cpp
uint8_t command[] = {0x26};
uint8_t response[16];
uint8_t responseLength = 0;

StatusCode status = driver.transceiveData(
    command,
    sizeof(command),
    response,
    &responseLength,
    sizeof(response)
);

if (status == STATUS_OK) {
    Serial.print("Received bytes: ");
    Serial.println(responseLength);
}
```

## 9. Status Codes

The driver uses the `StatusCode` enumeration to report the outcome of communication and FIFO operations.

```cpp
enum StatusCode : uint8_t {
    STATUS_OK      = 0x01,
    STATUS_TIMEOUT = 0x02,
    STATUS_ERROR   = 0x03,
    STATUS_COLLISION,
    STATUS_NO_ROOM
};
```

| Status | Value | Description |
|---|---|---|
| `STATUS_OK` | `0x01` | Operation completed successfully |
| `STATUS_TIMEOUT` | `0x02` | Operation timed out |
| `STATUS_ERROR` | `0x03` | Invalid parameters, hardware error or CRC mismatch |
| `STATUS_COLLISION` | `0x04` | RF collision detected |
| `STATUS_NO_ROOM` | `0x05` | Insufficient destination buffer capacity |

Applications should always check the returned status before processing received data.

Note that not all driver functions return a `StatusCode`. For example, `begin()` and `reset()` return `void`, while `selfTest()` returns `bool`.

## 10. Example: Driver Initialization and Diagnostics

```cpp
#include <Arduino.h>
#include <RC522_Driver.h>

#define SS_PIN  5
#define RST_PIN 26

RC522_Driver driver(SS_PIN, RST_PIN);

void setup() {
    Serial.begin(115200);

    driver.begin();

    uint8_t version = driver.getVersion();

    Serial.print("MFRC522 Version: 0x");
    Serial.println(version, HEX);

    if (driver.selfTest()) {
        Serial.println("Self-test successful");
    } else {
        Serial.println("Self-test failed");
    }

    driver.printRFRegisters();
}

void loop() {
}
```

This example demonstrates hardware initialization, firmware identification, digital self-test and RF register diagnostics.

## 11. Implementation Notes

- The driver communicates with the MFRC522 through SPI.
- SPI transactions use a clock frequency of 4 MHz, MSB-first bit order and SPI mode 0.
- The SPI peripheral is supplied through a `SPIClass` reference.
- The SS pin is controlled directly by the driver.
- The internal FIFO has a maximum capacity of 64 bytes.
- The hardware timer is configured with a reload value of 1000 and a timer period of approximately 25 µs, resulting in a nominal timeout of 25 ms.
- `transceiveData()` uses an additional software timeout of 30 ms.
- `calculateCRC()` uses a software timeout of 10 ms.
- `selfTest()` uses a software timeout of 100 ms.
- The driver does not implement ISO/IEC 14443-A protocol procedures directly. These are handled by the dedicated protocol layer.
- Register-level access and FIFO helper functions are private implementation details and should normally be accessed through the public driver API.

## 12. References

For further technical information, refer to the official hardware documentation:

- [NXP MFRC522 – Standard performance MIFARE and NTAG frontend](https://www.nxp.com/docs/en/data-sheet/MFRC522.pdf)

For the complete library architecture and higher-level functionality, refer to the main project documentation.