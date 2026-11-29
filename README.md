# SimpleCut

Die eigenständige [Desktop-Anwendung](desktop/README.md) öffnet STL und OBJ. Der Export unterstützt STL, OBJ, PLY, glTF, GLB, 3MF, FBX und BLEND. Dort stehen Startanleitung, Bedienung und Build-Ziele für Linux, Windows und macOS.

## SimpleCut für Blender

SimpleCut trennt einen gewählten Querschnitt eines Meshes und erzeugt zwei separat auswählbare Objekte. Beide erhalten dieselbe Schnittfläche aus Vierecken. Bei einer Flächenauswahl wird genau die orange markierte Geometrie zum neuen Objekt.

## Installation

In Blender ab 4.2 unter **Bearbeiten → Einstellungen → Add-ons** das Menü oben rechts öffnen, **Von Festplatte installieren…** wählen und die Datei **simplecut-0.1.3.zip** öffnen. Im 3D-Viewport mit **N** die Seitenleiste öffnen und **SimpleCut** wählen. Getestet mit Blender 5.0.1.

## Körperteil mit der Maus auswählen

**Körperteil auswählen** starten und die gewünschte Stelle anklicken. Der orange Vorschlag wächst über benachbarte Flächen. Kantenwinkel und Reichweite begrenzen ihn. Nach einer Änderung dieser Werte erneut auf das Modell klicken. Für eine bereits getrennte Mesh-Insel den Mauszeiger darauf halten und **L** drücken.

**Umschalt + Linksklick** ergänzt das getroffene Teil in jedem Auswahlmodus. Eine separate, bislang unmarkierte Mesh-Insel wird vollständig aufgenommen. Auf einem durchgehenden Mesh oder einer schon teilweise markierten Insel bestimmen Kantenwinkel und Reichweite den zusätzlichen Bereich. **Umschalt + Ziehen** malt Flächen dazu.

Mit **Bereich dazu anklicken** weitere Bereiche desselben Mesh-Objekts zur orangefarbenen Auswahl hinzufügen. In diesem Modus ergänzt **L** die gesamte Mesh-Insel unter dem Zeiger. Mit **Dazumalen** und **Abziehen** direkt am Modell malen. Der Pinsel bearbeitet zusammenhängende sichtbare Flächen unter der Spitze. Zum Bearbeiten der Rückseite die Ansicht drehen. **Rand erweitern**, **Verkleinern** und **Letzten Schritt zurück** erlauben kleine Korrekturen. **Teile trennen** übernimmt die Auswahl, **Abbrechen** verwirft sie. Für eine Grenze mitten durch vorhandene Dreiecke gibt es den gezeichneten Schnitt.

## Einen Arm entlang einer Linie abtrennen

1. STL oder OBJ über Blender importieren oder eine vorhandene Blend-Datei öffnen. Das Mesh im Objektmodus auswählen.
2. Bei Bedarf **Einzelansicht / Quad View** einschalten. **Geraden Schnitt zeichnen** wählen und im gewünschten Ansichtsfenster ziehen. Die Ebene reicht in Blickrichtung durch das Modell. In einer orthografischen Ansicht lässt sich diese Richtung besonders gut beurteilen.
3. Auf die gewünschte **Konturlinie** am Arm klicken. Die aktive Kontur erscheint orange. Bei überlagerten Linien mit **Tab** wechseln oder die Kontur in einem anderen Ansichtsfenster anklicken.
4. Ist der Arm etwa an Schulter und Hand befestigt, **Weitere Schnittstelle setzen** wählen und die zweite Grenze zeichnen. **Teile trennen** oder **Enter** trennt und füllt beide Teile. **Esc** verwirft den Entwurf. Der Ausgangszustand lässt sich mit Blenders Rückgängig-Funktion wiederherstellen.
5. Beide Objekte sind ausgewählt. **STL je Teil** oder **OBJ je Teil** schreibt für jedes ausgewählte Mesh eine eigene Datei. Bereits vorhandene Dateinamen erhalten einen neuen Nummernzusatz. STL trianguliert die Flächen. OBJ und die Blend-Datei erhalten die Quads. Der OBJ-Teileexport schreibt die Geometrie ohne Materialdatei.

## Formen und Kantennähte

**Freihandprofil zeichnen** im **Objektmodus** starten. Für einen Kreisschnitt die linke Maustaste gedrückt halten, einen Bereich umfahren und nahe am Startpunkt loslassen. Die Vorschau zeigt das getroffene Teil orange. Bei mehreren getrennten Treffern mit **Nächstes Teil** wechseln. **Teile trennen** oder **Enter** übernimmt die Wahl. Der geschlossene Umriss schneidet in die Tiefe der Zeichenansicht.

Eine offene Freihandlinie zieht eine Kurve in Blickrichtung durch das Mesh. Der Strich muss vom Start zum Ende vorwärts laufen. Seine Endsegmente werden bis über den Modellrand verlängert. Die optionale Glättung vereinfacht die Linie mit einer einstellbaren Pixeltoleranz. Für eine geschlossene, auf der Oberfläche verlaufende Naht gibt es ein eigenes Werkzeug.

**Naht auf scharfen Kanten** verbindet angeklickte Anker über vorhandene Mesh-Kanten, deren Flächenwinkel den eingestellten Schwellenwert erreicht. Nahe einer sichtbaren Kante klicken, an Abzweigungen Zwischenanker setzen und die Figur bei Bedarf drehen. Die Rücktaste entfernt den letzten Pfadpunkt. **Enter** schließt die Naht über einen freien Kantenpfad. Ein weiteres **Enter** bestätigt die Trennung. Dafür braucht das Mesh eine durchgehende, trennende Kantenfolge. 

## Schnittflächen und Modellzustand

Für einfache Querschnitte erzeugt SimpleCut ein regelmäßiges Quad-Gitter. Bei Rohren verbindet es Außen- und Innenrand. Bei komplexeren ebenen Konturen kann ein unregelmäßiges Netz aus Vierecken entstehen. Unbrauchbare Konturen werden vor der Übernahme abgewiesen. Ein verschmolzener Arm benötigt eine tatsächlich trennende Naht. Offene, selbstüberschneidende oder nicht-mannigfaltige Modelle können eine Reparatur in Blender erfordern.

Der Schnitt arbeitet auf dem sichtbaren ausgewerteten Mesh. Beim Bestätigen werden Modifier und der aktuelle Shape-Key-Zustand in die neuen Meshes eingerechnet. Für weitere parametrische Bearbeitung die Blend-Datei vor dem Schnitt speichern. Beide Teile behalten die Lage des Ausgangsobjekts.

## Lokale Prüfung

```sh
blender -b --factory-startup --python-exit-code 1 --python tests/blender_smoke.py
blender -b --command extension build --source-dir simplecut --output-dir .
```

## Beispiel mit dem Grabensoldaten

Unter **Beispiele** liegt eine Blender-Datei mit vier einzeln auswählbaren Objekten sowie einem STL-Export je Objekt. Am Arm wurden zwei Grenzen an Schulter und Handgelenk gesetzt. Die Hand bleibt bei der Ausrüstung. Am Sockel liegen die beiden Grenzen an den Schuhsohlen. Die Blend-Datei zeigt die ursprüngliche Position der Teile. Das Vorschaubild zeigt sie auseinandergezogen.

Alle neuen Schnittflächen lassen sich über das ganzzahlige Flächenattribut `simplecut_cap` (Wert 1) identifizieren. Der Rumpf enthält 31 offene Kanten aus der Ausgangsdatei. Ihre Positionen wurden mit dem Original verglichen.
