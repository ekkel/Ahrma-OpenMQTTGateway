# Build 017 · Gateway 3, U5 met lokale BLE en originele U6

Ontwikkelbranch ahrma-build-017 vanaf 00efc87. De U5-netwerkcode van 699475a (012) is aanwezig in deze bronboom. Het profiel ahrma-v21-u5-hybrid-017 activeert deze gedeelde functies met de scanner van 016. U5 gebruikt NimBLE 2.5.0 en de geïndexeerde Theengs 2.5.0. Het profiel verwacht de originele U6 1.4.

## Afbakening

- AHRMA_U5_SERVICES koppelt in main.cpp de publicatiewachtrij, statistieken en wifi-led los van de keuze van BLE-radio. AHRMA_RECOVERY verzorgt herstel van wifi en MQTT, netwerkovergangen en opstartdiagnostiek. LAN8720 en Web-OTA blijven aanwezig. Een opgeslagen MQTT-naam heeft voorrang.
- GPIO13 volgt de wifi-verbinding van U5. De eFuse-controle geldt specifiek voor Gateway 3 en wordt gedeeld met de ACK-code. Bij actief Ethernet kan wifi uitgaan. Controleer de led visueel, de aansluiting op deze print is nog niet bevestigd.
- U5 behoudt de BLE-radio en de volledige lokale EpicDrive- en Theengs-berichten. Een lokaal bericht telt voor het vijfsecondenfilter nadat de publicatiefunctie succes meldt. De originele UART-frames blijven op /U6toMQTT/frame beschikbaar bij ontbrekende overeenkomst. Zie ahrma-build-016.md voor ACK, batterij-indicatie, beperkingen en duplicaatregels.
- De eigen U6-scanner van 012, diens UART-updateprotocol en diagnostiek voor zijn ongeldige advertisements zijn uitgesloten. GPIO13 en de oorspronkelijke UART worden alleen voor de gecontroleerde identiteit vrijgegeven. De lijst van goedgekeurde U5/U6-paren van Build 012 blijft ongewijzigd.

## Geheugen en metingen

Build 016 meldde kort na opstart 41.120 bytes vrij. Daarom deelt de publicatiewachtrij maximaal 32 plaatsen over 10.240 bytes aan JSON inclusief afsluitende nulbytes. Niet-statusberichten laten 1.536 bytes vrij. Metadata en tijdelijke buffers kosten extra RAM. Grote berichten kunnen de bytegrens eerder bereiken dan de plaatslimiet. Dit is een ontwerpkeuze die nog moet worden gemeten. Bij mislukte allocatie meldt de firmware een fout via serial en worden berichten geweigerd.

- /SYStoMQTT rapporteert onder andere freemem, eth, qdepth, qcap, qfailed en qble.
- /U5toMQTT/timing bevat qbytes_limit, qbytes_peak, qbytes_rejected, wifi_led_allowed, wifi_connected en eth_connected naast de tijdmetingen van 012.
- /U5toMQTT/performance geeft source u5, decoder_us, epic_direct, wait_ms, wait_max_ms en late_over_1s. Lokale waarnemingen ouder dan één seconde worden geteld en alsnog verwerkt om alarmen te behouden. scan_dropped, json_errors en publish_errors zijn cumulatief.
- /U6toMQTT/status bevat profiel G3-U5-017, ACK-, frame- en duplicatentellers. De bevestiging kan na alleen een U5-herstart uitblijven zolang U6 geen nieuw versieframe stuurt.

## Verificatie en herstel

Lokaal uitsluitend offline Python en tekstcontrole. Handmatige workflow na toestemming voor U5 en tests. Controleer de geïndexeerde decoder, de C++-tests voor herstel, wachtrij, opslag, ACK en filter, app-identiteit en SHA256SUMS. Geen U6-binary. Controleer voor een afzonderlijk goedgekeurde proef het MAC-adres en de beschikbare herstelapp.

Vergelijk na installatie het MQTT-topic met de opgeslagen naam, de fysieke leds met netwerkstatus, AH-rawdata en alarmen, MOKO met een actieve zender, en U6-fallbacks met lokale metingen. Controleer vrij geheugen, scanverlies en beide wachtrijlimieten onder belasting. Test koude start, MQTT-herstel, wifi-herstel en Ethernet met een actieve kabel afzonderlijk. Houd Gateway 1 buiten de proef. Geen automatische terugkeer. Herstel via app-only Web-OTA naar 016 zolang bereikbaar, anders kan seriële toegang nodig zijn.
