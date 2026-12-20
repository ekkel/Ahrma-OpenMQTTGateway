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
