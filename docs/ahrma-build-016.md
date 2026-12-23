# Build 016 · Gateway 3 met originele U6

Lokaal profiel ahrma-v21-u5-hybrid-016. Het erft de lokale NimBLE 2.5.0-scanner, Theengs 2.5.0, EpicDrive, de 16 MB-indeling, LAN8720, wifi, MQTT en Web-OTA van ahrma-gateway-v2. U6 blijft op Ahrma 1.4. De specifieke netwerkaanpassingen voor een externe scanner uit Build 012 zijn niet ingeschakeld. Bewaak vooral vrij geheugen, wifi en wachtrijdruk bij gelijktijdig BLE-gebruik.

## Blauwe led

De seriële module controleert de eFuse-MAC van U5 op Gateway 3 voor initialisatie en voor zenden. UART2 luistert op GPIO35 met 115200 8N1. Alleen checksumgeldige frames gaan naar de beslislogica. Een geldig versieframe 1.4 is sinds deze U5-start vereist. Een afwijkende versie blokkeert TX tot herstart. Wanneer alleen U5 herstart en U6 geen versies meer stuurt, kan de ACK uitblijven. Bij een gezamenlijke koude start opnieuw controleren.

Bij verbonden MQTT en vrijgegeven verwerking volgt op een geldig frame de vaste bevestiging FF FF 02 01 03. GPIO16 wordt daarna vrijgegeven. Voor een nieuw versieframe geldt minstens 60 seconden sinds de laatste poging, voor een sensorframe 10 minuten. Geen periodieke uitzending bij stilte. Een zend- of vrijgavefout blokkeert volgende pogingen tot U5 herstart. Geen vrij programmeerbare MQTT-opdracht. Geen reset, BOOT-aansturing of firmwareoverdracht naar U6.

Op /U6toMQTT/status geeft ack_sent voltooide verzendingen aan. Controleer daarnaast afvlakking van version_frames, doorlopende sensor_frames en visueel de blauwe led. Verwachte omschakeltijd circa 500 ms na ACK, mogelijk 5 s na langdurige stilte. Geen directe terugmelding van de fysieke led.

## Dubbele metingen

Laat pubAdvData aan voor de lokale raw BLE-data. Bestaande /BTtoMQTT-berichten blijven intact, ook gewijzigde alarmvlaggen en niet-Ahrma-sensoren. Bij geslaagde lokale EpicDrive-publicatie bewaart U5 maximaal 48 sleutels. De vergelijking gebruikt MAC in weergavevolgorde, temperatuurbyte, batterij-indicatie en de twee gewichtsbytes indien beschikbaar. RSSI verschilt per ontvanger. Geen exact gebeurtenis-ID beschikbaar. Omgekeerde ingebedde adressen of ontbrekende velden kunnen daardoor dubbele publicaties opleveren. Gelijke metingen binnen het venster kunnen samenvallen.

U5 wacht vijf seconden met maximaal 24 U6-frames. Een overeenkomende lokale publicatie tot vijf seconden ervoor of erna onderdrukt het beperkte U6-frame. Herhaalde U6-frames met dezelfde sleutel binnen het venster vallen ook weg. Een latere volledige U5-meting gaat altijd door. U6-frames ouder dan tien seconden vervallen. Controleer u6_suppressed, u6_full, u6_expired en sensor_dropped.

Zonder lokale match verschijnt /U6toMQTT/frame met source u6_legacy. raw bevat het 16-byte UART-frame. temperature_raw en battery_indicator zijn onbewerkte velden. De indicator 10 of 100 is geen gemeten batterijpercentage. U6 levert geen betrouwbare variantcode of volledige alarmvlaggen. Vul ontbrekende alarmen nooit met false in. De lokale scanner blijft nodig voor MOKO en volledige BLE-data.

## Test en herstel

Alleen handmatige GitHub Actions voor U5 en tests. Controleer firmware.bin en SHA256SUMS vooraf. Installeer uitsluitend na aparte toestemming op Gateway 3. Controleer MQTT-identiteit, ACK-tellers, visuele led, AH- en MOKO-ontvangst, rawpayload, koude start, netwerkherstel, geheugen en gemiste berichten. Vergelijk met de volledige U5-metingen en test ook sensorwijzigingen binnen vijf seconden. Een ontbrekend MOKO-signaal kan ook aan de sensor liggen.

Dit is een blijvend gatewayprofiel. Geen automatische terugkeer na 15 minuten zoals bij Build 015. Houd de geverifieerde v1.9.1-app beschikbaar voor handmatige Web-OTA zolang U5 bereikbaar is. Bij verlies van bereikbaarheid kan fysiek herstel nodig zijn.
