#include <Arduino.h>
#include <WiFi.h>
#include <ETH.h>
#include <driver/pcnt.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <BLEDevice.h>
#include <driver/uart.h>

int mdcPin = 23;
int mdioPin = 18;

int phyAddress = 0, powerPin = -1;
int clockChoice = 0;
bool dhcp = false;
IPAddress staticIP(192,168,77,2), gatewayIP(0,0,0,0), subnet(255,255,255,0);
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

    digitalWrite(mdioPin, HIGH);
    pinMode(mdioPin, OUTPUT_OPEN_DRAIN);
    gpio_pullup_en((gpio_num_t)mdioPin);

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
    Serial.printf("Power GPIO: %d\n", powerPin);

    ethStarted = ETH.begin(
        phyAddress,
        powerPin,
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

    bool configured = dhcp || ETH.config(staticIP, gatewayIP, subnet);

    Serial.printf("IP config: %s\n",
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



const int pins[] = {0,2,4,5,12,13,14,15,16,17,18,19,21,22,23,25,26,27,32,33,34,35,36,39};
// Only explicit user-selected outputs; exclude flash, console, fixed RMII and strap pins.
bool candidate(int p) {
    switch(p) { case 4: case 13: case 14: case 16: case 17: case 18: case 23: case 32: case 33: return true; default: return false; }
}
bool idle() { if (ethAttempted) { Serial.println("Reboot before GPIO/PHY tests."); return false; } return true; }
void info() {
    Serial.printf("Chip: %s rev %d, cores %d, CPU %u MHz\n", ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores(), ESP.getCpuFreqMHz());
    Serial.printf("Flash: %u bytes, free heap: %u, SDK: %s\n", ESP.getFlashChipSize(), ESP.getFreeHeap(), ESP.getSdkVersion());
    const esp_mac_type_t types[] = {ESP_MAC_WIFI_STA, ESP_MAC_WIFI_SOFTAP, ESP_MAC_BT, ESP_MAC_ETH};
    const char* names[] = {"STA","AP","BT","ETH"};
    for(int i=0;i<4;i++){ uint8_t m[6]; if(esp_read_mac(m,types[i])==ESP_OK) Serial.printf("%s %02X:%02X:%02X:%02X:%02X:%02X\n",names[i],m[0],m[1],m[2],m[3],m[4],m[5]); }
    esp_partition_iterator_t it=esp_partition_find(ESP_PARTITION_TYPE_ANY,ESP_PARTITION_SUBTYPE_ANY,nullptr);
    while(it){ const esp_partition_t* p=esp_partition_get(it); Serial.printf("%-16s offset=%08lX size=%08lX\n",p->label,(unsigned long)p->address,(unsigned long)p->size); it=esp_partition_next(it); }
}
int sample(int p,int mode){pinMode(p,mode);delay(5);int n=0;for(int i=0;i<100;i++){n+=digitalRead(p);delayMicroseconds(100);}return n;}
void pulls(){if(!idle())return;Serial.println("GPIO FLOAT UP DOWN (HIGH samples/100)");for(int p:pins){int f=sample(p,INPUT);if(p<34){int u=sample(p,INPUT_PULLUP),d=sample(p,INPUT_PULLDOWN);Serial.printf("%02d %3d %3d %3d\n",p,f,u,d);}else Serial.printf("%02d %3d N/A N/A\n",p,f);pinMode(p,INPUT);}}
void allClocks(){if(!idle())return;for(int p:pins)detectClock(p);Serial.println("PCNT is not a reliable 50 MHz measurement; zero is inconclusive.");}
void config(){Serial.printf("MDC=%d MDIO=%d PHY=%d POWER=%d CLOCK=%d DHCP=%d\n",mdcPin,mdioPin,phyAddress,powerPin,clockChoice,dhcp);Serial.println(staticIP);}
bool busReady(){if(!idle())return false;pinMode(mdcPin,INPUT_PULLUP);pinMode(mdioPin,INPUT_PULLUP);delay(5);if(!digitalRead(mdcPin)||!digitalRead(mdioPin)){Serial.println("Bus held low; skipped");pinMode(mdcPin,INPUT);pinMode(mdioPin,INPUT);return false;}digitalWrite(mdcPin,HIGH);pinMode(mdcPin,OUTPUT_OPEN_DRAIN);gpio_pullup_en((gpio_num_t)mdcPin);return true;}
void releaseBus(){pinMode(mdcPin,INPUT);pinMode(mdioPin,INPUT);}
void regs(){if(!busReady())return;for(int r=0;r<32;r++){bool ack;uint16_t v=mdioRead(phyAddress,r,ack);Serial.printf("REG %02d ACK=%d VALUE=%04X\n",r,ack,v);}releaseBus();}
void wifiScan(){if(!idle())return;WiFi.mode(WIFI_STA);WiFi.disconnect();int n=WiFi.scanNetworks();Serial.printf("WiFi networks: %d\n",n);for(int i=0;i<n;i++)Serial.printf("%s RSSI=%d CH=%d\n",WiFi.SSID(i).c_str(),WiFi.RSSI(i),WiFi.channel(i));WiFi.scanDelete();WiFi.mode(WIFI_OFF);}
void bleScan(){if(!idle())return;BLEDevice::init("");BLEScan* scan=BLEDevice::getScan();scan->setActiveScan(false);BLEScanResults result=scan->start(5,false);Serial.printf("BLE devices: %d\n",result.getCount());for(int i=0;i<result.getCount();i++){auto d=result.getDevice(i);Serial.printf("%s RSSI=%d\n",d.getAddress().toString().c_str(),d.getRSSI());}scan->clearResults();}
void help(){Serial.println("\nINFO GPIO PULL CLOCK AUTO REPORT CONFIG STATUS WIFI BLE REBOOT HELP\nSET MDC MDIO PHY POWER CLOCK DHCP (one key and integer)\nIP <address> <gateway> <mask>\nSCAN CONFIRM | REGS CONFIRM | DISCOVER <pin> <pin> ... CONFIRM\nETH CONFIRM | RESET <pin> CONFIRM | LED <pin> CONFIRM\nUART <rxpin> <baud> CONFIRM (receive only, 3 seconds)\nCLOCK modes: 0=GPIO0 IN, 1=GPIO0 OUT, 2=GPIO16 OUT, 3=GPIO17 OUT\nActive commands require verified wiring; CONFIRM acknowledges electrical risk.");}
void discovery(String args){if(!idle())return;int list[9],n=0;while(args.length()){int k=args.indexOf(' ');String t=k<0?args:args.substring(0,k);args=k<0?"":args.substring(k+1);args.trim();if(t=="CONFIRM" && !args.length())break;int p=t.toInt();if(!candidate(p)||n>=9){Serial.println("Invalid candidate");return;}list[n++]=p;}if(n<2)return;int oldM=mdcPin,oldD=mdioPin;for(int i=0;i<n;i++)for(int j=0;j<n;j++){if(list[i]==list[j])continue;mdcPin=list[i];mdioPin=list[j];Serial.printf("MDC=%d MDIO=%d\n",mdcPin,mdioPin);if(!busReady())continue;for(int a=0;a<32;a++){bool x,y;uint16_t v=mdioRead(a,2,x),w=mdioRead(a,3,y);if(x&&y)Serial.printf("PHY=%d ID=%04X:%04X %s\n",a,v,w,v==7&&(w&0xfff0)==0xc0f0?"LAN8720A":"unverified");}releaseBus();yield();}mdcPin=oldM;mdioPin=oldD;}
void command(String line){line.trim();line.toUpperCase();if(!line.length())return;
 if(line=="HELP")help();else if(line=="INFO")info();else if(line=="GPIO")inspectGPIO();else if(line=="PULL")pulls();else if(line=="CLOCK")allClocks();else if(line=="CONFIG")config();else if(line=="STATUS")showStatus();else if(line=="AUTO"||line=="REPORT"){info();config();if(idle()){inspectGPIO();pulls();allClocks();}showStatus();Serial.println("END REPORT");}
 else if(line=="REBOOT")ESP.restart();else if(line=="WIFI")wifiScan();else if(line=="BLE")bleScan();
 else if(line.startsWith("SET ")){if(!idle())return;char key[16],extra;int v;if(sscanf(line.c_str(),"SET %15s %d %c",key,&v,&extra)!=2){Serial.println("Invalid SET");return;}String k=key;if(k=="MDC"&&candidate(v)&&v!=mdioPin)mdcPin=v;else if(k=="MDIO"&&candidate(v)&&v!=mdcPin)mdioPin=v;else if(k=="PHY"&&v>=0&&v<32)phyAddress=v;else if(k=="POWER"&&(v==-1||candidate(v)))powerPin=v;else if(k=="CLOCK"&&v>=0&&v<=3)clockChoice=v;else if(k=="DHCP"&&(v==0||v==1))dhcp=v;else Serial.println("Rejected setting");config();}
 else if(line.startsWith("IP ")){if(!idle())return;char a[16],b[16],c[16];IPAddress x,y,z;if(sscanf(line.c_str(),"IP %15s %15s %15s",a,b,c)==3&&x.fromString(a)&&y.fromString(b)&&z.fromString(c)){staticIP=x;gatewayIP=y;subnet=z;}else Serial.println("Invalid IP");}
 else if(line=="SCAN CONFIRM"){if(busReady()){releaseBus();scanPHY();}}else if(line=="REGS CONFIRM")regs();
 else if(line.startsWith("DISCOVER ")&&line.endsWith(" CONFIRM"))discovery(line.substring(9));
 else if(line=="ETH CONFIRM"){if(powerPin==mdcPin||powerPin==mdioPin){Serial.println("Power pin conflicts");return;}int clk=clockChoice==2?16:clockChoice==3?17:0;if(mdcPin==clk||mdioPin==clk||powerPin==clk){Serial.println("Clock pin conflicts");return;}const eth_clock_mode_t modes[]={ETH_CLOCK_GPIO0_IN,ETH_CLOCK_GPIO0_OUT,ETH_CLOCK_GPIO16_OUT,ETH_CLOCK_GPIO17_OUT};testEthernet(phyAddress,modes[clockChoice]);}
 else if(line.startsWith("RESET ")||line.startsWith("LED ")){if(!idle())return;char op[8],ok[16];int p;if(sscanf(line.c_str(),"%7s %d %15s",op,&p,ok)!=3||String(ok)!="CONFIRM"||!candidate(p)){Serial.println("Rejected output");return;}digitalWrite(p,HIGH);pinMode(p,OUTPUT_OPEN_DRAIN);gpio_pullup_en((gpio_num_t)p);digitalWrite(p,LOW);delay(String(op)=="RESET"?100:1000);digitalWrite(p,HIGH);delay(100);pinMode(p,INPUT);Serial.println("Open-drain pulse complete; pin released");}
 else if(line.startsWith("UART ")){if(!idle())return;int p,b;char ok[16];if(sscanf(line.c_str(),"UART %d %d %15s",&p,&b,ok)!=3||String(ok)!="CONFIRM"||!(candidate(p)||p==34||p==35||p==36||p==39)||b<1200||b>115200){Serial.println("Rejected UART");return;}uart_config_t uc={};uc.baud_rate=b;uc.data_bits=UART_DATA_8_BITS;uc.parity=UART_PARITY_DISABLE;uc.stop_bits=UART_STOP_BITS_1;uc.flow_ctrl=UART_HW_FLOWCTRL_DISABLE;uc.source_clk=UART_SCLK_APB;if(uart_param_config(UART_NUM_2,&uc)!=ESP_OK||uart_set_pin(UART_NUM_2,UART_PIN_NO_CHANGE,p,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE)!=ESP_OK||uart_driver_install(UART_NUM_2,1024,0,0,nullptr,0)!=ESP_OK){Serial.println("UART setup failed");return;}unsigned long t=millis();int n=0;while(millis()-t<3000){uint8_t v;while(uart_read_bytes(UART_NUM_2,&v,1,0)==1){if(n<512)Serial.printf("%02X ",v);n++;}delay(1);}uart_driver_delete(UART_NUM_2);pinMode(p,INPUT);Serial.printf("\nBytes received: %d (first 512 shown)\n",n);}
 else Serial.println("Unknown command or missing CONFIRM. HELP");
}
void setup(){Serial.begin(115200);delay(1000);WiFi.onEvent(networkEvent);Serial.println("AHRMA HARDWARE DIAGNOSTIC SUITE V1.0");help();Serial.print("AHRMA> ");}
void loop(){static String line;while(Serial.available()){char c=Serial.read();if(c=='\r'||c=='\n'){if(line.length()){Serial.println();command(line);line="";Serial.print("AHRMA> ");}}else if(c==8||c==127){if(line.length())line.remove(line.length()-1);}else if(c>=32&&c<127&&line.length()<200){line+=c;Serial.write(c);}}delay(10);}
