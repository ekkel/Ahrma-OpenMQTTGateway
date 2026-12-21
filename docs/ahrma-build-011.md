# Build 011 — gecontroleerde terugval van U6

Alleen voor Gateway 1, uitsluitend als negatieve proef. Geen uitrol.
Basis U5 010 (57d1a33), U6 010.1 (bbf3620, tag ahrma-build-010.1).
De proef toetst de applicatietime-out bij een geldige, opstartbare app.
Een beschadigd image, uitval vóór de herstelcode, stroomuitval en native
bootloader-rollback vallen buiten deze proef.

## Voorbereiding

- Alleen na toestemming de handmatige CI op ahrma-build-011 starten.
  De matrix bevat U6 en tests. Controleer het profiel
  ahrma-v21-u6-rollback-test-011, marker AHRMA-G1-ROLLBACK-TEST-011,
  publieke sleutel, NVS-wrapper, hashes en partities. Gebruik alleen de app.
- Controleer de lokale herstelbestanden voor 010 en 010.1 en houd J7/J8
  en CP2102 beschikbaar, losgekoppeld. Geen andere updates of resets.
- Praktijkproef vereist afzonderlijke toestemming. Controleer vooraf naam,
  MAC, U5-uptime, MQTT, BLE en een stabiele U6-sessie. Alleen doorgaan
  vanuit idle op app1 met de volledige ELF-hash van 010.1
  880ab695eb48c24a967a6ede384539e84d58bdfc6a5ffe3310f17e5a4c9b5402.
  App0 bevat naar verwachting 010 en wordt bij stage overschreven.
- Gebruik uitsluitend de nieuwe client. Bij stage en activate zijn zowel
  de onafhankelijke SHA-256 als --rollback-test-011 vereist. Gebruik
  nooit restore met de proefversie. De clientcontrole geldt lokaal,
  de al geïnstalleerde 010.1 kent de testmarkering nog niet.

## Bewijs en stopcriteria

Neem uitsluitend live MQTT op onder EpicDrive/AHRMA_08048/ voor
U6toMQTT/update, U6toMQTT/status, U5toMQTT/performance, SYStoMQTT,
LWT en BTtoMQTT/#. Leg tijd, actieve slot, sessie, build, foutcodes en
ontvangst vast. Statusverzoeken van de client voeden update-telemetrie.

1. Na stage is alle data verified en blijft app1 actief. Bij afwijking
   geen activatie. De transfer vervalt na 60 s inactiviteit.
2. Na activate verwacht je restarting en daarna trial op app0 met een
   nieuwe sessie en de ELF van de testapp. Alleen in Trial wordt het
   gezondheidssignaal op false gezet. UART en scanner blijven draaien.
   Verwacht code 0 en last 17 (health). Geen handmatige reset.
3. De bestaande herstelcode moet rond 90 s uptime van de testapp app1
   selecteren en U6 opnieuw starten. De client verlangt minstens 75 s
   tussen de eerste en laatste proefwaarneming bij een pollinterval van
   4 s. Een te vroege terugkeer is onvoldoende bewijs voor de time-out.
4. Vereist zijn idle, app1, last 18 (reverted), oorspronkelijke volledige
   ELF en opnieuw een nieuwe sessie. Controleer MQTT-build
   880ab695eb48c24a967a6ede384539e84d58bdfc en minstens 60 s stabiele
   sensorpublicaties zonder U5-reset of nieuwe UART-fouten.
   De drie flitsen zijn geen criterium. 010.1 toont ze alleen bij last ok.
5. Bij locked, onverwachte app, time-out of ontbrekende bevestiging stoppen.
   Eerst status en logs veiligstellen. Niet blind herhalen of herstarten.
   Serieel herstel alleen na aparte toestemming en controle van de bootkeuze.
   Na succes staat de testapp nog in app0. Niet als reserve activeren.
   Plan daarna een normale, afzonderlijk goedgekeurde update voor dat slot.
