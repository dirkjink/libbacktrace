# Offene Upstream-PRs: Bewertung für diesen Fork

Stand: 24.12.2026. Quelle: `ianlancetaylor/libbacktrace`, 25 offene PRs.
Basis: `master` = `0b9b49cf4a2c9229fc052d6716e1528b2f23e91a`, identisch mit dem aktuellen Upstream-`master`.

## Ergebnis

| Empfehlung | PRs |
|---|---|
| **Übernehmen** (12) | #168, #171, #177, #178, #179, #180, #181, #182, #183, #184, #185, #187 |
| **Übernehmen nach Anpassung** (5) | #70, #92, #100, #147, #167 |
| **Nur einen Teil herauslösen** (2) | #106, #159 |
| **Nicht übernehmen** (6) | #19, #51, #63, #102, #132, #156 |

Die zwölf PRs der ersten Gruppe lassen sich zusammen mit #70 konfliktfrei auf `master` anwenden. Diese Kombination
baut ohne Warnungen und besteht `make check` (42 von 42).

## Was geprüft wurde

- Beschreibungen, Diskussionen und Diffs aller PRs. Ausnahme: Bei #19, #106 und #132 wurden die Build-Dateien nur
  teilweise gelesen.
- 19 PRs einzeln auf `master` angewendet, gebaut und mit `make check` getestet (Ubuntu 24.04, GCC 13.3, x86-64).
  18 bestehen mit 42/42, #100 baut ohne neu erzeugte Autotools-Dateien nicht.
- Eigene Reproduktionen der Fehler, jeweils ohne und mit Patch, da die Testsuite die meisten Fälle nicht abdeckt.

**Nicht geprüft:** Windows, macOS, VxWorks, Big-Endian, 32 Bit und Clang. `pecoff.c` wird unter Linux nicht in die
Bibliothek eingebaut; das bestandene `make check` sagt über #147, #159 und #167 daher nichts aus.

## 1. Übernehmen

| PR | Inhalt | Nachweis: vorher → nachher |
|---|---|---|
| #183 | Findet die Unit bei verschachtelten Adressbereichen | 100.000 Zufallsfälle: 22 % der Adressen nicht gefunden → 0 % |
| #187 | Ignoriert Symbole aus nicht geladenen Sections (LLVM-Coverage) | Konstruierter Fall: 150 von 150 Adressen falsch benannt → alle richtig |
| #182 | Liest das Ende eines zlib-Streams byteweise | Gültiger Stream wird abgelehnt → korrekt entpackt. Bringt einen Test mit |
| #181 | Absolute Dateinamen in DWARF 5 (Clang) | `/build//var/tmp/abs.c` → `/var/tmp/abs.c` |
| #185 | Funktionsname über zweiten `abstract_origin` (GCC-LTO) | Name `NULL` → `Session` |
| #184 | Überspringt leere Funktionsbereiche | Nicht selbst reproduziert; Diff ist schlüssig. Laut Autor 94 von 11.637 Aufrufstellen korrigiert |
| #171 | Sortierung mit garantiertem O(n log n) | Ungünstige Eingabe, 30.000 Elemente: 0,66 s → 0,004 s. Zufallsdaten, 1 Mio.: 0,23 s → 0,09 s |
| #168 | Cache für gemeinsam genutzte Abbrev-Tabellen | 20.000 Units: 0,73 s und 509 MB → 0,05 s und 22 MB |
| #177 | Prüft Section-Indizes | SIGSEGV → Fehlermeldung |
| #178 | Prüft die Größe der Build-ID-Note | SIGSEGV → Note ignoriert, Auflösung klappt |
| #179 | Prüft Dateigröße vor `mmap` | SIGBUS → `file too short` |
| #180 | `__builtin_bswap32` nur bei GCC-kompatiblen Compilern | Nicht testbar (Big-Endian, EDG-Compiler). Zwei Zeilen, für GCC und Clang ohne Wirkung |

Anmerkungen:

- **#183** ist mit 157 neuen und 129 entfernten Zeilen der größte Eingriff, hat aber auch den größten Nutzen für
  C++-Programme ohne Optimierung. Die Zufallsfälle enthalten nur sauber verschachtelte Bereiche. Der PR bringt keinen Test mit.
- **#177:** Ian Lance Taylor hat gefragt, ob die Bibliothek beschädigte Dateien überhaupt abfangen soll. Eine
  Ablehnung durch Upstream ist also möglich. Für den Einsatz im Crash-Handler spricht der Patch trotzdem.
- **#187** ist upstream noch ein Entwurf (zuletzt geändert am 23.12.2026). Vor der Übernahme den Stand prüfen.
- **#171** kostet auf vorsortierten Daten etwas Zeit (1 Mio. Elemente: 0,030 s → 0,046 s, einmalig gemessen).

## 2. Übernehmen nach Anpassung

**#70 – Debuglink zeigt auf die Datei selbst.** Der Fehler besteht noch: Haben Programm und Debug-Datei denselben Namen,
bricht die Suche beim Programm selbst ab, und es gibt keine Symbole. Mit Patch funktioniert die Auflösung.
Anpassung: Formatierung und `//`-Kommentar an den Projektstil angleichen.

**#167 – Basisadresse für `backtrace_syminfo` unter Windows.** `pecoff.c:857` übergibt die bevorzugte statt der
tatsächlichen Ladeadresse. Mit ASLR passen die Symbole deshalb nicht. Der Ansatz ist richtig.
Anpassung: Ohne `windows.h` ist `module_handle` 0, dort muss `image_base` erhalten bleiben. Windows-Test nötig.

**#147 – Nutzung innerhalb einer Windows-DLL.** Behebt eine falsche Basisadresse und einen Absturz nach dem Entladen der
DLL. Der Reviewer hat beide Commits im Grundsatz akzeptiert.
Anpassung: Rückfall auf `GetModuleHandle (NULL)`, wenn `GetModuleHandleA (filename)` nichts findet; Einrückung
korrigieren. Windows-Test nötig.

**#92 – pkg-config-Datei.** Nützlich für Paketierer und mehrfach nachgefragt. Passt nicht mehr auf `Makefile.am`,
der Konflikt ist klein.
Anpassung: `configure` und `Makefile.in` neu erzeugen, möglichst mit Automake 1.15.1 wie bisher (installiert ist
1.16.5). Zu entscheiden: Der PR führt die Version „1.0“ ein, Upstream vergibt aber keine Versionen.

**#100 – Konfigurierbare Debug-Verzeichnisse (NixOS, Guix).** Baut nach `autoreconf`; die Tests liefen in dieser
Variante nicht.
Anpassungen:
- Der Standardwert wird `$libdir/debug`, bei Standardinstallation also `/usr/local/lib/debug` statt `/usr/lib/debug`.
  Der alte Standard muss bleiben, sonst werden Debug-Pakete nicht mehr gefunden.
- `strtok` ist nicht threadsicher und muss ersetzt werden.
- Die Suche per Debuglink nutzt weiterhin den festen Pfad und sollte einbezogen werden.

Nur sinnvoll, wenn solche Plattformen für diesen Fork relevant sind.

## 3. Nur einen Teil herauslösen

**#159 – Externe Debug-Dateien für PE/COFF.** In dieser Form nicht übernehmen:
- Statusmeldungen wie „Found .gnu_debuglink“ laufen über den Fehler-Callback. Anwendungen sehen im Erfolgsfall Fehler.
- Scheitert das Lesen der Debug-Datei, wird ihr Deskriptor zweimal geschlossen.
- `.gnu_debugaltlink` wird wie eine vollständige Debug-Datei behandelt, ist aber nur eine Ergänzung (dwz).

**Herauslösen:** eine echte Fehlerkorrektur, die auch `master` betrifft. In `pecoff.c:976` steht
`error_callback = dll_context->data`, richtig ist `dll_context->error_callback`. Tritt beim Laden einer DLL ein Fehler
auf, wird sonst ein Datenzeiger als Funktion aufgerufen. Diese Zeile allein genügt aber nicht: Der gespeicherte
Datenzeiger kann beim späteren Laden einer DLL bereits ungültig sein. Vollständige Lösung siehe
`UPSTREAM-ISSUES.md`, Issue #175.

**#106 – VxWorks.** Hat Konflikte und ist seit 2024 ohne Fortschritt. Ohne VxWorks-Bedarf nicht übernehmen.
**Herauslösen:** die Korrektur der `getpagesize`-Prüfung (`mmap.c:45`, `mmapio.c:43`). `#ifndef HAVE_DECL_GETPAGESIZE`
greift nie, da Autoconf das Makro immer auf 0 oder 1 setzt. Richtig ist `#if !HAVE_DECL_GETPAGESIZE`.

## 4. Nicht übernehmen

| PR | Grund |
|---|---|
| #63 | Bereits enthalten: `7409767` (07.07.2022) macht dieselbe Änderung |
| #102 | Durch #171 überholt: gleich schnell auf Zufallsdaten, behebt aber den schlechtesten Fall nicht und ruft bei falscher Ausrichtung `abort()` auf |
| #156 | Fehlerhaft: Der Stapelzähler wird nie erhöht, Lücken werden nicht mehr gefüllt. Im Zufallstest schlechter als `master` (24 % statt 22 % nicht gefunden). #183 löst auch das Rekursionsproblem |
| #51 | Veraltet: `checkout@v2`, abgeschaltete Runner (Ubuntu 18.04 und 20.04), Fehler auf macOS und Windows werden toleriert. Besser ein eigener Workflow |
| #19 | CMake, von 2018, offene Review-Punkte, unter Windows fest eingetragene Konfiguration |
| #132 | CMake, vollständiger als #19, aber laut Autor 8 fehlschlagende Tests unter Windows |

Zu CMake: Ein zweites Build-System müsste bei jeder Änderung an `configure.ac` nachgezogen werden. Falls CMake
gebraucht wird, ist #132 die bessere Grundlage.

## Vorgeschlagenes Vorgehen

1. **Falsche oder fehlende Ergebnisse:** #181, #182, #183, #184, #185, #187, dazu #70.
2. **Abstürze:** #177, #178, #179 und der Einzeiler aus #159.
3. **Leistung und Portabilität:** #168, #171, #180 und die `getpagesize`-Korrektur aus #106.
4. **Windows:** #147 und #167, erst wenn eine Windows-Testumgebung vorhanden ist, etwa ein CI-Lauf mit MinGW.
5. **Optional:** #92 und #100.

Hinweise zur Umsetzung:

- Je PR ein `git cherry-pick -x`, damit Autor und Herkunft erhalten bleiben.
- Übernimmt Upstream einen PR später in veränderter Form, sind beim Abgleich Konflikte zu erwarten. Am ehesten
  betrifft das #183. Ein eigener Branch für die Übernahmen hält `master` deckungsgleich mit Upstream.
- Für #181, #183, #185 und #187 fehlen Tests. Die Reproduktionen aus dieser Prüfung eignen sich als Vorlage.
