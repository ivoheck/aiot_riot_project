# Aufgabe 3c: Sensoren anderer Teams abfragen

1. Firmware auf dem eigenen Knoten starten und die IPv6-Adresse sowie das
   Interface der Zielgruppe erfragen. Nur Knoten verwenden, für die eine
   ausdrückliche Freigabe im Praktikum besteht.
2. Im seriellen Terminal den SAUL-Katalog der Zielgruppe anfordern:

   ```text
   coap get [fe80::1234:5678:9abc:def0%6]:5683 /saul
   ```

3. Die Antwort enthält je registriertem SAUL-Gerät Index, Namen, Klasse,
   Dimension und Messwerte. `scale` bedeutet: Messwert × 10^scale; `unit`
   kennzeichnet die Einheit. Ein `read_error` zeigt an, dass ein Gerät in
   diesem Moment nicht gelesen werden konnte.

Der Endpoint mit Zonen-ID und Port muss an die konkrete IPv6-Adresse und das
Interface des Praktikums angepasst werden. Der Server stellt den Katalog unter
`GET /saul` bereit.
