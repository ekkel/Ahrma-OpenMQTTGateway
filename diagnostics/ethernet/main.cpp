#include <Arduino.h>
#include <WiFi.h>
#include <ETH.h>
#include <driver/pcnt.h>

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

void testEthernet(
    int phyAddress,
    eth_clock_mode_t clockMode = ETH_CLOCK_GPIO0_IN
) {

    if (ethAttempted) {
        Serial.println("Restart before next ETH test.");
        return;
    }

    ethAttempted = true;

    Serial.println("\nStarting Ethernet driver");
    Serial.printf("PHY address: %d\n", phyAddress);
    Serial.printf("MDC: %d\n", mdcPin);
    Serial.printf("MDIO: %d\n", mdioPin);
    switch (clockMode) {
        case ETH_CLOCK_GPIO0_IN:
            Serial.println("Clock: GPIO0 INPUT");
            break;
        case ETH_CLOCK_GPIO0_OUT:
            Serial.println("Clock: GPIO0 OUTPUT");
            break;
        case ETH_CLOCK_GPIO16_OUT:
            Serial.println("Clock: GPIO16 OUTPUT");
            break;
        case ETH_CLOCK_GPIO17_OUT:
            Serial.println("Clock: GPIO17 OUTPUT");
            break;
    }
    Serial.println("Power GPIO: disabled");

    ethStarted = ETH.begin(
        phyAddress,
        -1,
        mdcPin,
        mdioPin,
        ETH_PHY_LAN8720,
        clockMode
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


void detectClock(int pin) {

    if (ethAttempted) {
        Serial.println("Restart before clock detection.");
        return;
    }

    pinMode(pin, INPUT);

    pcnt_config_t cfg = {};
    cfg.pulse_gpio_num = pin;
    cfg.ctrl_gpio_num = PCNT_PIN_NOT_USED;
    cfg.unit = PCNT_UNIT_0;
    cfg.channel = PCNT_CHANNEL_0;
    cfg.pos_mode = PCNT_COUNT_INC;
    cfg.neg_mode = PCNT_COUNT_DIS;
    cfg.lctrl_mode = PCNT_MODE_KEEP;
    cfg.hctrl_mode = PCNT_MODE_KEEP;
    cfg.counter_h_lim = 32767;
    cfg.counter_l_lim = -32768;

    if (pcnt_unit_config(&cfg) != ESP_OK) {
        Serial.println("PCNT configuration failed");
        return;
    }

    pcnt_counter_pause(PCNT_UNIT_0);
    pcnt_filter_disable(PCNT_UNIT_0);
    pcnt_counter_clear(PCNT_UNIT_0);

    pcnt_counter_resume(PCNT_UNIT_0);
    delayMicroseconds(200);
    pcnt_counter_pause(PCNT_UNIT_0);

    int16_t count = 0;
    pcnt_get_counter_value(PCNT_UNIT_0, &count);

    Serial.printf(
        "GPIO%d: %d counted edges in nominal 200 us\n",
        pin, count
    );

    if (count > 1000) {
        Serial.println("  High-frequency activity detected");
    } else if (count > 0) {
        Serial.println("  Signal activity detected");
    } else {
        Serial.println("  No edges detected");
    }
}

void scanClocks() {
    Serial.println("\nPassive clock detection");
    detectClock(0);
    detectClock(16);
    detectClock(17);
    Serial.println("Clock scan complete.");
}



void autoScanPHY() {

    if (ethAttempted) {
        Serial.println("Restart before automatic scan.");
        return;
    }

    // Initial candidate pins only.
    const int candidates[] = {18, 23};

    int combinations = 0;
    int found = 0;

    Serial.println();
    Serial.println("AUTOMATIC MDIO DISCOVERY");
    Serial.println("========================");

    for (int mdc : candidates) {
        for (int mdio : candidates) {

            if (mdc == mdio) {
                continue;
            }

            mdcPin = mdc;
            mdioPin = mdio;

            combinations++;

            Serial.printf(
                "Testing MDC=%d MDIO=%d\n",
                mdcPin, mdioPin
            );

            pinMode(mdcPin, INPUT_PULLUP);
            pinMode(mdioPin, INPUT_PULLUP);
            delay(10);

            if (!digitalRead(mdcPin) ||
                !digitalRead(mdioPin)) {

                Serial.println("  Skipped: line held LOW");

                pinMode(mdcPin, INPUT);
                pinMode(mdioPin, INPUT);
                continue;
            }

            pinMode(mdcPin, OUTPUT_OPEN_DRAIN);
            digitalWrite(mdcPin, HIGH);
            gpio_pullup_en((gpio_num_t)mdcPin);

            for (int addr = 0; addr < 32; addr++) {

                bool ack1, ack2;

                uint16_t id1 =
                    mdioRead(addr, 2, ack1);

                uint16_t id2 =
                    mdioRead(addr, 3, ack2);

                if (ack1 && ack2 &&
                    id1 == 0x0007 &&
                    (id2 & 0xFFF0) == 0xC0F0) {

                    found++;

                    Serial.println();
                    Serial.println("LAN8720A FOUND!");

                    Serial.printf(
                        "MDC=%d MDIO=%d PHY=%d\n",
                        mdcPin, mdioPin, addr
                    );

                    Serial.printf(
                        "PHY ID: %04X:%04X\n",
                        id1, id2
                    );
                }
            }

            pinMode(mdcPin, INPUT);
            pinMode(mdioPin, INPUT);
        }
    }

    Serial.println();
    Serial.println("SCAN COMPLETE");

    Serial.printf(
        "Combinations tested: %d\n",
        combinations
    );

    Serial.printf(
        "LAN8720A devices found: %d\n",
        found
    );

    mdcPin = 23;
    mdioPin = 18;
}

void inspectGPIO() {

    if (ethAttempted) {
        Serial.println("Restart before GPIO inspection.");
        return;
    }

    const int pins[] = {
        0, 2, 4, 5, 12, 13, 14, 15,
        16, 17, 18, 19, 21, 22, 23,
        25, 26, 27, 32, 33, 34, 35,
        36, 39
    };

    Serial.println();
    Serial.println("PASSIVE GPIO INSPECTION");

    for (int pin : pins) {

        pinMode(pin, INPUT);
        delay(5);

        int high = 0;

        for (int i = 0; i < 100; i++) {
            high += digitalRead(pin);
            delayMicroseconds(100);
        }

        Serial.printf(
            "GPIO%02d: HIGH=%3d LOW=%3d\n",
            pin, high, 100 - high
        );
    }

    Serial.println("Inspection complete.");
}


void showMenu() {

    Serial.println();
    Serial.println("====================================");
    Serial.println("AHRMA ETHERNET DIAGNOSTICS V0.4");
    Serial.println("====================================");
    Serial.println("1 - Scan MDC23 / MDIO18");
    Serial.println("2 - Scan MDC18 / MDIO23");
    Serial.println("3 - Ethernet PHY0 / GPIO0 IN");
    Serial.println("4 - Ethernet PHY1 / GPIO0 IN");
    Serial.println("5 - Show Ethernet status");
    Serial.println("6 - Ethernet PHY0 / GPIO0 OUT");
    Serial.println("7 - Ethernet PHY0 / GPIO16 OUT");
    Serial.println("8 - Ethernet PHY0 / GPIO17 OUT");
    Serial.println("9 - Passive clock detection");
    Serial.println("A - Automatic MDIO discovery");
    Serial.println("G - Passive GPIO inspection");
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

        case '6':
            testEthernet(0, ETH_CLOCK_GPIO0_OUT);
            break;

        case '7':
            testEthernet(0, ETH_CLOCK_GPIO16_OUT);
            break;

        case '8':
            testEthernet(0, ETH_CLOCK_GPIO17_OUT);
            break;

        case '9':
            scanClocks();
            break;

        case 'a':
        case 'A':
            autoScanPHY();
            break;

        case 'g':
        case 'G':
            inspectGPIO();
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
