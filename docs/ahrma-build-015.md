# Build 015 · Passieve opstartmeting op Gateway 3

Basis 29bbb09. Alleen U5, profiel ahrma-v21-u5-listen-015. Geen opdrachten aan U6, geen gestuurde BOOT- of RESET-lijnen. De zeven ingangen hebben geen interne pull-up of pull-down. De fysieke bestemming van de signalen is onbekend.

## Meetplan

Na controle van apparaat, flashindeling en SHA-256 van de bestaande OMG v1.9.1-app wordt die app als volgende opstartpartitie ingesteld en teruggelezen. Pas daarna start de meting. Bij een mislukte controle blijft de diagnose uit en is automatisch herstel niet gegarandeerd.

- De eerste vijf seconden vóór wifi bemonstert U5 GPIO35, 34, 36, 39, 4, 32 en 33 kort na elkaar in dezelfde lus. Het rapport bevat de starttijd in ms sinds U5-start, duur, aantal monsters, hoge niveaus, wisselingen en het eerste gewijzigde monster (vanaf 1, nul bij geen wisseling). Korte pulsen kunnen ontbreken.
- UART2 luistert gelijktijdig op GPIO35 met 115200 8N1. Dit eerste venster van 30 seconden omvat de vijf seconden. Daarna volgen de zes overige ingangen en een tweede ronde, telkens 250 ms insteltijd en 30 seconden ontvangst. Alleen de geselecteerde ingang wordt als UART gedecodeerd.
- u5_reset is de lokale ESP-resetreden. rst, boot en download tellen respectievelijk rst:0x, boot:0x en waiting for download in ontvangen bytes. Een tekstfragment of onderbreking bewijst geen U6-reset. Vergelijk met versieframes, UART-fouten en tweede ronde. Geen ruwe inhoud opgeslagen.

## Verificatie en herstel

Alleen handmatige GitHub Actions op ahrma-build-015 voor U5 en tests. Controleer manifest, app en retourversie vooraf. Installatie afzonderlijk autoriseren. Na installatie voeding aan laten. Na circa acht minuten GET op poort 8080, pad /listen015, lokaal opslaan. Controleer met python3 -B scripts/ahrma013_lab.py report rapport.json. Alleen de expliciete optie --publish stuurt het gecontroleerde rapport via de Mac naar MQTT. De firmware gebruikt HTTP zoals Build 014.

De timer en lus bewaken 900 seconden vanaf U5-start, onafhankelijk van wifi. Controleer vervolgens MQTT-identiteit, v1.9.1, uptime en BLE-verkeer. Een eerdere herstart na ingestelde terugkeer beëindigt de proef en wist de RAM-metingen. Web-OTA herstart U5 en garandeert geen koude start van U6. Geen conclusie over ontbrekende bedrading bij stilte. Voor bewijs van BOOT/EN is aanvullende hardware-informatie nodig.
