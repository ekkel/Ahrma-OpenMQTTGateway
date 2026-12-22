# Build 013 · tijdelijke proef voor Gateway 3

Status: lokale voorbereiding. Geen installatie of uitrol. De handmatige
workflow op ahrma-build-013 kiest alleen tests en de zelfstandige U5-app
migration013. De productiefirmware en de originele U6 blijven buiten deze build.
Doel is een eenmalige, omkeerbare overgang naar een luisterproef. Deze app
programmeert U6 niet en vervangt geen productiegateway.

## Vooraf beslissen

1. Gebruik uitsluitend de geïsoleerde proefopstelling met Gateway 3. Bevestig
   opnieuw sticker GWAH-1BF0, wifi-MAC 34:86:5D:22:1B:F0, U5 2.2 en U6 1.4.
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
4. Gebruik alleen een door de eigenaar beheerd, geautoriseerd OTA-kanaal in
   een afgeschermd lab. Geen productiedienst benaderen of gedeelde DNS-, NAT-
   of brokerinstellingen wijzigen. Geen verzoeken aan de BLE-updatefunctie.
   De eerdere proef met Gateway 2 is geen bewijs voor rechtstreekse installatie
   van 013. Geen updateverzoek, upload of OTA-server in het controlescript.

## Eenmalige overdracht, uitsluitend na toestemming

- Eerst zonder firmware een lokale simulatie met testdata beoordelen. Controleer
  bronidentiteit en leg een overdrachtslimiet van één app voor één apparaat vast.
  Bevestig dat de labcomputer de gateway rechtstreeks mag bereiken, dat de
  bestaande wifi actief blijft en dat de labomgeving geen andere apparaten bedient.
- De geautoriseerde Ahrma-service moet uitsluitend de gecontroleerde app leveren.
  De historische download gebruikte HTTP 200, application/octet-stream en
  Content-Length gelijk aan het exacte aantal bytes. Geen bestandssysteem,
  partities, bootloader, samengevoegde flash of U6-image. Schakel het aanbod
  na één overdracht uit, ruim vóór de terugkeer naar de originele app.
  Geen automatische herhaling bij een verbroken verbinding of onbekende status.
- Alleen een geverifieerde overgang naar de diagnose telt als installatie.
  De tijdelijke app controleert eigen basis-MAC, 16 MiB flash, twee verschillende
  OTA-slots van 0x640000 op 0x10000 en 0x650000 en twee herkenningspunten in de
  andere app op 0x70c en 0x749. Die kenmerken uit het referentiebeeld zijn
  geen cryptografisch identiteitsbewijs. IDF controleert het vorige image bij
  het instellen van de bootkeuze. Deze stap schrijft OTA-metadata.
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

Na afloop opnieuw wifi-MAC, originele webinterface, WiFi 2.2, BLE 1.4 en
ontvangst van sensoren controleren. Geen herhaald updateverzoek honoreren.
Controleer ook dat de stabiliteitsmeting van Gateway 1 geen statusgat heeft.
