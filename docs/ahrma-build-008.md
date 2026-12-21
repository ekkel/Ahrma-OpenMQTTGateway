# Build 008 voor U5

Uitgangspunt is 14f570c. Bij 32 plaatsen mogen BLE en andere gewone
berichten samen 29 plaatsen gebruiken. BLE kon eerder maximaal 16 plaatsen
gebruiken. Drie blijven beschikbaar voor de bestaande statusberichten.
Bij terugval naar 18 plaatsen blijft de BLE-grens 16. Tijdstempels en een
statisch JSON-document kosten extra RAM. Een langere rij kan de ouderdom
van berichten verhogen. Ook 29 plaatsen kunnen bij een lange pauze vollopen.

## Metingen

U5toMQTT/timing gebruikt een gewone plaats vanaf 30 s per interval, alleen
bij verbinding en minder dan vier wachtende berichten. Na succesvolle
opname in de rij beginnen nieuwe maxima. Aflevering is niet gegarandeerd.

- uptime_ms en interval_ms geven het einde en de duur van het meetvenster.
- ble_limit is de bovengrens. qble telt cumulatieve BLE-weigeringen.
  last_reject_ms is de uptime bij de laatste BLE-capaciteitsweigering.
  Gebruik qble om te bepalen of er een weigering was.
- wait_max_ms meet vanaf opname in de publicatierij tot uitname.
  loop_max_ms meet de grootste tijd tussen twee starts van de hoofdloop.
- mqtt_loop_max_ms, mqtt_pub_max_ms, web_loop_max_ms, web_pub_max_ms en
  ota_max_ms meten afzonderlijke aanroepen in milliseconden. Maxima kunnen
  uit verschillende iteraties komen. Ze bewijzen geen causaal verband.

## Verificatie en terugval

Na toestemming handmatige GitHub Actions voor U5 en tests. Controleer de
decodervergelijking, de tests voor rijgrenzen, terugval en klokoverloop.
Na aparte toestemming op Gateway 1 koude start, discovery, wifi- en
MQTT-herstel en een vergelijkbare duurproef met dezelfde U6 uitvoeren.
Vergelijk qble, qfailed, qlock, qinvalid, qoversize, qretain, qother,
vrije heap, wachttijd, UART, herstarts en JUMBO- en MOKO-ontvangst.
Controleer of drie statusberichten bij 29 gewone berichten passen.
Onderzoek nieuwe uitval of extra vertraging voor vrijgave.
Terugval na toestemming via app-only OTA naar U5 14f570c.

## Ongeldige BLE-advertisements

Alleen U5-profiel 008 publiceert op U5toMQTT/invalid_ad bij een fout in de
AD-structuur van een door UART geaccepteerd bericht. De normale decoders
ontvangen dit bericht niet. De teller bad_ad blijft ook bij filtering oplopen.
Publicatie vereist pubAdvData, pubOnlySensors uit en toelating door de
bestaande MAC-, RSSI- en verbindingsfilters. Geen herhaling bij een volle
wachtrij. De diagnose gebruikt een gewone plaats zonder op de mutex te wachten.

- id, mac_type, adv_type en rssi identificeren de waarneming.
- rawpayload bevat de volledige ontvangen bytes in hex, eerst ADV en dan
  scanrespons. rawpayload_length, adv_length en rsp_length zijn byteaantallen.
- reason geeft de eerste fout. block is adv of scan_response. offset telt
  vanaf nul in de gecombineerde bytes en wijst naar de lengtebyte van het
  foutieve veld of de eerste niet-nulbyte na een nulmarkering.
- bad_ad is de cumulatieve U5-teller. u6_capture_ms en u5_arrival_ms zijn
  lokale uptimes van verschillende chips. reported_unix_s is de tijd van
  rapportage volgens U5 als de klok minimaal 2024 aangeeft. Bewaar ook het
  ontvangsttijdstip op de broker. Een geldige klok is niet gegarandeerd.

De nieuwe meting moet dit topic expliciet opnemen. Controleer foutreden,
offset en exacte hexbytes bij een fout in de scanrespons, de bovengrens
van 62 bytes en het ontbreken van diagnostiek voor geldige pakketten.
