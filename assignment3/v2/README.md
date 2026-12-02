# IoT-CoAP-Firmware (Aufgabe 3)

Die Dateien sind nach Aufgabenteil getrennt:

- `task3a_coap_shell.c`: manuelle CoAP-GET-, POST- und PUT-Anfragen über die
  serielle Shell. Bei einer Block2-Antwort fordert der Client Folgeblöcke
  automatisch an.
- `task3b_saul_coap.c`: `GET /saul` für SAUL-Messwerte und `PUT /led` für
  SAUL-RGB-LEDs. Die Sensorliste wird als CoAP-Block2-Antwort übertragen,
  falls sie nicht in ein einzelnes CoAP-Paket passt.
- `task3c_sensor_readout.md` und `task3d_led_control.md`: Beispiele für die
  Abfragen und Änderungen an freigegebenen Team-Knoten.
- `main.c`: registriert Ressourcen und Shell-Befehl.

Mit installiertem RIOT-Checkout im erwarteten Verzeichnis `../RIOT` kann die
Anwendung aus diesem Ordner gebaut werden:

```text
make BOARD=<riot-board>
```

Falls RIOT an einem anderen Ort liegt, den Pfad explizit setzen:

```text
make BOARD=<riot-board> RIOTBASE=<pfad-zum-riot-checkout>
```

Die Beispiel-IPv6-Adressen und Zonen-IDs in den Aufgaben-Dateien sind zu
ersetzen. CoAP-Zugriffe auf andere Knoten nur mit deren ausdrücklicher
Freigabe durchführen.

Für den SAUL-Schreibhandler lautet der Shell-Befehl beispielsweise:

```text
coap put [fe80::a4cd:e975:33b9:b624%7]:5683 /saul write 16 0 0 0
```

`write` ist hier Teil der Payload. Die Werte nach dem Index werden als RGB
interpretiert, wenn der ausgewählte SAUL-Eintrag als RGB-LED registriert ist.
