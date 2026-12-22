# Build 013.1 · tijdelijke proef voor Gateway 3

Status: lokale voorbereiding. Geen installatie of uitrol. De handmatige
workflow op ahrma-build-013 kiest alleen tests en de zelfstandige U5-app
migration013. De productiefirmware en de originele U6 blijven buiten deze build.
Doel is een tijdelijke luisterproef met terugkeer naar OpenMQTTGateway v1.9.1. Deze app
programmeert U6 niet en vervangt geen productiegateway.

## Vooraf beslissen

1. Gebruik uitsluitend de geïsoleerde proefopstelling met Gateway 3. Bevestig
   opnieuw sticker GWAH-1BF0, wifi-MAC 34:86:5D:22:1B:F0, U5 OpenMQTTGateway v1.9.1 (esp32dev-ble-datatest) en originele U6 1.4.
   Controleer MAC bij het actuele IP. Een DHCP-adres is geen identiteit.
   Sticker v2.0, PCB V2.1. De precieze flashindeling, vorige app en opgeslagen
   wifi-instellingen van dit exemplaar zijn niet onafhankelijk geverifieerd.
   De MAC-controle in de app werkt pas na installatie.
2. Alleen na afzonderlijke toestemming een handmatige Actions-run starten.
   Controleer commit, beide jobs, ZIP-digest en download. Het 013-artefact mag
   alleen firmware.bin en manifest.json bevatten. Controleer offline met
   python3 -B scripts/ahrma013_lab.py verify MAP --commit VOLLEDIGE_COMMIT --sha256 HASH_UIT_CI_LOG
   Gebruik de CI-hash uit een onafhankelijke bron. Het manifest is niet
   ondertekend. De partitietabel wordt in CI vergeleken met de originele
   referentie uit Gateway 1. Deze controle zegt niets over het fysieke doel.
3. Bespreek de terugweg vóór overdracht. Een volledige apparaatgebonden
   back-up van Gateway 3 ontbreekt. Houd een geteste seriële hersteloptie
   via J5/J6 beschikbaar. Geen dump, NVS of identiteit van Gateway 1 kopiëren.
   Bij ontbrekende herstelmogelijkheid geen eerste hardwareproef.
4. Build 013 (808196c) verwachtte Ahrma 2.2. Build 013.1 vereist vooraf
   een werkende OpenMQTTGateway v1.9.1 met bereikbare Web-OTA en opgeslagen
   wifi-instellingen. Bij twee opeenvolgende OTA-installaties wordt de
   oorspronkelijke Ahrma-app op U5 overschreven. U6 blijft origineel.
   Controleer het referentiebestand offline met
   `python3 -B scripts/ahrma013_lab.py reference PAD_NAAR_BIN`.
   Dit bewijst de inhoud van het bestand, niet de bytes in het apparaat.

## Eenmalige overdracht, uitsluitend na toestemming

- Gebruik uitsluitend de beheerde Web-OTA van de bevestigde Gateway 3 in
  het afgeschermde lab. Alleen firmware.bin van ahrma-v21-u5-listen-013-1.
  Geen bootloader, bestandssysteem, partities of U6-image.
- Na controle van de basis-MAC, 16 MiB flash en twee verschillende OTA-slots
  van 0x640000 op 0x10000 en 0x650000 leest U5 de eerste 1747664 bytes
  van het andere slot in blokken van maximaal 1024 bytes. De SHA-256 moet
  overeenkomen met de lokale referentie en het overdrachtslog van Gateway 2
  (46df239e3278b61bd16cdf8745d7924176004ab78e206aa674019520937ebfa8).
  Andere varianten met hetzelfde versienummer zijn niet toegestaan.
  IDF controleert het vorige image bij het instellen van de bootkeuze.
  Deze stap schrijft OTA-metadata. Het rapport bevat return_to OMG-v1.9.1
  en return_slot na teruglezen van de bootkeuze.
- Na bevestigde bootkeuze volgt na 15 minuten uptime een softwareherstart,
  ook als wifi niet werkt. Geen garantie bij een crash vóór de bootkeuze,
  een afwijkend image, geweigerde bootkeuze of een vastgelopen CPU.
  Bij afgewezen controles blijft de app inactief. Een spanningscyclus alleen
  garandeert dan geen terugkeer. Bij uitblijven van herstel stoppen, waarnemingen
  bewaren en een aparte herstelbeslissing nemen. Geen blinde tweede overdracht.

## Waarnemingen en acceptatie

De tijdelijke app gebruikt het bestaande stationprofiel, geen SPIFFS, geen AP,
geen normale Ethernet-, MQTT- of webbeheerfuncties. De NVS-wrapper voorkomt
Arduino's automatische wis/herhaalpad bij initialisatiefouten. Geen garantie
tegen alle interne NVS-wijzigingen door framework of wifi. Wifi-profielovername
is op dit exemplaar onbewezen. U5 gebruikt UART2 op 115200 8N1 zonder TX.
Na 15 s volgen twee rondes GPIO35, 34, 36, 39, telkens 250 ms scheiding en
30 s luisteren. Geen BOOT- of EN-proef. Geen opslag van ruwe debugtekst.

Lees alleen in het afgeschermde lab GET /listen013 op TCP 8080 van het
geverifieerde apparaat. Deze pagina heeft geen authenticatie en geeft alleen
versie, appslot, uptime en meettellers. Sla na circa 5 minuten en vóór minuut
15 het volledige JSON-rapport lokaal buiten Git op. Lezen verandert de timer
niet. Het rapport verdwijnt bij herstart.

Controleer offline met python3 -B scripts/ahrma013_lab.py report RAPPORT.json.
Alle acht vensters en twee positieve controles op GPIO35 zijn vereist.
Herhaalde herkenbare tekst op een andere ingang is een aanwijzing voor een
retourpad. Stilte sluit verbindingen niet uit. De proef bewijst niets over
ROM-RX, BOOT of reset. Geen programmagegevens naar U6 sturen.

Alleen indien gewenst en toegestaan publiceert dezelfde opdracht met --publish
eenmalig via lokaal mosquitto_pub op EpicDrive/AHRMA_01BF0/U5toMQTT/listen013.
Dit vereist een werkende eigen publicatieconfiguratie op de Mac. Geen gebruik
van het abonnement van Gateway 1. Geen sleutels of wachtwoorden in de app.

Na afloop opnieuw wifi-MAC, de OMG-webinterface, v1.9.1, uptime en de
vooraf vastgelegde netwerkfuncties controleren. Een rapport met return_to
bewijst alleen de ingestelde bootkeuze. Controleer de feitelijke herstart
afzonderlijk. Laat de stabiliteitsmeting van Gateway 1 doorlopen.
