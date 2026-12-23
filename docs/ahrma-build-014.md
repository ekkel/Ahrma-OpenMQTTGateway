# Build 014 – passieve hardwarediagnose voor Gateway 3

Lokale ontwikkeling op ahrma-build-014 vanaf 316db5e. Geen hardwarevalidatie.
Het bestaande project migration013 gebruikt nu de omgeving ahrma-v21-u5-listen-014.
De handmatige workflow kiest op deze branch uitsluitend U5 en tests. De
oude rapporten en bestanden van 013.1 vereisen het controlescript uit 316db5e.

## Doel en grenzen

Bij 009.1 was maar één meetstap geldig. Bij 013.1 ontving GPIO35 versies en
sensorberichten, terwijl 34, 36 en 39 stil bleven. Daarom meet U5 nu ook
GPIO4, 32 en 33 uit de bestaande Discovery009-ingangslijst. Dit is een
passieve observatie van een draaiende U6. De proef herhaalt geen actieve
009.1-pulsen. Geen UART-TX, reset, bootselectie of wijziging van U6.

U5 gebruikt UART2 op 115200 8N1. De geselecteerde GPIO wordt als ingang
zonder interne pull-up of pull-down ingesteld. Na 15 seconden beginnen twee
rondes op 35, 34, 36, 39, 4, 32, 33. Elk venster heeft 250 ms insteltijd
en 30 seconden meting. Nominaal zijn alle resultaten na 438,5 seconden klaar.

- GPIO35 moet in beide rondes geldige versieframes 1.4 ontvangen zonder
  UART-events anders dan data. Controleer daarnaast sensorframes en bad_sums
  (herkende framekandidaten met ongeldige controlesom).
- samples, high en changes tellen softwarematige steekproeven, hoge niveaus
  en waargenomen niveauwisselingen. De lus wacht circa 2 ms per iteratie.
  Korte pulsen kunnen worden gemist. Zwevende ingangen kunnen ruis geven.
- max_gap_ms is de langste waargenomen tijd zonder data bij het uitlezen
  van de UART-buffer, inclusief begin en einde. Dit is geen bitmeting.
- repeated_activity betekent in beide rondes bytes of niveauwisselingen.
  candidates vereist aanvullend een geldige referentie en herhaalde AH- en
  manufacturer-tekst in beide rondes zonder UART-events op die ingang.
  Ook een kandidaat bewijst geen elektrische verbinding met UART0.
  Stilte sluit bedrading niet uit. De bereikbaarheid van BOOT en EN blijft open.

## Controle bij een later goedgekeurde proef

1. Controleer identiteit GWAH-1BF0, U5 34:86:5D:22:1B:F0 en het werkende
   OMG-profiel esp32dev-ble-datatest v1.9.1. De exacte app van 1747664 bytes
   moet overeenkomen met de SHA-256 uit Build 013.1. Controleer offline met
   `python3 -B scripts/ahrma013_lab.py reference BESTAND`.
2. Controleer beide Actions-jobs en uitsluitend firmware.bin en manifest.json
   via `python3 -B scripts/ahrma013_lab.py verify MAP --commit VOLLEDIGE_COMMIT --sha256 CI_HASH`.
   Alleen app-only Web-OTA met afzonderlijke toestemming en herstelmogelijkheid.
   Houd het testnetwerk afgeschermd. De diagnosepagina is alleen-lezen zonder login.
3. Na MAC-, flash-, partitie- en hashcontrole stelt U5 de andere app in als
   volgende bootkeuze en leest die keuze terug. Alleen bij succes starten de
   diagnose en de terugkeertimer. Een fout vóór het vastleggen van de bootkeuze
   kan fysiek herstel vereisen. Geen automatische nieuwe installatie.
4. Lees GET /listen014 op poort 8080 van het bevestigde apparaat na circa
   acht en veertien minuten. Bewaar JSON buiten Git en controleer met
   `python3 -B scripts/ahrma013_lab.py report RAPPORT.json`.
   Bij een meetfout blijft de foutregel beschikbaar, maar is de serie onvolledig.
   De tijdelijke U5-app publiceert zelf geen MQTT. De optionele, handmatige
   rapportpublicatie gebruikt epicdrive/AHRMA-01B0F/U5toMQTT/listen014.
5. Na 900 seconden uptime vraagt een ESP-timer een herstart aan. De bestaande
   lus bewaakt dezelfde grens als terugval. Beide werken onafhankelijk van
   wifi na bevestiging van de bootkeuze. Geen garantie bij volledige vastloper.
   Controleer na afloop MAC, uptime, v1.9.1, Web-OTA, logniveau en verse
   BLE- en AH-berichten op MQTT. De RAM-rapporten verdwijnen bij herstart.
