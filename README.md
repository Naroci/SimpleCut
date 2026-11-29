# SimpleCut

Mit **SimpleCut Desktop** kannst du Teile eines 3D-Modells auswählen, entlang ihrer Mesh-Kanten abtrennen und als eigene Objekte bewegen oder exportieren. Der Viewer öffnet und exportiert **STL, OBJ, PLY, glTF, GLB, 3MF, FBX und BLEND**. Das mitgelieferte Beispiel **Grabensoldat** erscheint beim Start. Eigene Dateien öffnest du über **Öffnen** oder indem du sie ins Fenster ziehst.

[Desktop bauen und starten](desktop/README.md#native-builds) · [Cross-Builds von Linux](desktop/README.md#cross-builds-von-linux) · [Blender-Add-on](#simplecut-für-blender)

## Schritt für Schritt die Schulterplatte abtrennen

### 1. Platte auswählen

Aktiviere links **Auswahl** und fahre über die breite Vorderseite der Schulterplatte. Gelb zeigt den vorgeschlagenen Bereich. Drehe das Mausrad aufwärts, um ihn zu erweitern, oder abwärts, um ihn zu verkleinern. **Linksklick** bestätigt die Auswahl. Die cyanfarbenen Striche wandern jetzt entlang der Grenze. Verdeckte Randabschnitte bleiben durch das Modell erkennbar. In **Quad View** kannst du dieselbe Auswahl von oben, vorne, rechts und in der Perspektive prüfen.

![Gelb markierte Schulterplatte des Grabensoldaten mit cyanfarbener Auswahlgrenze](docs/bilder/auswahl-platte.png)

### 2. Fehlende Flächen ergänzen und Umhangflächen abwählen

Lass **Auswahl** aktiv. An der Unterkante der Platte kannst du die Grenze korrigieren, bevor du schneidest.

| Gewünschte Änderung | Vorschau und Bestätigung |
| --- | --- |
| Ein Stück der Platte fehlt | **Umschalt** halten und auf das fehlende Stück zeigen. Der neue Bereich erscheint **grün mit weißem Rand**. Mit dem Mausrad die Größe einstellen, dann mit **Umschalt + Linksklick** hinzufügen. |
| Ein Stück des Umhangs ist mit ausgewählt | **Strg + Umschalt** halten und auf die betroffene Umhangfläche zeigen. Der abzuziehende Bereich erscheint **rot mit weißem Rand**. Mit dem Mausrad eingrenzen und mit **Strg + Umschalt + Linksklick** entfernen. |

![Dieselbe Stelle unter der Schulterplatte, links die grüne Vorschau zum Hinzufügen und rechts die rote Vorschau zum Entfernen](docs/bilder/auswahl-hinzufuegen-entfernen.png)

Die Vorschaufarbe zeigt, was der nächste Klick ändert. Lässt du die Tasten vor dem Klick los, bleibt der bisherige Stand erhalten. Auf dem Mac steht **Strg** bei der Teileauswahl für **Control (⌃)**.

### 3. Schnittflächen wählen und abtrennen

Wechsle links zu **Schneiden**. Klicke auf eine der drei Bildkacheln und anschließend auf **Auswahl abtrennen**. Die Füllung gilt für die Schulterplatte und für die Gegenseite am Körper.

- **Offen** lässt beide Schnittränder offen.
- **Form folgen** schließt beide Seiten entlang des räumlichen Rands. Diese Option eignet sich für eine unebene Kontaktfläche am Schulterpanzer.
- **Flach füllen** erzeugt ebene Abschlussflächen. Bei einem unebenen Rand verbinden zusätzliche Flächen den ursprünglichen Rand mit der Ebene.

![Schneiden-Werkzeug mit den drei anklickbaren Vorschaubildern, Form folgen ist gewählt](docs/bilder/schulterpanzer-fuellvorschau.png)

### 4. Die abgetrennte Platte bewegen

In der Objektliste rechts stehen jetzt Körper und Schulterplatte. Beim Überfahren einer Zeile zeigt eine hellblaue Kontur das zugehörige Objekt. Klicke auf die Zeile der Platte und aktiviere links **Bewegen**. Ziehe am **roten X-Pfeil**, bis die Platte seitlich frei neben dem Körper steht. Entsprechend verschieben der grüne Y-Pfeil und der blaue Z-Pfeil entlang der anderen Weltachsen. Loslassen übernimmt die Bewegung, **Esc** verwirft sie während des Ziehens.

![Die Schulterplatte wurde als eigenes Objekt seitlich vom Körper wegbewegt](docs/bilder/schulterplatte-verschoben.png)

**Strg + Z** nimmt einen Schritt zurück, **Strg + Y** stellt ihn wieder her. So kannst du erst die Bewegung und dann den Schnitt rückgängig machen und die ursprüngliche Flächenauswahl weiterbearbeiten. Die Historie speichert bis zu 4.096 Schritte pro geöffnetem Dokument. Bei großen Mesh-Änderungen begrenzt das Speicherbudget die Anzahl.

## Weitere Desktop-Werkzeuge

- **Navigation und Quad View.** Mit der mittleren Maustaste drehst du die freie Kamera, mit **Umschalt + mittlerer Maustaste** verschiebst du den Ausschnitt. Das Mausrad zoomt außerhalb der Teileauswahl. **Quad View** oder **Strg + Alt + Q** schaltet die vier Ansichten ein. Bewegungen am Objekt sind in allen Feldern sichtbar. Die Navigation verwendet das mitgelieferte Blender-Profil. [Belegungen und Profil aktualisieren](desktop/README.md#bedienung)
- **Erkennung anpassen.** Unter **Auswahl** öffnet das Reglersymbol die Feineinstellungen. Beginne mit **Automatisch**. Für eine breite Schulterplatte kannst du **Platten und Kanten** versuchen, für einen Hals **Engstellen**, für getrennt modellierte Stücke **Mesh-Insel** und für eingezogene Falten **Konkave Nähte**. **Inseln verbinden** und **Inselabstand** helfen, wenn etwa Helm und Kopf aus mehreren Inseln bestehen. Beim Beispiel erweitert eine Raste über der Helmschale den Vorschlag bis zum Hals.
- **Drehen und Skalieren.** Ziehe einen farbigen Ring, um das aktive Objekt um seine Mitte zu drehen. Die Würfelgriffe skalieren entlang einer Weltachse. Der weiße Mittelgriff skaliert alle Achsen gleichmäßig. Alle drei Transformationswerkzeuge verwenden dieselben X-/Y-/Z-Farben und funktionieren auch in den orthografischen Ansichten. [Bewegen](docs/bilder/bewegen-quad.png) · [Drehen](docs/bilder/drehen-quad.png) · [Skalieren](docs/bilder/skalieren-quad.png)
- **Objekte und Eigenschaften.** Durch die rechte Objektliste scrollst du mit dem Mausrad. Klappe **Eigenschaften** am unteren Viewportrand auf, um Name, Position, Maße, Rotation, Punkt- und Dreieckszahl, Material und Quelldatei zu sehen. Für einheitenlose STL-, OBJ- und PLY-Dateien gilt hier eine Modelleinheit als ein Millimeter. [Eigenschaften am Beispielmodell](docs/bilder/eigenschaften.png)
- **Shader, Licht und Farbe.** Der Kugel-Button neben **Einzel** öffnet die Darstellungspalette. Die Vorschaukugeln zeigen sechs Oberflächen einschließlich **Hologram** und fünf Lichtaufbauten. Beide Gruppen lassen sich einzeln ausschalten. **Wireframe** zeigt die Polygonkanten. **Grundfarbe** färbt Flächen ohne eigenes Material. [Darstellungspalette](docs/bilder/palette.png)

## Das Ergebnis exportieren

| Was soll gespeichert werden? | Bedienung |
| --- | --- |
| Körper und Platte gemeinsam | **Exportieren → Gesamtes Modell** wählen, dann Format, Dateiname und Zielordner festlegen. |
| Nur die Platte oder ein ausgewählter Flächenbereich | Objekt anklicken oder Flächenauswahl bestätigen, dann **Exportieren → Aktuelle Auswahl** wählen. Eine Flächenauswahl lässt sich bereits vor dem Abtrennen exportieren. |
| Für jedes Objekt eine eigene Datei | Oben **Collection exportieren** anklicken, Format und Zielordner wählen, Dateivorschau prüfen und exportieren. Im regulären Dialog heißt derselbe Umfang **Single Collection**. |

Die Collection übernimmt die bearbeiteten Positionen und verwendet das Muster `Originalname.Objektname.Endung`. Für eine Quelldatei `Modell.v2.obj` mit den Objekten `Schild` und `Helm` entstehen beim STL-Export die unten gezeigten Dateien.

![Collection-Dialog mit Format, Zielordner und Dateivorschau für Schild und Helm](docs/bilder/collection-direktexport.png)

Verfügbar sind **STL, OBJ, PLY, glTF, GLB, 3MF, FBX und BLEND**. STL speichert Dreiecksgeometrie. Bei OBJ gehören die erzeugte OBJ- und gegebenenfalls MTL-Datei zusammen. BLEND-Import und -Export benötigen eine lokale Blender-Installation ab 4.2. [Eigenschaften der Exportformate](desktop/README.md#dateien-und-darstellung)

## SimpleCut für Blender

SimpleCut trennt einen gewählten Querschnitt eines Meshes und erzeugt zwei separat auswählbare Objekte. Beide erhalten dieselbe Schnittfläche aus Vierecken. Bei einer Flächenauswahl wird genau die orange markierte Geometrie zum neuen Objekt.

### Installation

Aus dem Quellcode erstellst du das Installationsarchiv mit dem zweiten Befehl unter [Lokale Prüfung](#lokale-prüfung). In Blender ab 4.2 unter **Bearbeiten → Einstellungen → Add-ons** das Menü oben rechts öffnen, **Von Festplatte installieren…** wählen und die Datei **simplecut-0.1.3.zip** öffnen. Im 3D-Viewport mit **N** die Seitenleiste öffnen und **SimpleCut** wählen. Getestet mit Blender 5.0.1.

### Körperteil mit der Maus auswählen

**Körperteil auswählen** starten und die gewünschte Stelle anklicken. Der orange Vorschlag wächst über benachbarte Flächen. Kantenwinkel und Reichweite begrenzen ihn. Nach einer Änderung dieser Werte erneut auf das Modell klicken. Für eine bereits getrennte Mesh-Insel den Mauszeiger darauf halten und **L** drücken.

**Umschalt + Linksklick** ergänzt das getroffene Teil in jedem Auswahlmodus. Eine separate, bislang unmarkierte Mesh-Insel wird vollständig aufgenommen. Auf einem durchgehenden Mesh oder einer schon teilweise markierten Insel bestimmen Kantenwinkel und Reichweite den zusätzlichen Bereich. **Umschalt + Ziehen** malt Flächen dazu.

Mit **Bereich dazu anklicken** weitere Bereiche desselben Mesh-Objekts zur orangefarbenen Auswahl hinzufügen. In diesem Modus ergänzt **L** die gesamte Mesh-Insel unter dem Zeiger. Mit **Dazumalen** und **Abziehen** direkt am Modell malen. Der Pinsel bearbeitet zusammenhängende sichtbare Flächen unter der Spitze. Zum Bearbeiten der Rückseite die Ansicht drehen. **Rand erweitern**, **Verkleinern** und **Letzten Schritt zurück** erlauben kleine Korrekturen. **Teile trennen** übernimmt die Auswahl, **Abbrechen** verwirft sie. Für eine Grenze mitten durch vorhandene Dreiecke gibt es den gezeichneten Schnitt.

### Einen Arm entlang einer Linie abtrennen

1. STL oder OBJ über Blender importieren oder eine vorhandene Blend-Datei öffnen. Das Mesh im Objektmodus auswählen.
2. Bei Bedarf **Einzelansicht / Quad View** einschalten. **Geraden Schnitt zeichnen** wählen und im gewünschten Ansichtsfenster ziehen. Die Ebene reicht in Blickrichtung durch das Modell. In einer orthografischen Ansicht lässt sich diese Richtung besonders gut beurteilen.
3. Auf die gewünschte **Konturlinie** am Arm klicken. Die aktive Kontur erscheint orange. Bei überlagerten Linien mit **Tab** wechseln oder die Kontur in einem anderen Ansichtsfenster anklicken.
4. Ist der Arm etwa an Schulter und Hand befestigt, **Weitere Schnittstelle setzen** wählen und die zweite Grenze zeichnen. **Teile trennen** oder **Enter** trennt und füllt beide Teile. **Esc** verwirft den Entwurf. Der Ausgangszustand lässt sich mit Blenders Rückgängig-Funktion wiederherstellen.
5. Beide Objekte sind ausgewählt. **STL je Teil** oder **OBJ je Teil** schreibt für jedes ausgewählte Mesh eine eigene Datei. Bereits vorhandene Dateinamen erhalten einen neuen Nummernzusatz. STL trianguliert die Flächen. OBJ und die Blend-Datei erhalten die Quads. Der OBJ-Teileexport schreibt die Geometrie ohne Materialdatei.

### Formen und Kantennähte

**Freihandprofil zeichnen** im **Objektmodus** starten. Für einen Kreisschnitt die linke Maustaste gedrückt halten, einen Bereich umfahren und nahe am Startpunkt loslassen. Die Vorschau zeigt das getroffene Teil orange. Bei mehreren getrennten Treffern mit **Nächstes Teil** wechseln. **Teile trennen** oder **Enter** übernimmt die Wahl. Der geschlossene Umriss schneidet in die Tiefe der Zeichenansicht.

Eine offene Freihandlinie zieht eine Kurve in Blickrichtung durch das Mesh. Der Strich muss vom Start zum Ende vorwärts laufen. Seine Endsegmente werden bis über den Modellrand verlängert. Die optionale Glättung vereinfacht die Linie mit einer einstellbaren Pixeltoleranz. Für eine geschlossene, auf der Oberfläche verlaufende Naht gibt es ein eigenes Werkzeug.

**Naht auf scharfen Kanten** verbindet angeklickte Anker über vorhandene Mesh-Kanten, deren Flächenwinkel den eingestellten Schwellenwert erreicht. Nahe einer sichtbaren Kante klicken, an Abzweigungen Zwischenanker setzen und die Figur bei Bedarf drehen. Die Rücktaste entfernt den letzten Pfadpunkt. **Enter** schließt die Naht über einen freien Kantenpfad. Ein weiteres **Enter** bestätigt die Trennung. Dafür braucht das Mesh eine durchgehende, trennende Kantenfolge. 

### Schnittflächen und Modellzustand

Für einfache Querschnitte erzeugt SimpleCut ein regelmäßiges Quad-Gitter. Bei Rohren verbindet es Außen- und Innenrand. Bei komplexeren ebenen Konturen kann ein unregelmäßiges Netz aus Vierecken entstehen. Unbrauchbare Konturen werden vor der Übernahme abgewiesen. Ein verschmolzener Arm benötigt eine tatsächlich trennende Naht. Offene, selbstüberschneidende oder nicht-mannigfaltige Modelle können eine Reparatur in Blender erfordern.

Der Schnitt arbeitet auf dem sichtbaren ausgewerteten Mesh. Beim Bestätigen werden Modifier und der aktuelle Shape-Key-Zustand in die neuen Meshes eingerechnet. Für weitere parametrische Bearbeitung die Blend-Datei vor dem Schnitt speichern. Beide Teile behalten die Lage des Ausgangsobjekts.

### Lokale Prüfung

```sh
blender -b --factory-startup --python-exit-code 1 --python tests/blender_smoke.py
blender -b --command extension build --source-dir simplecut --output-dir .
```

### Beispiel mit dem Grabensoldaten

Unter **Beispiele** liegt eine Blender-Datei mit vier einzeln auswählbaren Objekten sowie einem STL-Export je Objekt. Am Arm wurden zwei Grenzen an Schulter und Handgelenk gesetzt. Die Hand bleibt bei der Ausrüstung. Am Sockel liegen die beiden Grenzen an den Schuhsohlen. Die Blend-Datei zeigt die ursprüngliche Position der Teile. Das Vorschaubild zeigt sie auseinandergezogen.

Alle neuen Schnittflächen lassen sich über das ganzzahlige Flächenattribut `simplecut_cap` (Wert 1) identifizieren. Der Rumpf enthält 31 offene Kanten aus der Ausgangsdatei. Ihre Positionen wurden mit dem Original verglichen.
