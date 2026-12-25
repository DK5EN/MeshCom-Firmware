# Marktanalyse: Meshtastic und MeshCore gegen MeshCom

**MeshCom muss nicht beide nachbauen. Sein Platz ist das offene Amateurfunk-Netz mit Rufzeichen und Klartext, das beide anderen nur am Rand bedienen. Bei Kanallast, Zustellstatus und Update-Disziplin haben die anderen dagegen Vorsprung, den wir aufholen sollten.**

Stand: 04.11.2026. Die Begründungen in der Spalte "Warum" sind ein Vorschlag von DK5EN zur Diskussion, keine Teamposition. Quellen und Versionsstände stehen am Ende.

## Kernfakten

- **Amateurfunk ist unser Unterschied:** Meshtastic hat einen Modus für Lizenzierte, aber getrennt vom übrigen Netz und die neuen Amateurfunk-Bänder nur in der Alpha 2.8. MeshCore hat keinen Amateurfunk-Modus und kein Rufzeichenfeld.
- **Beide lernen für Direktnachrichten einen Weg:** erst Flut, dann Pfad, beim letzten Versuch wieder Flut. MeshCom flutet jede PN und jede Quittung.
- **Rollen sind der stärkste Kapazitätshebel:** Bei MeshCore leiten Endgeräte nicht weiter. Bei MeshCom und im Standard von Meshtastic tun sie es.
- **Bei Stau drosselt Meshtastic zuerst Metadaten, nicht Text:** Telemetrie ist aus, Position wird Opt-in, Intervalle und Hops skalieren mit der Last.
- **Eine formale End-of-Life-Regel wurde bei keinem der beiden gefunden:** Meshtastic sperrt über die Apps und ab 2.8 auf der Luft, MeshCore setzt auf Absprachen in der Region.
- **Schneller Zulauf hat anderswo Netze zersplittert:** nach Preset, Frequenz und inzwischen Protokoll. Mehr dazu unter "Was bei schnellem Wachstum passiert ist".

## Vergleich

Spalte MeshCom: unsere Firmware am 04.11.2026. Meshtastic: stabil 2.7.26, neu 2.8.2 Alpha. MeshCore: v1.18.0.

| Thema             | MeshCom                                                                         | Meshtastic                                                                            | MeshCore                                       | Warum wir anders sind, und ob das so bleiben soll                                 |
| ----------------- | ------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- | ---------------------------------------------- | --------------------------------------------------------------------------------- |
| Rundsprüche       | Flut, Abbruch beim Mithören einer Weiterleitung (`--nbrrelay`)                  | Verwaltete Flut mit Mithören                                                          | Flut nur über Repeater                         | Einfach und robust. Offen: Rollen im HEY, siehe Roadmap                           |
| Hops              | Text 4, Position 2, Obergrenze 7                                                | Standard 3, maximal 7                                                                 | bis 64                                         | Mehr Hops kosten Kanal. Der Wunsch nach mehr als 4 Hops gilt nur für gezielte PNs |
| Direktnachrichten | Flut, Wiederholung bis 3 x 40 s                                                 | Next-Hop seit 2.6                                                                     | Quellroute                                     | **Rückstand.** Kein Grund außer Historie, der Pfad steht schon im Frame           |
| Wer leitet weiter | Jeder außer `--mesh off`                                                        | Client nur wenn sonst keiner, Router immer                                            | Nur Repeater und Room Server                   | **Offene Entscheidung.** Wichtig für dichte Städte                                |
| Kanalprofil       | Eine Einstellung, SF11/BW250, Länderprofile weichen ab                          | Mehrere Presets, Empfehlung zum Wechsel ab etwa 60 Knoten                             | Vorschläge je Region, schmal                   | Alle hören alle. Preis: feste Kapazität, siehe Multi-SF                           |
| Lastregeln        | Slot-Pool mit Verfall je Priorität, keine Drossel nach Kanalauslastung gefunden | Grenzen bei 25 und 40 %, Intervalle ab 40 Knoten skaliert, Limit je Sender als Opt-in | 50 % Airtime-Budget, Regeln durch Betreiber    | **Rückstand.** Rate Limits je Knoten und Nachrichtentyp sind vorgeschlagen        |
| Zustellstatus     | Text-Rückkanal, `0x41` für Server und Empfänger, kein "auf der Luft"            | Fünf Stufen in der Android-App                                                        | Quittungs-Tag im Companion-Protokoll           | **Rückstand.** Echte Statusmeldungen sind vorgeschlagen                           |
| Store and Forward | Store-Knoten mit `mbox` und `sto`, standardmäßig aus; Server-Teil fehlt         | Modul nur ESP32 mit PSRAM                                                             | Room Server                                    | Für EMCOMM wichtig. Vorteil, sobald der Server mitmacht                           |
| Verschlüsselung   | Keine, Klartext                                                                 | Standard, im Lizenz-Modus aus                                                         | Immer                                          | **Bewusst so.** Amateurfunk verlangt offene Inhalte                               |
| Absender-Nachweis | RM1 mit 64-Bit-HMAC nur für Fernwartung, Nachrichten ungezeichnet               | XEdDSA, 66 Byte; Standard signiert seit 2.8.2 nicht mehr                              | Nur Adverts signiert                           | Vorgeschlagen: Ed25519, Vertrauen von OM zu OM                                    |
| Fernwartung       | RM1 über LoRa, standardmäßig aus                                                | Bis zu 3 Admin-Schlüssel                                                              | Passwort, Standard ist `password`              | Tragbar. RM1 ist nicht schlechter als die anderen                                 |
| Internet          | Gateway zum zentralen Server, Teil des Konzepts                                 | MQTT optional, öffentlicher Broker nur Zero-Hop                                       | Keine MQTT-Funktion in der Firmware            | **Bewusst so,** Netz und Karte hängen am Server. Risiko: Ausfallsicherheit        |
| Firmware-Update   | Web Flasher, Auto Update ESP32 über WLAN mit Safeboot, nRF52 per BLE-DFU        | Web Flasher, BLE und WLAN aus der App                                                 | Web Flasher, Hotspot, Nordic DFU               | Selbstständiges Update ist ein **Vorsprung.** Fehlt: BLE aus der App              |
| Rollback          | Nein, ein App-Slot, kein automatischer Rückweg                                  | Nicht dokumentiert                                                                    | Nicht dokumentiert, optional OTAFIX-Bootloader | Auch die anderen haben es nicht                                                   |
| Mindestversion    | Frames unter 4.35 werden beim Dekodieren verworfen                              | App-Sperre, ab 2.8 auf der Luft                                                       | Keine, nur regionale Absprache                 | Vorschlag: 4.40a, siehe Roadmap                                                   |
| Release-Takt      | 20 Tags seit dem 02.10.2026 im Fork                                             | 19 Tags in 12 Monaten, 4 davon zurückgezogen                                          | 11 Versionen in 12 Monaten                     | **Der Fork ist zu schnell.** Takt ist vorgeschlagen                               |
| Governance        | Kleines Kernteam um icssw.org, MIT-Lizenz                                       | Meshtastic LLC mit Marke, Freiwillige                                                 | Fünf Kernleute, Markenstreit seit 04/2026      | Unser Vorteil: kein Markenstreit. Lücke: keine schriftlichen Regeln               |

## Was bei schnellem Wachstum passiert ist

Wichtig für die Frage USA und Japan. Die Belege sind überwiegend Berichte von Betreibern, keine kontrollierten Messungen.

- **Last kommt vor allem von Metadaten:** In Wellington lag LongFast in Spitzen über 65 % Kanalauslastung, überwiegend NodeInfo, Position und Telemetrie.
- **Neue Nutzer bleiben bei den Standardwerten:** Eine Änderung des Standards erreicht vorhandene Knoten nicht. Zwischen der ersten Erwägung bei Meshtastic und der Alpha lagen etwa 17 Monate.
- **Die Antworten zersplittern das Netz:** Lokale Netze trennen sich nach Preset, nach Frequenz und nach Protokoll. Philly Mesh hat am 02.09.2026 den Wechsel der Infrastruktur zu MeshCore angekündigt.
- **Die FCC-Frage ist offen:** 47 CFR 15.247 nennt 500 kHz Mindestbandbreite für digitale Modulation in 902 bis 928 MHz. Ob das hier gilt, ist umstritten, eine Aussage der FCC wurde nicht gefunden.
- **Für Lizenzierte kann anderes gelten:** Ob Part 97 auf 33 cm einen anderen Weg öffnet, braucht eine rechtliche Prüfung.
- **Abgeleitet für MeshCom:** Vor einer Öffnung für große Regionen sollten Rate Limits, Standardintervalle und Rollen stehen, weil sich Standards später kaum noch ändern lassen.

## Was wir übernehmen könnten

Das sind Kandidaten für die Diskussion, keine Empfehlung zur Reihenfolge.

- **Metadaten vor Text drosseln:** Verhalten von Meshtastic, passt zu den vorgeschlagenen Rate Limits.
- **Next-Hop vor Quellroute prüfen:** Kostet ein Feld statt eines ganzen Pfads pro Frame.
- **Rollen statt "jeder leitet weiter":** MeshCore zeigt den Hebel, Meshtastic den Schaden falsch gesetzter Rollen.
- **Stufen für Hardware:** Boards nach Unterstützungsstufe einteilen.
- **Nicht übernehmen:** Passwort-Standardwerte, geschlossene Apps, bezahlte Freischaltungen.

## Was nicht geprüft ist

- **Absolute Größen:** Die Kartenzähler von Meshtastic und MeshCore sind nicht vergleichbar und keine Nutzerzahlen. Eine Zeitreihe für das Wachstum in den USA wurde nicht gefunden.
- **Japan:** Der Text von ARIB T108 wurde nicht gelesen, die Werte stammen aus einem MeshCore-Issue. Der Stand der Community dort ist unbekannt. Regeln für Amateurfunk in Japan wurden nicht untersucht.
- **Zitate aus Blogs:** Teile von Blogs und Presse wurden über eine Zusammenfassung gelesen. Vor einem Zitat nach außen nachprüfen. Stichproben an den Quellen: `SECURITY.md`, Release 2.8.2, `airtime.h`, MeshCore-FAQ bestätigen die Aussagen.
- **MeshCom-Spalte:** Das Fehlen einer Drossel nach Kanalauslastung ist ein Suchergebnis im Code, kein Audit.
- **Rechtliches:** Nichts in diesem Papier ist eine rechtliche Bewertung.

## Quellen

Abgerufen für den Stand 04.11.2026. Versionsstände:

- Meshtastic stabil: **2.7.26** (24.06.2026). Neuester Build: **2.8.2 Alpha** (04.11.2026). meshtastic.org/docs zeigt standardmäßig schon "Version: 2.8", also Verhalten der Alpha. Der Quellcode wurde im Zweig `develop` gelesen und kann jedem Release voraus sein.
- MeshCore: **v1.18.0** (15.10.2026), Dokumentation und Quellcode im Zweig `main`.

### Routing

- <https://meshtastic.org/docs/overview/mesh-algo/>
- <https://meshtastic.org/docs/configuration/radio/lora/>
- <https://github.com/meshtastic/firmware/pull/10176>
- <https://github.com/meshtastic/firmware/blob/develop/src/mesh/Default.h>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/faq.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/packet_format.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/cli_commands.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/examples/simple_repeater/MyMesh.cpp>
- <https://github.com/meshcore-dev/MeshCore/blob/main/src/Mesh.cpp>
- <https://www.austinmesh.org/learn/meshcore-vs-meshtastic>
- <https://blog.meshcore.io/2026/04/17/default-scope>
- <https://meshtastic.org/docs/configuration/radio/device/>
- <https://meshtastic.org/blog/choosing-the-right-device-role/>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/companion_protocol.md>
- <https://blog.meshcore.io/2026/10/15/release-1-18-0>

### Kanalkapazität

- <https://meshtastic.org/docs/overview/radio-settings/>
- <https://meshtastic.org/docs/getting-started/joining-your-local-mesh/>
- <https://github.com/meshtastic/meshtastic/blob/master/docs/blocks/_lora-regions.mdx>
- <https://github.com/meshtastic/firmware/blob/develop/src/mesh/Default.h>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/radio_presets.md>
- <https://api.meshcore.nz/api/v1/config>
- <https://github.com/meshcore-dev/MeshCore/blob/main/platformio.ini>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/faq.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/src/Dispatcher.cpp>
- <https://github.com/meshcore-dev/MeshCore/blob/main/examples/simple_repeater/MyMesh.cpp>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/cli_commands.md>
- <https://meshtastic.org/docs/overview/mesh-algo/>
- <https://github.com/meshtastic/firmware/releases/tag/v2.8.2.d5f1619>
- <https://github.com/meshtastic/firmware/releases/tag/v2.8.1.8e6a88d>
- <https://github.com/meshtastic/firmware/blob/develop/src/airtime.h>
- <https://github.com/meshtastic/firmware/blob/develop/src/modules/NodeInfoModule.cpp>
- <https://github.com/meshtastic/firmware/blob/develop/src/mesh/MeshService.cpp>
- <https://github.com/meshtastic/firmware/blob/develop/src/modules/PositionModule.cpp>
- <https://github.com/meshtastic/firmware/blob/develop/src/mesh/NodeDB.cpp>
- <https://github.com/meshtastic/firmware/pull/9358>
- <https://www.austinmesh.org/learn/meshcore-vs-meshtastic>
- <https://github.com/meshtastic/firmware/releases/tag/v2.7.15.567b8ea>

### Nachrichten

- <https://meshtastic.org/docs/overview/mesh-algo/>
- <https://meshtastic.org/docs/getting-started/joining-your-local-mesh/>
- <https://meshtastic.org/docs/overview/encryption/>
- <https://github.com/meshtastic/meshtastic/blob/master/docs/about/overview/encryption/limitations.mdx>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/faq.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/cli_commands.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/payloads.md>
- <https://meshtastic.org/docs/faq/>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/companion_protocol.md>
- <https://meshtastic.org/docs/configuration/module/store-and-forward-module/>
- <https://github.com/meshtastic/protobufs/blob/master/meshtastic/mesh.proto>
- <https://github.com/meshcore-dev/MeshCore/blob/main/src/MeshCore.h>
- <https://github.com/meshcore-dev/MeshCore/blob/main/src/helpers/BaseChatMesh.h>
- <https://github.com/meshtastic/firmware/releases/tag/v2.7.15.567b8ea>

### Sicherheit

- <https://meshtastic.org/docs/overview/encryption/>
- <https://github.com/meshtastic/meshtastic/blob/master/docs/about/overview/encryption/limitations.mdx>
- <https://meshtastic.org/docs/configuration/radio/security/>
- <https://github.com/meshtastic/firmware/pull/12201>
- <https://github.com/meshtastic/firmware/pull/12191>
- <https://github.com/meshtastic/firmware/releases/tag/v2.8.2.d5f1619>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/faq.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/payloads.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/src/MeshCore.h>
- <https://github.com/meshcore-dev/MeshCore/blob/main/README.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/src/Mesh.cpp>
- <https://github.com/meshtastic/firmware/blob/develop/src/mesh/Router.cpp>
- <https://meshtastic.org/docs/configuration/remote-admin/>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/cli_commands.md>
- <https://meshtastic.org/blog/lets-talk-about-2-8/>

### Amateurfunk

- <https://meshtastic.org/docs/configuration/radio/user/>
- <https://github.com/meshtastic/firmware/blob/develop/src/modules/NodeInfoModule.cpp>
- <https://meshtastic.org/docs/faq/>
- <https://github.com/meshtastic/meshtastic/blob/master/docs/blocks/_lora-regions.mdx>
- <https://github.com/meshcore-dev/MeshCore>
- <https://hamradiofornontechies.com/meshcore-vs-meshtastic-ham-radio>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/faq.md>
- <https://github.com/meshtastic/firmware/pull/12201>
- <https://github.com/meshtastic/firmware/pull/9958>
- <https://github.com/meshtastic/firmware/blob/develop/src/mesh/NodeDB.cpp>
- <https://meshtastic.org/docs/overview/radio-settings/>
- <https://github.com/meshcore-dev/MeshCore/releases/tag/repeater-v1.15.0>
- <https://api.meshcore.nz/api/v1/config>

### Infrastruktur

- <https://map.meshcore.io>
- <https://meshtastic.org/docs/configuration/module/mqtt/>
- <https://github.com/meshtastic/firmware/blob/develop/src/mesh/Default.h>
- <https://meshtastic.org/docs/software/integrations/mqtt/>
- <https://meshtastic.org/docs/configuration/radio/lora/>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/cli_commands.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/faq.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/radio_presets.md>
- <https://meshtastic.org/blog/recent-public-mqtt-broker-changes/>
- <https://github.com/meshcore-dev/MeshCore/blob/main/README.md>
- <https://github.com/meshtastic/firmware/releases/tag/v2.8.2.d5f1619>
- <https://github.com/meshtastic/firmware/releases/tag/v2.7.11.ee68575>

### Updates

- <https://meshtastic.org/docs/getting-started/flashing-firmware/esp32/>
- <https://meshtastic.org/docs/getting-started/flashing-firmware/nrf52/ota/>
- <https://meshtastic.org/docs/faq/>
- <https://github.com/meshtastic/meshtastic/blob/master/docs/software/android/user/firmware.md>
- <https://github.com/meshtastic/firmware/blob/develop/partition-table.csv>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/faq.md>
- <https://github.com/meshtastic/firmware/blob/develop/src/platform/esp32/MeshtasticOTA.cpp>
- <https://github.com/meshtastic/firmware/releases>
- <https://github.com/meshcore-dev/MeshCore/releases>
- <https://github.com/meshtastic/firmware/blob/develop/SECURITY.md>
- <https://github.com/meshcore-dev/MeshCore/blob/main/SECURITY.md>
- <https://github.com/meshtastic/Meshtastic-Android/blob/main/config.properties>
- <https://github.com/meshtastic/Meshtastic-Apple/blob/main/Meshtastic/Views/Connect/FirmwareUpdateGate.swift>
- <https://meshtastic.org/blog/lets-talk-about-2-8/>
- <https://github.com/meshtastic/firmware/pull/9476>
- <https://github.com/meshtastic/firmware/releases/tag/v2.8.1.8e6a88d>
- <https://blog.meshcore.io/2026/10/15/release-1-18-0>
- <https://github.com/meshtastic/meshtastic/blob/master/docs/software/apple/user/firmware.md>
- <https://github.com/meshtastic/firmware/releases/tag/v2.7.15.567b8ea>
- <https://github.com/meshcore-dev/MeshCore/blob/main/README.md>

### Hardware

- <https://github.com/meshtastic/firmware/tree/develop/variants>
- <https://github.com/meshtastic/web-flasher/blob/main/utils/deviceTier.ts>
- <https://github.com/meshtastic/Meshtastic-Android/blob/main/core/model/src/commonMain/kotlin/org/meshtastic/core/model/HardwareSupportTier.kt>
- <https://github.com/meshtastic/firmware/blob/develop/.github/ISSUE_TEMPLATE/New%20Board.yml>
- <https://github.com/meshcore-dev/MeshCore/tree/main/variants>
- <https://github.com/meshcore-dev/MeshCore/blob/main/docs/faq.md>
- <https://meshtastic.org/docs/legal/licensing-and-trademark/>
- <https://github.com/meshcore-dev/MeshCore/blob/main/CONTRIBUTING.md>
- <https://github.com/meshcore-dev/MeshCore/releases/tag/repeater-v1.15.0>
- <https://github.com/meshtastic/firmware/blob/develop/partition-table.csv>
- <https://github.com/meshtastic/firmware/blob/develop/src/mesh/mesh-pb-constants.h>
- <https://meshtastic.org/blog/lets-talk-about-2-8/>
- <https://github.com/meshtastic/firmware/releases/tag/v2.7.21.1370b23>
- <https://meshtastic.org/docs/configuration/radio/security/>
- <https://blog.meshcore.io/2026/10/15/release-1-18-0>
- <https://meshtastic.org/docs/hardware/devices/>
- <https://meshtastic.org/docs/configuration/module/store-and-forward-module/>
- <https://meshtastic.org/docs/overview/radio-settings/>
- <https://phillymesh.net/2026/08/12/freq-testing-report/>

### Regionen und Wachstum

- <https://github.com/meshtastic/meshtastic/blob/master/docs/blocks/_lora-regions.mdx>
- <https://meshtastic.org/docs/getting-started/joining-your-local-mesh/>
- <https://api.meshcore.nz/api/v1/config>
- <https://github.com/meshtastic/firmware/pull/11637>
- <https://github.com/meshcore-dev/MeshCore/issues/945>
- <https://github.com/meshtastic/firmware/blob/develop/src/mesh/RadioInterface.cpp>
- <https://github.com/meshcore-dev/MeshCore/issues/2079>
- <https://meshmap.net/nodes.json>
- <https://map.meshcore.io/api/v1/nodes>
- <https://www.law.cornell.edu/cfr/text/47/15.247>
- <https://hackaday.com/2026/09/17/fcc-ism-rules-may-shatter-lora-mesh-communities/>
- <https://github.com/meshtastic/firmware/releases/tag/v2.8.1.8e6a88d>
- <https://phillymesh.net/2026/09/02/fcc-regulations/>
- <https://yycmesh.com/blog/500khz-field-report>
- <https://meshtastic.org/docs/faq/>
- <https://github.com/meshtastic/firmware/issues/3978>
- <https://meshtastic.org/blog/why-your-mesh-should-switch-from-longfast/>
- <https://nyme.sh/preset-testing/>
- <https://coloradomesh.org/news/mediumfast-changeover>
- <https://www.austinmesh.org/learn/meshcore-vs-meshtastic>
- <https://phillymesh.net/2026/08/12/freq-testing-report/>
- <https://meshtastic.org/blog/lets-talk-about-2-8/>
- <https://wnymeshcore.org/why-meshcore>
- <https://meshtastic.liamcottle.net/api/v1/nodes>

## Was nicht belegt werden konnte

- **Wachstum in den USA:** keine Zeitreihe aus erster Hand. Die Kartenzähler messen Verschiedenes.
- **Nutzerzahl MeshCore:** die Zahlen (Meshtastic etwa 40.000, MeshCore etwa 3.500) standen nur in einem Blog und werden nicht verwendet.
- **FCC:** keine Aussage der FCC gefunden, die Anwendbarkeit von 15.247 ist umstritten. Die Reddit-Aussage zu Semtech-Beratern wurde nicht gelesen. eCFR war nicht erreichbar, verwendet wurde die Kopie der Cornell-Universität.
- **LongTurbo:** in den gelesenen Primärquellen keine Begründung mit der FCC; der Blogtext wurde nur als Zusammenfassung gelesen.
- **Japan:** ARIB STD-T108 nicht gelesen, die Werte stammen aus dem MeshCore-Issue 2079. Stand der Community unbekannt.
- **Meshtastic:** formale End-of-Life-Regel, Kriterien für Board-Unterstützung, Regeln zur Governance, Mindestspeicher, Beta-Termin für 2.8, Einführung der Intervall-Skalierung und ein A/B-Rollback nicht gefunden. Das beweist nicht, dass es sie nicht gibt.
- **MeshCore:** Zustellstatus der (geschlossenen) App, Umgang mit Schlüsselwechseln, Store and Forward für PNs, das Feld "Client repeat" im Companion-Protokoll ab Firmware v9, weitere Trägerprüfungen ohne CAD. Das Fehlen eines Limits je Absender beruht auf gezieltem Lesen, nicht auf einem Audit.
- **Board-Zahlen:** aus einem einfachen Auswerten der ini-Dateien, nur ungefähr.
- **Lesemethode:** viele Blog- und Webseiten (Hackaday, YYCMesh, Philly Mesh, New York, Austin, Meshtastic- und MeshCore-Blog) wurden als Zusammenfassung gelesen; vor einem Zitat nach außen nachprüfen. Meshtastic-Dokumentation und GitHub-Dateien wurden direkt gelesen. Colorado Mesh war nicht abrufbar, WNY nur als Suchtreffer.
