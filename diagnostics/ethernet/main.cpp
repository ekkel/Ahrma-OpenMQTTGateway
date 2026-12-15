#include <Arduino.h>

#define MDC_PIN  23
#define MDIO_PIN 18

void mdioWriteBit(bool bit) {
    digitalWrite(MDC_PIN, LOW);
    digitalWrite(MDIO_PIN, bit ? HIGH : LOW);
    delayMicroseconds(5);
    digitalWrite(MDC_PIN, HIGH);
    delayMicroseconds(5);
}

int mdioReadBit() {
    digitalWrite(MDC_PIN, LOW);
    delayMicroseconds(5);
    digitalWrite(MDC_PIN, HIGH);
    delayMicroseconds(5);
    return digitalRead(MDIO_PIN);
}

void mdioWriteBits(uint32_t value, int bits) {
    for (int i = bits - 1; i >= 0; i--) {
        mdioWriteBit((value >> i) & 1);
    }
}

uint16_t mdioRead(uint8_t phy, uint8_t reg) {
    pinMode(MDIO_PIN, OUTPUT_OPEN_DRAIN);

    // Preamble
    for (int i = 0; i < 32; i++) {
        mdioWriteBit(1);
    }

    // Start and read opcode
    mdioWriteBits(0b01, 2);
    mdioWriteBits(0b10, 2);

    // PHY and register address
    mdioWriteBits(phy, 5);
    mdioWriteBits(reg, 5);

    // Release MDIO for PHY response
    digitalWrite(MDIO_PIN, HIGH);
    pinMode(MDIO_PIN, INPUT_PULLUP);

    mdioReadBit();
    int ack = mdioReadBit();

    uint16_t value = 0;

    for (int i = 0; i < 16; i++) {
        value = (value << 1) | mdioReadBit();
    }

    digitalWrite(MDC_PIN, LOW);

    if (ack != 0) {
        return 0xFFFF;
    }

    return value;
}

void scanPHY() {
    int detected = 0;

    Serial.println();
    Serial.println("Scanning PHY addresses 0-31...");
    Serial.println();

    for (int addr = 0; addr < 32; addr++) {
        uint16_t id1 = mdioRead(addr, 2);
        uint16_t id2 = mdioRead(addr, 3);

        if ((id1 == 0xFFFF && id2 == 0xFFFF) ||
            (id1 == 0x0000 && id2 == 0x0000)) {
            continue;
        }

        detected++;

        Serial.printf("PHY detected at address %d\n", addr);
        Serial.printf("  PHY ID1: 0x%04X\n", id1);
        Serial.printf("  PHY ID2: 0x%04X\n", id2);

        if (id1 == 0x0007 &&
            (id2 & 0xFFF0) == 0xC0F0) {
            Serial.println("  LAN8720A family detected!");
        }

        uint16_t bmcr = mdioRead(addr, 0);
        mdioRead(addr, 1);
        uint16_t bmsr = mdioRead(addr, 1);

        Serial.printf("  BMCR: 0x%04X\n", bmcr);
        Serial.printf("  BMSR: 0x%04X\n", bmsr);

        if (bmsr != 0xFFFF) {
            Serial.printf("  Link: %s\n",
                (bmsr & 0x0004) ? "UP" : "DOWN");
        }
    }

    Serial.println();
    Serial.printf("Detected PHY addresses: %d\n", detected);
    Serial.println("Scan complete.");
}

void setup() {
    Serial.begin(115200);
    delay(2000);

    Serial.println();
    Serial.println("====================================");
    Serial.println("AHRMA ETHERNET DIAGNOSTICS V0.1");
    Serial.println("====================================");

    Serial.printf("Chip: %s\n", ESP.getChipModel());
    Serial.printf("Flash: %u MB\n",
        ESP.getFlashChipSize() / 1048576);

    Serial.printf("MDC GPIO: %d\n", MDC_PIN);
    Serial.printf("MDIO GPIO: %d\n", MDIO_PIN);

    pinMode(MDC_PIN, OUTPUT_OPEN_DRAIN);
    digitalWrite(MDC_PIN, LOW);

    pinMode(MDIO_PIN, INPUT_PULLUP);

    scanPHY();
}

void loop() {
    delay(10000);
    scanPHY();
}
