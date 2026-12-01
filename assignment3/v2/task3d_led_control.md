# Aufgabe 3d: LED-Farbe eines anderen Teams setzen

Nur nach ausdrücklicher Freigabe der anderen Gruppe verwenden. Zuerst mit
`GET /saul` den Index eines Geräts der Klasse `actuator: RGB LED` ermitteln.
Anschließend die RGB-Kanäle im Bereich 0 bis 255 als PUT-Payload senden:

```text
coap put [fe80::1234:5678:9abc:def0%6]:5683 /led 2 255 0 0
```

In diesem Beispiel ist `2` der SAUL-Index der RGB-LED; die Farbe ist Rot
(Rot=255, Grün=0, Blau=0). Die Firmware weist einen Index ab, der nicht auf
einen als RGB-LED klassifizierten SAUL-Aktuator zeigt. Bei Erfolg antwortet der
Knoten mit CoAP `2.04 Changed`.

Endpoint und LED-Index müssen für den Zielknoten angepasst werden. Falls das
Board keinen SAUL-RGB-Aktuator registriert, ist diese Ressource nicht nutzbar.
