# Build 012 — productiekandidaat voor Gateway 1

Lokale voorbereiding. De bestaande hardwarelijst en verificatiesleutel blijven
beperkt tot Gateway 1. Andere gateways vereisen afzonderlijke validatie.

- U5 erft het netwerkprofiel van 010 met UART, MQTT, decoders en updatebrug.
- U6 erft scanner 010.1 met opstartsignaal en normaal herstel. Update010.h
  is identiek aan bbf3620. Het proefprofiel en de foutinjectie zijn verwijderd.
- De handmatige workflow op ahrma-build-012 bouwt beide rollen en draait
  de tests. Controleer alle drie de jobs vóór gebruik van de artefacten.
  De afzonderlijke generieke pushworkflow had bij 011 een opstartfout.
- Controleer de SHA256SUMS tegen de CI-log en voer per uitgepakt artefact
  python3 -B scripts/ahrma012.py ROLE MAP uit met u5 of u6 en de artefactmap.
  De controle vergelijkt rol, RC-markering, image-integriteit, ELF en de
  partitietabel van 57d1a33. De U6-controle verifieert ook de publieke sleutel.
  Hashes bewijzen geen herkomst. Controleer de exacte commit en de GitHub-run.

## Praktijkproef na afzonderlijke toestemming

1. Controleer identiteit, herstelkopieën, voeding, MQTT en U6 idle op app1
   met de volledige ELF-hash van 010.1. Stop bij afwijking. Leg sessies,
   uptime, heap en fouttellers vast. Plan het BLE-gat buiten bedrijfstijd.
2. Eerst U6 via bestaande U5 met uitsluitend firmware.bin. Overschrijf
   app0 met RC012. Activeer alleen na verified en controle van de SHA-256.
   Gebruik geen testoptie. Verwacht trial, daarna idle op app0 met last ok,
   juiste ELF, nieuwe sessie en stabiele BLE-publicaties. Bij terugval naar
   app1, locked of twijfel stoppen en logs bewaren. Geen blinde herhaling.
   App1 blijft de bekende 010.1. Activeer de oude 011 nooit als reserve.
3. Pas na succesvolle U6-validatie U5 app-only OTA. Controleer bereikbaarheid,
   MQTT, de U6-status via de brug en oplopende uptime na de geplande herstart.
   Bewaar U5 010 voor herstel via app-only OTA indien bereikbaar. Serieel
   herstel vereist afzonderlijke toestemming. Schrijf geen partitietabel,
   bootloader of NVS.
4. Test koude start, wifi- en brokerherstel, beide leds en 48 uur stabiliteit.
   Controleer heaptrend, ongeplande resets, UART/CRC, wachtrijen, verouderde
   waarnemingen, publicatiefouten, JUMBO raw/temperatuur/alarmflags en MOKO
   met werkende batterij. Onderzoek afwijkingen vóór vrijgave.

De proef van 011 bewees herstel bij een draaiende app met een mislukte
gezondheidscontrole. Stroomverlies en crashes vóór herstelcode zijn niet
beproefd. Het batterijalarm blijft onbevestigd.
