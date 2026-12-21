# Build 009.1 Hardware Discovery

Tijdelijke meetfirmware voor Gateway 1 V2.1. Branch `ahrma-build-009`,
profielen `ahrma-v21-u5-discovery-009-1` en `ahrma-v21-u6-discovery-009-1`.
De normale profielen blijven beschikbaar. Tijdens de diagnose ligt BLE stil.
De twee runs met ae10e0f stopten bij één ontvangen sample. De oorzaak is
onbekend. Het nieuwe pakket D91 (20 bytes) wordt alleen tussen twee 009.1
profielen geaccepteerd. Een gemengd paar start geen proef.

## Grenzen en volgorde

Na afzonderlijke toestemming en controle van de CI-images, partities,
NVS-wrapper en herstelmogelijkheid via J5/J6 en J7/J8 eerst U6 app-only
via J7. Daarna spanningsloos, adapter volledig los, J6 en J8 open.
Geen meetinstrumenten of externe belastingen op de meetlijnen.
Daarna U5 app-only OTA. Abonneer vooraf op
`EpicDrive/AHRMA_08048/U5toMQTT/hardware`. Geen MQTT-stuurcommando.

Beide chips controleren de vaste MAC en rol van Gateway 1. Na 15 s uptime,
MQTT en twee opeenvolgende bakens opent U5 TX16 naast RX35. U6 gebruikt
TX19 en RX18. COBS, CRC, rol, sessie en volgnummer bewaken de overdracht.
Dit is geen cryptografische authenticatie. Eén reeks per U6-boot. Geen
actieve GPIO-uitgang op de meetlijnen. BOOT, EN, flash, strapping, Ethernet
en leds worden niet getest. De normale bootuitvoer kan vóór de proef op
GPIO1 verschijnen. Geen hardwaregarantie bij vastlopende CPU.

## Tien controles en interpretatie

1. U6 GPIO3 (J7 RXD) krijgt patroon 0x59A6, laagste bit eerst.
   Index 0 is laag, index 1 hoog. Na 6 ms controleert U6 het eigen niveau.
2. U6 GPIO1 (J7 TXD) krijgt 0x96A5. Alleen een lokale afwijking vóór het
   versturen van een sample mag één lijn overslaan. U6 configureert beide
   pinnen opnieuw als zwevende ingangen en wacht op een Resume van U5.
   Een geslaagde GPIO-configuratie bewijst geen elektrische isolatie.
3. Tijdens drie pings lezen beide chips de ruststand. Bit i van idle is
   de eerste waarde van pin i. Changed markeert verschillen met die waarde.
   Volgorde U5 [4,32,33,34,36,39], U6 [3,1]. Zwevend is geen vaste referentie.
4. Per stap één zwakke interne pull-up of pull-down, de andere pin zweeft.
   U6 bewaakt het niveau tot de ACK, geeft beide ingangen na iedere stap
   vrij en wacht 8 ms. De softwarelimiet per uitwisseling is 250 ms.
5. U5 leest alle zes ingangen driemaal met circa 2 ms ertussen. Twee
   bronlijnen geven 12 combinaties. Observed bevat de eerste lezingen,
   unstable_bits de verschillen binnen een stap. Alleen de laagste count
   bits zijn geldig. Een candidate of inverse_candidate vereist verificatie
   op een spanningsloze print. High, low of inconclusive sluit bedrading
   via buffers niet uit. GPIO34/36/39 zijn alleen ingangen.
6. Start tot eerste ping op U5, drie ping/pong-retourtijden op U6 en
   maximale sample-ACK-tijd in ms. Het volgende frame draagt de vorige
   retourtijd. Alleen bevestigde waarden tellen. Inclusief softwaretijd.
7. Twee volledige passages van 16 stappen per lijn, maximaal 64 samples.
   Verschil binnen een stap geeft unstable, tussen passages not_repeatable.
   Zonder twee volledige passages geen kandidaat voor die lijn.
8. Level_mismatch geeft de gevraagde en gemeten waarde. Local 2 betekent
   onbekend. Level_changed, pull_setup, release, settle_timeout, ack_timeout,
   UART-, protocol- of netwerkfouten stoppen de reeks. Bij wegvallen van
   de verbinding kan alleen een lokale timeout zichtbaar zijn. Geen retry
   van een belaste lijn. Bij abort geldt geen matrix als bevestigd.
9. Groepeer MQTT op run en page. De eindrapportage bevat zes pagina's,
   0 samenvatting, 1 ruststanden, 2 UART, 3 GPIO3, 4 GPIO1, 5 updatecheck.
   Herhaling na circa 30 s. Waiting heeft één pagina. Complete vereist Done
   en 64 samples. Partial vereist Done met overgeslagen lijn(en). Aborted
   bewaart de ruwe voortgang. Report_overflow is geen geldige pagina.
   U5 bewaart alleen in RAM. Een U5-herstart wist de resultaten.
10. U6 inspecteert de draaiende app en de andere OTA-partitie uitsluitend
    lezend. Masker bit 0 staat voor 0x10000 en bit 1 voor 0x340000, elk
    0x330000 bytes. Masker 3 en werkende UART bewijzen geen updatepad.
    De applicatie-UART is geen aangetoonde ROM-verbinding. Een toekomstige
    UART-updater vereist aparte firmware, imagecontrole en herstelstrategie.
    Geen flashproef, reset of bootselectie. BOOT en EN apart verifiëren.

Na afloop alleen met toestemming terug naar U5 aba1c84 en U6 d178ae7.
Behoud bootloaders, NVS en partitietabellen. Controleer sessie, MQTT en BLE.
Gateway 2 blijft buiten de proef.
