#include <Arduino.h>
#include <WiFi.h>
#include <ETH.h>

int mdcPin = 23;
int mdioPin = 18;

bool ethStarted = false;
bool ethAttempted = false;
bool ethConnected = false;

void mdioWriteBit(bool bit) {
    digitalWrite(mdcPin, LOW);
    digitalWrite(mdioPin, bit ? HIGH : LOW);
    delayMicroseconds(10);
    digitalWrite(mdcPin, HIGH);
    delayMicroseconds(10);
}

int mdioReadBit() {
    digitalWrite(mdcPin, LOW);
    delayMicroseconds(10);
    digitalWrite(mdcPin, HIGH);
    delayMicroseconds(10);
    return digitalRead(mdioPin);
}

void mdioWriteBits(uint32_t value, int bits) {
    for (int i = bits - 1; i >= 0; i--) {
        mdioWriteBit((value >> i) & 1);
    }
}

uint16_t mdioRead(uint8_t phy, uint8_t reg,
                  bool &ack) {

    pinMode(mdioPin, OUTPUT_OPEN_DRAIN);

    for (int i = 0; i < 32; i++) {
        mdioWriteBit(1);
    }

    mdioWriteBits(0b01, 2);
    mdioWriteBits(0b10, 2);
    mdioWriteBits(phy, 5);
    mdioWriteBits(reg, 5);

    digitalWrite(mdioPin, HIGH);
    pinMode(mdioPin, INPUT_PULLUP);

    mdioReadBit();
    ack = (mdioReadBit() == 0);

    uint16_t value = 0;

    for (int i = 0; i < 16; i++) {
        value = (value << 1) | mdioReadBit();
    }

    digitalWrite(mdcPin, LOW);
    return value;
}

void scanPHY() {

    if (ethAttempted) {
        Serial.println("Restart before manual PHY scan.");
        return;
    }

    Serial.printf("\nMDC=%d MDIO=%d\n",
                  mdcPin, mdioPin);

    pinMode(mdcPin, INPUT_PULLUP);
    pinMode(mdioPin, INPUT_PULLUP);

    delay(10);

    Serial.printf("MDC idle: %d\n",
                  digitalRead(mdcPin));

    Serial.printf("MDIO idle: %d\n",
                  digitalRead(mdioPin));

    pinMode(mdcPin, OUTPUT_OPEN_DRAIN);
    digitalWrite(mdcPin, HIGH);
    gpio_pullup_en((gpio_num_t)mdcPin);

    int detected = 0;

    for (int addr = 0; addr < 32; addr++) {

        bool ack1, ack2;

        uint16_t id1 = mdioRead(addr, 2, ack1);
        uint16_t id2 = mdioRead(addr, 3, ack2);

        Serial.printf(
            "PHY %02d: ACK=%d/%d ID=%04X:%04X",
            addr, ack1, ack2, id1, id2
        );

        if (ack1 && ack2 &&
            !(id1 == 0 && id2 == 0) &&
            !(id1 == 0xFFFF && id2 == 0xFFFF)) {

            detected++;
            Serial.print(" DETECTED");

            if (id1 == 0x0007 &&
                (id2 & 0xFFF0) == 0xC0F0) {
                Serial.print(" LAN8720A");
            }
        }

        Serial.println();
    }

    pinMode(mdcPin, INPUT);
    pinMode(mdioPin, INPUT);

    Serial.printf("\nDetected PHYs: %d\n",
                  detected);
}

void networkEvent(WiFiEvent_t event) {

    switch (event) {

        case ARDUINO_EVENT_ETH_START:
            Serial.println("ETH START");
            ETH.setHostname("ahrma-diagnostic");
            break;

        case ARDUINO_EVENT_ETH_CONNECTED:
            Serial.println("ETH LINK UP");
            break;

        case ARDUINO_EVENT_ETH_GOT_IP:
            ethConnected = true;
            Serial.print("ETH IP: ");
            Serial.println(ETH.localIP());
            break;

        case ARDUINO_EVENT_ETH_DISCONNECTED:
            ethConnected = false;
            Serial.println("ETH LINK DOWN");
            break;

        case ARDUINO_EVENT_ETH_STOP:
            ethConnected = false;
            Serial.println("ETH STOP");
            break;

        default:
            break;
    }
}

void testEthernet(int phyAddress) {

    if (ethAttempted) {
        Serial.println("Restart before next ETH test.");
        return;
    }

    ethAttempted = true;

    Serial.println("\nStarting Ethernet driver");
    Serial.printf("PHY address: %d\n", phyAddress);
    Serial.printf("MDC: %d\n", mdcPin);
    Serial.printf("MDIO: %d\n", mdioPin);
    Serial.println("Clock: GPIO0 INPUT");
    Serial.println("Power GPIO: disabled");

    ethStarted = ETH.begin(
        phyAddress,
        -1,
        mdcPin,
        mdioPin,
        ETH_PHY_LAN8720,
        ETH_CLOCK_GPIO0_IN
    );

    Serial.printf("ETH.begin(): %s\n",
                  ethStarted ? "SUCCESS" : "FAILED");

    if (!ethStarted) {
        return;
    }

    bool configured = ETH.config(
        IPAddress(192,168,77,2),
        IPAddress(0,0,0,0),
        IPAddress(255,255,255,0)
    );

    Serial.printf("Static IP config: %s\n",
                  configured ? "OK" : "FAILED");

    Serial.println("Waiting for link...");
    delay(5000);

    Serial.printf("Link: %s\n",
                  ETH.linkUp() ? "UP" : "DOWN");

    if (ETH.linkUp()) {
        Serial.printf("Speed: %d Mbps\n",
                      ETH.linkSpeed());

        Serial.print("IP: ");
        Serial.println(ETH.localIP());
    }
}

void showStatus() {

    Serial.printf("\nETH started: %d\n", ethStarted);
    Serial.printf("ETH connected: %d\n", ethConnected);

    if (ethStarted) {
        Serial.printf("Link: %s\n",
                      ETH.linkUp() ? "UP" : "DOWN");

        Serial.print("IP: ");
        Serial.println(ETH.localIP());

        Serial.print("MAC: ");
        Serial.println(ETH.macAddress());
    }
}

void showMenu() {

    Serial.println();
    Serial.println("====================================");
    Serial.println("AHRMA ETHERNET DIAGNOSTICS V0.2");
    Serial.println("====================================");
    Serial.println("1 - Scan MDC23 / MDIO18");
    Serial.println("2 - Scan MDC18 / MDIO23");
    Serial.println("3 - Ethernet PHY0 / GPIO0 IN");
    Serial.println("4 - Ethernet PHY1 / GPIO0 IN");
    Serial.println("5 - Show Ethernet status");
    Serial.println("R - Restart ESP32");
    Serial.println("M - Show menu");
    Serial.println("====================================");
    Serial.println("Select test:");
}

void setup() {

    Serial.begin(115200);
    delay(1500);

    WiFi.onEvent(networkEvent);

    Serial.printf("\nChip: %s\n", ESP.getChipModel());
    Serial.printf("Flash: %u MB\n",
                  ESP.getFlashChipSize() / 1048576);

    showMenu();
}

void loop() {

    if (!Serial.available()) {
        delay(20);
        return;
    }

    char command = Serial.read();

    switch (command) {

        case '1':
            mdcPin = 23;
            mdioPin = 18;
            scanPHY();
            break;

        case '2':
            mdcPin = 18;
            mdioPin = 23;
            scanPHY();
            break;

        case '3':
            mdcPin = 23;
            mdioPin = 18;
            testEthernet(0);
            break;

        case '4':
            mdcPin = 23;
            mdioPin = 18;
            testEthernet(1);
            break;

        case '5':
            showStatus();
            break;

        case 'r':
        case 'R':
            ESP.restart();
            break;

        case 'm':
        case 'M':
            showMenu();
            break;

        default:
            break;
    }
}
