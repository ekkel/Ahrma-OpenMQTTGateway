# Build 010 — U6 bijwerken via U5

Lokale ontwikkeling voor Gateway 1. De originele U6 en 009.1 bevatten geen
updater. Eerste installatie vereist daarom nog J7 en de CP2102 voor U6 en
app-only OTA voor U5. Pas uitvoeren na afzonderlijke toestemming en controle
van CI-resultaten, herstelbestanden, MAC, actieve partitie en bootloader.
Behoud beide partitietabellen en bootloaders. Geen actie op Gateway 2.

## Normaal bedrijf

U5 gebruikt de netwerkfirmware van 008 met de bestaande decoders. U6 gebruikt
de scanner met adaptief filter en BLE-led. Alleen de profielen
ahrma-v21-u5-network-010 en ahrma-v21-u6-scan-010 bevatten de updater.
De MAC-controle beperkt deze functie tot U5 34:86:5D:22:08:48 en
U6 78:E3:6D:5C:63:28. De applicatie-UART (115200, U5 TX16/RX35,
U6 TX19/RX18) blijft van de bestaande taken. Geen BOOT-, EN- of J7-sturing.
U6 gebruikt geen netwerk. Bij schrijven en wachten op activering stopt
doorsturen van advertenties tijdelijk. De scanner blijft actief, de ring
is begrensd en waarnemingen kunnen verloren gaan. Status en Hello gaan door.

## Vertrouwen en overdracht

Het lokale hulpmiddel scripts/ahrma010.py gebruikt curl met Digest en
~/.config/ahrma/gateway.netrc voor POST /u6-update. Geen redirect of proxy.
Alleen in het vertrouwde labnetwerk. HTTP biedt geen vertrouwelijkheid of
betrouwbaar bewijs van de gerapporteerde apparaatstatus. Geen MQTT-opdrachten.
Een uitgeschakelde WebUI-beveiliging blokkeert de route. De server verwerkt
de HTTP-body vóór de handler. De bloklimiet beschermt de UART, geen garantie
tegen netwerkoverbelasting. Geen gelijktijdige U5-update of tweede client.

De aparte lokale P-256-sleutel ~/.config/ahrma/u6-g1-010.pem hoort uitsluitend
op de beheercomputer en in een beveiligde reservekopie. Alleen de publieke
sleutel staat in u6/src/UpdateKey010.h. Sleutelverlies vergt fysieke toegang
of een eerder geautoriseerde sleutelwissel. Geen privésleutel in CI.
De operator controleert de herkomst en onafhankelijke SHA-256 van het
U6-appbestand vóór ondertekening. Het script weigert verkeerde chip, rol,
flashgrootte, publieke sleutel en ongeldige ingebedde hash. Geen algemeen
downgradeverbod, een beheerder kan bewust een oudere compatibele app kiezen.
Dit is applicatiecontrole, geen Secure Boot.

Protocol V1 met COBS en CRC32, types 0xb0 en 0xb1, sessie van U6 en
request-ID van U5. Query is één nulbyte. Andere opdrachten gebruiken een
opcode, 16 bytes nonce en 4 bytes little-endian lengte of offset. Begin,
Activate en Restore bevatten ook de SHA-256 van de volledige bin en een
DER-signatuur over de nulafgesloten domeinnaam AHRMA-G1-U6-OTA-V1 plus
de eerste 53 opdrachtbytes. U6 verifieert met mbedTLS. Elke opdracht heeft
een eigen opcode. De nonce verandert na afbreken, timeout en herstart.
Data bevat maximaal 496 bytes. Blokken op volgorde, duplicaten alleen
bytegelijk. Een foutieve of onbevestigde opdracht kan opnieuw worden
aangeboden, behalve activering en herstel. Na 60 s zonder voortgang of
na stroomuitval opnieuw beginnen. Bij een korte onderbreking hervat stage
met dezelfde hash vanaf de door U6 bevestigde offset.

De bestaande partitie blijft geselecteerd tijdens schrijven en verificatie.
U6 schrijft uitsluitend naar de andere 0x330000-byte app (0x10000 of
0x340000), controleert het ESP-image met esp_ota_end en leest voor SHA-256
alle opgegeven bytes terug. De vorige inhoud van het inactieve slot verdwijnt
bij een nieuwe overdracht. Een apart getekend Activate selecteert de app.
Restore selecteert alleen een al aanwezige compatibele app waarvan de bytes
overeenkomen met het opgegeven bestand. Geen herstel van een overschreven
slot zonder het bestand opnieuw over te dragen.

## Bediening na vrijgave

Gebruik Python 3, OpenSSL en curl. Onderstaande opdrachten zijn losse
handelingen. Inspect is offline. Status is alleen-lezen. Stage schrijft
flash. Activate en restore wijzigen de bootkeuze en herstarten U6.
Gebruik het juiste image en de onafhankelijke hash per handeling.

```sh
python3 scripts/ahrma010.py inspect "$IMAGE"
python3 scripts/ahrma010.py status
python3 scripts/ahrma010.py stage "$IMAGE" --sha256 "$SHA256"
python3 scripts/ahrma010.py activate "$IMAGE" --sha256 "$SHA256"
```

Afbreken vóór activatie met `python3 scripts/ahrma010.py cancel`.
Terug naar de nog aanwezige vorige compatibele app met
`python3 scripts/ahrma010.py restore "$PREVIOUS" --sha256 "$OLD_SHA256"`.
Na een onduidelijk antwoord eerst status, actieve slot, ELF-hash, MQTT en
BLE controleren. De client controleert na activatie op een gewijzigd slot,
het verwachte ELF en idle. Onderbreek de voeding niet tijdens het schrijven.

EpicDrive/AHRMA_08048/U6toMQTT/update toont op beantwoorde verzoeken
de fase, draaiende slot, offset, code en laatste fout. Best effort, geen
bevestiging van ontvangst. Numerieke codes volgen Code in Update010.h
vanaf nul. Zonder verzoek kan de laatste MQTT-stand verouderd zijn.
Controleer ook U6toMQTT/status en de daadwerkelijke sensorberichten.

## Herstel en beperkingen

Voor bootselectie schrijft U6 een klein proefrecord (NVS ahrma010/trial)
met beide app-adressen en ELF-identiteiten. Geen NVS-formattering. Bij
proefstart wordt het record bijgewerkt. Na 15 s werkende scan en UART-peer
accepteert de app de proef en wist het record. Zonder geslaagde proef
binnen 90 s of bij een volgende start tijdens de proef probeert de applicatie
de vastgelegde vorige app opnieuw te selecteren. Ook bij uitval van U5 kan
de proef daardoor mislukken. Locked betekent geen verdere flash-opdrachten.
Controleer dan NVS, partitietabel en bootstatus via de seriële herstelroute.
Een crash vóór de eigen herstelcode of een vastgelopen CPU kan fysieke
toegang vereisen. Native rollback hangt van de aanwezige bootloader af.
Zie [Espressif OTA](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/system/ota.html).

## Acceptatieplan

1. Handmatige CI na toestemming. Controleer alle bestaande suites, nieuwe
   protocol- en clienttests, rol, ELF, NVS-wrapper, hashes en partities.
2. Eerste paar via J7 en U5 OTA na toestemming. Controleer U6-sessie,
   scanner, LED's, MQTT, JUMBO en een beschikbare andere BLE-sensor.
3. Met een tweede herkenbaar compatibel image op de testgateway beginnen.
   Controleer verkeerde sleutel, ongeldige nonce, corrupt blok, duplicaat,
   verkeerde offset, hervatting, cancel, timeout en foute eindhash. Bij
   iedere negatieve test moet het actieve slot behouden blijven.
4. Afzonderlijke activatie, proefstart, app-wissel, uitval U5 tijdens proef
   en ondertekend herstel oefenen met seriële reddingsmogelijkheid.
   Tot die praktijktests is dit geen gevalideerde productie-update.

## 010.1 — herkenbare U6-proef voor Gateway 1

De handmatige workflow op ahrma-build-010 kiest voor U6 het profiel
ahrma-v21-u6-scan-010-1. Het bestaande 010-profiel blijft beschikbaar.
U5 blijft op 57d1a33. De enige nieuwe U6-functie is een eenmalig signaal
op de bestaande blauwe BLE-led. Bij actieve scanner, UART-peer, idle en
foutcode nul volgt 200 ms donker en driemaal 200 ms aan en 200 ms uit.
Bij de eerste draadloze start volgt dit na acceptatie van de proefstart.
Bij verlies van de voorwaarden krijgt de gewone indicatie direct voorrang.
Het signaal herhaalt niet na een herverbinding. Geen blokkerende wachttijd.

Na aparte toestemming voor CI de volledige app-hash en ELF-hash bewaren.
Het offline inspect-commando toont tevens de verwachte build-waarde voor
EpicDrive/AHRMA_08048/U6toMQTT/status. Controleer vóór overdracht de actieve
010 op app0 en het herstelbestand. Alleen na afzonderlijke installatieopdracht
stage en activate uitvoeren met het gecontroleerde U6-bestand.
Bij verified moet app0 nog actief zijn. Na activatie verwacht je een nieuwe
U6-sessie, slot 1, online, de nieuwe build-waarde, de volledige ELF-hash via
status, idle zonder fout en opnieuw BLE-berichten. Controleer dat U5 niet
herstart. De led alleen is geen bewijs van een geslaagde update.
Bij afwijkingen eerst de status en het actieve slot vaststellen.
Behoud app0 voor eventueel ondertekend herstel zoals hierboven beschreven.
