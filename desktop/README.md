# SimpleCut Desktop

Eigenständiger C++20-Prototyp mit Qt 6.10.2 Widgets, QRhi und Assimp. Das Startmodell ist eine reduzierte und für den Viewer ausgerichtete Kopie des Grabensoldaten aus dem Projekt. Über **Öffnen**, den Systemkurzbefehl zum Öffnen, Drag-and-drop oder einen Dateipfad als erstes Startargument lassen sich eigene Modelle laden.

[Bebilderte Schritt-für-Schritt-Anleitung am Schulterpanzer](../README.md#schritt-für-schritt-die-schulterplatte-abtrennen)

Bei längeren Importen erscheint nach 350 ms eine Ladeanzeige über dem Viewport. Sie nennt Datei und Arbeitsschritt und schließt sich mit dem ersten dargestellten Bild.

## Bedienung

| Aktion | Belegung des enthaltenen Blender-Profils |
|---|---|
| Rückgängig / Wiederholen | Strg + Z / Strg + Y, alternativ Strg + Umschalt + Z zum Wiederholen |
| Drehen | Mittlere Maustaste ziehen |
| Verschieben | Umschalt + mittlere Maustaste ziehen |
| Zoomen | Mausrad oder Strg + mittlere Maustaste vertikal ziehen |
| Modell einpassen | Pos1 oder Nummernblock-Punkt, mit Strg für alle Ansichten |
| Achsansichten | Nummernblock 1, 3, 7, mit Strg für die Gegenseite |
| Schrittweise drehen | Nummernblock 2, 4, 6, 8 |
| Perspektivisch / orthografisch | Nummernblock 5 |
| Einzelansicht / Quad View | Strg + Alt + Q oder Ansichtsbutton |
| Zur Auswahl hinzufügen | Umschalt halten, grüne Vorschau mit dem Mausrad anpassen, mit Umschalt + Linksklick übernehmen. |
| Aus der Auswahl entfernen | Strg + Umschalt halten, rote Vorschau mit dem Mausrad anpassen, mit Strg + Umschalt + Linksklick abziehen. |
| Teileauswahl | In der linken Werkzeugleiste **Auswahl** anklicken |
| Bereich anpassen und übernehmen | Über dem Modell Mausrad aufwärts/abwärts, dann Linksklick |
| Exportieren | **Exportieren** neben **Öffnen**, Strg + S oder der Systemkurzbefehl für „Speichern unter“, auf macOS auch ⌘S |
| Darstellung ein- und ausblenden | Kugel-Button neben **Einzel**, Esc schließt die Palette |

Die Historie gilt für das geöffnete Dokument. Sie umfasst bestätigte Teile- und Objektauswahlen, Schnitte, Verschiebungen, Drehungen, Skalierungen sowie Änderungen an Shader, Licht, Wireframe und Grundfarbe. Nach einer neuen Änderung beginnt am aktuellen Stand ein neuer Verlauf. Bis zu 4.096 Schritte sind verfügbar. Für ältere Zustände werden rund 512 MiB veranschlagt, bei großen Schnitten fallen die ältesten Schritte zuerst weg. Beim Öffnen eines neuen Modells beginnt die Historie von vorn.

**Eigenschaften** lässt sich am unteren Rand der Einzel- und Quad-Ansicht einklappen. Es zeigt den aktiven Objektnamen, die Mitte seiner Begrenzung in Weltkoordinaten, die Ausdehnung entlang X/Y/Z, die Objektrotation, unterschiedliche Punktpositionen, Dreiecke, Materialfarbe und Quelldatei. Die Anzeige nimmt bei STL und OBJ einen Millimeter pro Modelleinheit an. Ab einer Objektausdehnung von 100 mm erscheinen Längen in Zentimetern. Beim Verschieben folgt die Positionsanzeige dem Objekt.

**Quad View** zeigt oben links die Draufsicht, unten links die Vorderansicht, unten rechts die rechte Seite und oben rechts die freie Kamera. Beim Einschalten übernehmen die Seitenansichten den aktuellen Ausschnitt der freien Ansicht. Die drei Seitenkameras sind gegen Drehen gesperrt. Pan und Zoom wirken im Feld unter dem Zeiger. Achsen-, Orbit- und Projektionsbefehle des Nummernblocks adressieren die freie Kamera, auch wenn der Zeiger über einer gesperrten Ansicht steht.

Bei aktiver **Auswahl** zeigt jedes Ansichtsfeld rechts oben den Werkzeugnamen. Die gelbe Vorschau folgt der Oberfläche unter dem Mauszeiger. Das Werkzeug verwendet Objektgrenzen und zusammenhängende Mesh-Inseln. Bei verschmolzener Geometrie sucht es nach schmalen Übergängen, etwa an Hals und Handgelenk. Beim Hochscrollen erweitert sich der Vorschlag in Stufen und beim Herunterscrollen geht er auf die vorige Stufe zurück. Beim Grabensoldaten erweitert eine Raste über der Helmschale die Auswahl über die Kontaktfläche bis zum Hals. Die große Schulterplatte lässt sich auf ihrer breiten Vorderfläche anvisieren. Ein Linksklick übernimmt ihn, ein Klick auf den Hintergrund hebt die Auswahl auf. In Quad View zeigen alle vier Kameras denselben Bereich. Mit **Schneiden → Auswahl abtrennen** werden ausgewählte Flächen und Rest zu separaten Objekten. Die Bildkacheln zeigen dieselbe Schulterplatte. Ein Klick wählt die Füllung, der Tooltip erklärt die Wirkung auf beide Teile. **Offen** lässt den Rand offen. **Form folgen** schließt beide Seiten entlang des räumlichen Schnittrands. **Flach füllen** erzeugt einen ebenen Abschluss. Unter **Exportieren** stehen das gesamte Modell, die bestätigte Auswahl und **Single Collection** zur Wahl. **Collection exportieren** in der oberen Leiste öffnet direkt Format, Zielordner und Dateivorschau. Pro Objekt entsteht eine Datei nach dem Muster `Originalname.Objektname.Endung`. Die Objektposition bleibt erhalten.

Die rechte Objektliste aktiviert ein Objekt per Klick und zeigt beim Überfahren dessen Kontur in jeder Ansicht. Unter **Bewegen** verschieben die roten, grünen und blauen Pfeile das aktive Objekt entlang der Weltachsen X, Y und Z. Zeigt eine Achse direkt in die Kamera, lässt sich ihr Punkt vertikal ziehen. Escape bricht das Ziehen ab.

**Drehen** bewegt das Objekt um seine Mitte entlang des gezogenen Achsenrings. **Skalieren** verändert es entlang der am Würfel markierten Weltachse. Am weißen Mittelgriff skaliert es gleichmäßig, nach rechts oben größer und nach links unten kleiner. Größe, Strichstärke und X-/Y-/Z-Farben entsprechen dem Bewegen-Werkzeug. Alle drei Werkzeuge funktionieren in der Einzelansicht und in jedem Quad-Feld. Die Eigenschaften zeigen Maße und Ausrichtung beim Ziehen. Loslassen übernimmt einen Schritt in die Historie. Jeder Export übernimmt die bearbeitete Geometrie.

Beim Anvisieren zeigt eine durchgezogene cyanfarbene Linie den sichtbaren Außenrand. Verdeckte Abschnitte erscheinen gestrichelt durch das Modell. Nach dem Linksklick bleibt das Teil beim Bewegen des Zeigers ausgewählt. Kurze cyanfarbene Striche wandern entlang der Kontur. Jede Kamera prüft die Verdeckung aus ihrem eigenen Blickwinkel.

Nach dem Bestätigen kannst du die Auswahl in jedem Ansichtsfeld bearbeiten. **Umschalt** zeigt neue Flächen grün mit weißem Rand. **Strg + Umschalt** zeigt bereits ausgewählte Flächen zum Entfernen rot mit weißem Rand. Das Mausrad passt den Teilbereich an. Ein Linksklick mit gehaltenen Tasten übernimmt genau die Vorschau. Lässt du die Tasten vorher los, bleibt die Auswahl erhalten. Auch getrennte Mesh-Inseln lassen sich so zu einer Auswahl zusammenfassen. Auf dem Mac entspricht Strg der Control-Taste (⌃).

Unter **Auswahl** öffnet der Reglerbutton die **Feineinstellungen**. Jede Einstellung hat ein Info-Symbol mit Erklärung. **Inselabstand** legt die tolerierte Lücke relativ zur Größe des getroffenen Teils fest. **Kantenschutz** beeinflusst, wie stark Knicke das Wachstum bremsen und wie eng die Auswahl einer Platte folgt.

| Erkennungsmodus | Einsatz |
|---|---|
| Automatisch | Kombiniert vorhandene Inseln, lokale Engstellen und flächige Teile mit erkennbarem Rand. Grundstellung für Helm und Schulterplatte. |
| Mesh-Insel | Erfasst die über gemeinsam genutzte Kanten verbundene Oberfläche. Die Auswahl endet an der Inselgrenze. |
| Platten und Kanten | Bevorzugt dünne flächige Teile. Vorderfläche, Rand und eine erkennbare Gegenfläche bestimmen die Ausdehnung. |
| Engstellen | Sucht einen schmalen Querschnitt oder eine Einschnürung entlang der Oberfläche. |
| Konkave Nähte | Gewichtet einwärts geknickte Kanten und sucht einen geschlossenen Rand um den Treffer mit geringer Schnittkostensumme. |

Die Erkennung arbeitet auf den 3D-Dreiecken. Bei jeder neuen oder geänderten Vorschau prüft SimpleCut Vorder- und Rückgrenzen entlang der drei Raumachsen. Eine einzelne ausgelassene Fläche kann aufgenommen werden, wenn alle drei Kantennachbarn ausgewählt sind und die sechs Tiefengrenzen sie stützen. Anatomische Grenzen bleiben bei verschmolzenen Modellen geometrische Schätzungen. Die Gewichtung konkaver Kanten orientiert sich an der Arbeit von [Golovinskiy und Funkhouser](https://www.cs.princeton.edu/~funk/sigasia08.pdf). Die Implementierung nutzt den vorhandenen C++/Qt-Stack.

Das mitgelieferte [Navigationsprofil](assets/blender-navigation.json) stammt aus der wirksamen Blender-5.0.1-Benutzerkonfiguration. Enthalten sind die aktiven Tasten-, Maus- und Gestenbelegungen, Turntable mit 0,4° pro Pixel, vertikales Dolly, 15° Drehschritte und die Quad-Sperren. Für BLEND-Import und -Export verwendet der Viewer eine lokale Blender-Installation. Für einen erneuten Profilabzug in einem eigenen Blender-Prozess aus dem Projektstamm starten und anschließend neu bauen:

```sh
blender --disable-autoexec --python desktop/tools/blender_navigation.py -- desktop/assets/blender-navigation.json
```

Der Abzug des Navigationsprofils benötigt Blenders initialisierte Fenster-Keymap. Der Hintergrundmodus liefert dafür leere Tastentabellen. Getestet wurden Maus und Tastatur. Hardwaregesten auf einem physischen Touchpad sowie 3Dconnexion-Geräte sind nicht Teil dieser Prüfung. Der Viewer verwendet das gesamte geladene Modell als Fokusziel.

## Dateien und Darstellung

Über **Öffnen**, Drag-and-drop oder den Startparameter lassen sich dieselben acht Formate laden, die im Exportdialog angeboten werden. Beim Import übernimmt SimpleCut die statische Mesh-Geometrie. Bei Szenendateien werden Objektinstanzen und ihre Transformationen in Weltkoordinaten ausgewertet. glTF und GLB verwenden Meter, FBX seine Szeneneinheit und 3MF die im Modell angegebene Einheit. Intern arbeitet SimpleCut in Millimetern. STL, OBJ und PLY werden als einheitenlose Koordinaten in Millimetern interpretiert. Bei glTF mit externem Geometriepuffer die BIN-Datei zusammen mit der glTF-Datei aufbewahren. Für BLEND öffnet SimpleCut die aktive Szene mit einer lokalen Blender-Installation ab 4.2. Animationen, Kameras und komplexe Materialgraphen gehören außerhalb des statischen Mesh-Imports zum Quellprojekt.

- **STL** liest ASCII- und Binärdateien und schreibt binäre Dreiecksgeometrie in den Originalkoordinaten.
- **OBJ** erhält Polygonflächen und schreibt die Geometrie samt Normalen. Diffuse OBJ/MTL-Materialfarben werden geladen. Ist eine Grundfarbe zugewiesen, erhalten ausschließlich materiallose Teile beim OBJ-Export diese Farbe. Eine zugehörige MTL-Datei wird im selben Ordner abgelegt. OBJ und MTL zusammen weitergeben. Texturabbildungen, UV-Bearbeitung und komplexe Materialgraphen gehören zu einer späteren Ausbaustufe.
- **PLY** schreibt binäre Polygongeometrie in den Originalkoordinaten. Material- und zugewiesene Grundfarben werden als RGB-Werte pro Punkt gespeichert. Die Teile werden zu einem Mesh zusammengefasst.
- **glTF 2.0 und GLB** schreiben triangulierte Modellteile mit Namen, Normalen und Materialfarben. Sowohl die JSON-Variante als auch die binäre GLB enthalten die Geometrie in derselben Datei.
- **3MF** speichert die triangulierten Modellteile als separate Bauobjekte mit Namen, Millimetereinheiten und zugewiesenen Farben. Offene Flächen werden übernommen. Der Export repariert das Mesh nicht.
- **FBX** schreibt eine binäre Szene mit statischen Meshes, Objektgrenzen und diffusen Materialfarben.
- **BLEND** speichert eine bearbeitbare Blender-Szene mit Mesh-Objekten und Materialien. Dafür benötigt der Viewer lokal Blender ab 4.2. Er sucht in `PATH` sowie unter Windows und macOS im Standard-Installationsverzeichnis. Ein abweichender Programmpfad lässt sich über `SIMPLECUT_BLENDER` festlegen.

Über **Exportieren**, **Strg+S** oder auf macOS **⌘S** den Exportdialog öffnen. Format, Dateinamen und Zielordner wählen und mit **Exportieren** bestätigen. Die Dateiendung folgt der Formatwahl. Der gewählte Umfang bestimmt, welche Objekte oder Flächen gespeichert werden. Bei STL- und OBJ-Quellen gilt für Zielformate mit Maßeinheiten ein Koordinatenschritt als ein Millimeter. Achsen und Maßstab werden für das Zielsystem umgerechnet. Vorhandene Materialfarben haben Vorrang vor der gewählten Grundfarbe. Die Vorschau für Shader, Beleuchtung und Wireframe bleibt auf den Viewport beschränkt.

- **Darstellung** bietet Ton, Kunststoff, Metall, Porzellan, Gummi und Hologram sowie fünf Lichtaufbauten. Beide Gruppen haben zusätzlich „Aus“. Die Kugelvorschauen verwenden dieselbe Schattierungsfunktion wie die GPU. Wireframe zeigt die ursprünglichen Polygonkanten. Die Grundfarbe wird je geladenem Modell zurückgesetzt. Die aktuelle Material- und Lichtvorschau beeinflusst die Beleuchtung im Viewport. STL speichert reine Geometrie.
- **Aufteilung im Quellcode**. `core` enthält das Dokument, `io` lädt und speichert, `appearance` definiert Oberfläche und Licht, `viewport` verwaltet GPU-Ressourcen, Kameras und Navigation, `app` das Fenster und die Palette.

Die beiden abgenommenen [Viewport-Ansichten](design/viewport-konzept.png) und die [Darstellungspalette](design/darstellung-konzept.png) liegen als Bildreferenz bei.

## Native Builds

Aus dem Projektstamm mit CMake ab 3.24, Ninja, einem C++20-Compiler und Qt **6.10.2** bauen. Benötigt werden Widgets, Gui einschließlich der privaten QRhi-Header, Concurrent, der Qt-Shadercompiler `qsb` und für die Tests Qt Test. Bei einem Qt-SDK außerhalb der Systempfade dessen Präfix über `CMAKE_PREFIX_PATH` setzen. Unter Ubuntu mit passender Qt-Version heißen die Entwicklungspakete unter anderem `qt6-base-dev`, `qt6-base-private-dev`, `qt6-shader-baker` und `libassimp-dev`.

| System | Configure-/Build-Preset | Ergebnis |
|---|---|---|
| Linux | `linux` | `dist/linux/bin/SimpleCut` |
| Windows mit MSVC-Entwicklerkonsole | `windows` | `dist/windows/bin/SimpleCut.exe` mit Qt-Laufzeit |
| macOS mit Xcode Command Line Tools | `macos` | `dist/macos/SimpleCut.app` mit Qt-Frameworks |

```sh
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
cmake --install build/linux
```

Für Windows beziehungsweise macOS in allen vier Befehlen den entsprechenden Preset-Namen einsetzen. Linux verwendet standardmäßig das installierte Assimp. Mit `-DSIMPLECUT_BUILD_ASSIMP=ON` beim Konfigurieren baut CMake das festgelegte Assimp 6.0.4 mit den Readern für OBJ, STL, PLY und 3MF sowie den Modulen für FBX und glTF aus dem Quellcode. Eine separat installierte Assimp-Bibliothek muss die FBX- und glTF-2-Exporter enthalten. Windows und macOS verwenden diese Option standardmäßig. Ein vorhandener Quellbaum kann mit `-DFETCHCONTENT_SOURCE_DIR_ASSIMP=/pfad/zu/assimp` angegeben werden. Für das Bündeln einer nativen Linux-Qt-Laufzeit zusätzlich `-DSIMPLECUT_BUNDLE_LINUX_QT=ON` setzen.

Der Test `export_formats` wandelt ein Beispiel mit zwei Modellteilen zwischen allen verfügbaren Import- und Exportformaten um und liest jedes Ergebnis erneut ein. Mit lokalem Blender deckt er alle 64 Kombinationen ab. Er prüft zusätzlich eine glTF-Instanz mit Spiegelung und eine 3MF-Baugruppe in Zoll. Über `SIMPLECUT_TEST_LARGE_MODELS` lassen sich eigene große Dateien für den Ladeanzeigetest angeben, unter Linux mit Doppelpunkt und unter Windows mit Semikolon als Pfadtrenner. Für diesen zusätzlichen Test bei Bedarf das CTest-Zeitlimit erhöhen.

Die Grafiktests benötigen eine Anzeige. Unter Linux funktioniert auch `xvfb-run -a -s "-screen 0 1600x1100x24" ctest --preset linux`. Der [Build-Workflow](../.github/workflows/desktop.yml) baut, testet und archiviert jede Plattform auf einem nativen Runner.

## Cross-Builds von Linux

Für beide Ziele werden die ausführbaren **Linux-Hostwerkzeuge** und ein **Qt-SDK der Zielplattform** in Version 6.10.2 benötigt. Das Projekt erzeugt die Shaderpakete für GLSL, HLSL und Metal auf dem Host. Bei separat installiertem Shadercompiler dessen Pfad als `-DSIMPLECUT_QSB=/pfad/zu/qsb` angeben.

**Windows x86-64** benötigt MinGW-w64 GCC/G++ mit POSIX-Threads, Windres und das Qt-MinGW-SDK derselben Architektur.

```sh
export QT_HOST_PATH=/usr
export QT_TARGET_PATH=/pfad/zum/Qt-6.10.2-MinGW-SDK
cmake --preset linux-windows
cmake --build --preset linux-windows
cmake --install build/linux-windows
```

Der installierte Ordner `dist/linux-windows/bin` enthält die EXE, Qt-DLLs, das Windows-Plattformplugin und die MinGW-Laufzeit. Den ganzen Ordner übertragen.

**macOS** benötigt ein bereits eingerichtetes osxcross mit Apple-SDK sowie ein zur Architektur passendes Qt-macOS-SDK. Die Architektur und die konkreten Compilerpfade kommen aus diesem osxcross-Setup.

```sh
export QT_HOST_PATH=/usr
export QT_TARGET_PATH=/pfad/zum/Qt-6.10.2-macOS-SDK
export MACOS_SDK=/pfad/zum/MacOSX.sdk
export MACOS_ARCH=arm64
export OSXCROSS_CC=/pfad/zum/osxcross-clang
export OSXCROSS_CXX=/pfad/zum/osxcross-clang++
cmake --preset linux-macos
cmake --build --preset linux-macos
cmake --install build/linux-macos
```

Das Cross-Ziel erstellt das App-Bundle für das gewählte SDK. Für ein eigenständig verteilbares Bundle mit eingebetteten Qt-Frameworks ist der native macOS-Installationsschritt vorgesehen. Der Mac-Build und der Betrieb auf macOS wurden auf diesem Linux-Rechner mangels Apple-SDK und Mac-Laufzeit nicht verifiziert.
