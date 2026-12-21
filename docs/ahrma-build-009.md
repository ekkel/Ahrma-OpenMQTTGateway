# Build 009 Hardware Discovery

Tijdelijk meetpaar voor Gateway 1 V2.1, gebaseerd op aba1c84. De aparte
profielen ahrma-v21-u5-discovery-009 en ahrma-v21-u6-discovery-009 vervangen
de normale sensortaken. De normale profielen blijven beschikbaar. Tijdens de
diagnose worden geen BLE-waarnemingen geleverd. Geen U6-update via U5.

## Meetprincipe

U5 behoudt netwerk, MQTT en eigen OTA. Alleen bij een geldige lokale rol,
na 15 s uptime, MQTT-verbinding en twee opeenvolgende U6-bakens van dezelfde
sessie wordt de bestaande UART2 TX16 naast RX35 ingeschakeld. U6 gebruikt
UART1 TX19 en RX18. Beide profielen controleren de vaste Gateway 1-identiteit
en de rollenlijst. COBS, CRC, type, rol, sessie en volgnummers zijn controles
op verwisseling en transmissiefouten, geen cryptografische authenticatie.
Er is geen MQTT-opdracht om pinnen aan te sturen.

U6 schakelt J7 RXD (GPIO3) en TXD (GPIO1) na de handshake naar digitale
ingangen. De normale bootuitvoer op TXD kan vóór de proef nog plaatsvinden.
Telkens één ingang krijgt een zwakke interne pull-up of pull-down. De andere
blijft zwevend. Per lijn 16 stappen, laagste bit eerst, met respectievelijk
0x59A6 en 0x96A5. Na 6 ms controleert U6 het eigen niveau. U5 leest GPIO
4, 32, 33, 34, 36 en 39 driemaal met circa 2 ms ertussen en bevestigt de stap.
Een onjuist lokaal niveau, communicatiefout of ontbrekende bevestiging breekt
de meting af. U6 hanteert 250 ms softwaretime-out per stap en maakt beide
ingangen na iedere stap weer zwevend. U5 verwerpt een onvolledige reeks.
Geen hardwarematige tijdgarantie bij vastlopende CPU. Eén reeks per U6-boot.
BOOT, EN, strap-pinnen, flash, Ethernet en leds zijn geen meetpinnen.
Geen uitspraak over de toestand van onbekende schakelingen op andere revisies.

## Rapportage

Abonneer vooraf op EpicDrive/AHRMA_08048/U5toMQTT/hardware.
U5 publiceert de toestand bij wijzigingen en herhaalt de laatste stand om de
30 s. Een zeer korte tussenstand kan worden overgeslagen. Alleen complete
met 32 stappen en het afsluitende U6-bericht is een geldige matrix.
Bij aborted geeft detail de fout en steps de laatst bemonsterde voortgang.
Bij een herstart van alleen U5 is de vorige matrix verloren.

Kolommen volgen u5_gpio. Elke rij u6_gpio3 of u6_gpio1 bevat het verwachte
pattern, de gemeten bitreeksen observed, verschillen tussen deelmetingen
unstable_bits en per kolom result. Alle bitreeksen zijn decimale integers.
candidate of inverse_candidate vereist verificatie op een spanningsloze
print. high, low, unstable en inconclusive sluiten een verbinding via
weerstanden, buffers of een schakelaar niet uit. GPIO34/36/39 zijn alleen
ingangen en kunnen geen U6 RXD aansturen. Ook een positieve match bewijst
geen toegang tot de ROM. BOOT en EN afzonderlijk nagaan met schema of meter.

## Voorwaarden voor een latere proef

1. Eerst GitHub Actions en inspectie van beide images, rol, partities en
   NVS-wrapper. Alleen na afzonderlijke toestemming op een open Gateway 1
   met bewezen herstelmogelijkheid via J5/J6 en J7/J8. Controleer vooraf
   of de meetpinnen vrij zijn van externe apparatuur en onbekende belasting.
2. Eerst U6 app-only via J7, vervolgens spanningsloos maken en de CP2102
   helemaal losnemen. J6 en J8 open. U5 daarna app-only via eigen OTA.
   De meting start automatisch als beide diagnoseprofielen actief zijn.
   Geen adapter, jumper of meetinstrument aan J7 tijdens de meting.
3. Bij een afwijking stoppen, geen actieve GPIO-proeven toevoegen. Na afloop
   U5 terug naar aba1c84 en U6 via J7 terug naar d178ae7 met afzonderlijke
   toestemming. Behoud bestaande bootloaders, NVS en partitietabellen.
   Verifieer U6-sessie, MQTT en BLE-ontvangst. Gateway 2 valt buiten de proef.
