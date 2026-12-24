# Offene Upstream-Issues: Relevanz und Lösungswege

Stand: 24.12.2026. Quelle: `ianlancetaylor/libbacktrace`, 35 offene Issues.
Basis: `master` = `0b9b49cf4a2c9229fc052d6716e1528b2f23e91a`, identisch mit dem Upstream-`master`. Jeder dort offene Fehler betrifft also auch diesen Fork.
Ergänzt den Bericht `UPSTREAM-PRS.md`.

## Ergebnis

| Gruppe | Issues |
|---|---|
| **1. Durch einen PR lösbar** (5) | #65, #139, #155, #170, #186 |
| **2. Eigene Lösung, erprobt** (8) | #60, #72, #91, #134, #149, #152, #154, #163 |
| **3. Windows/macOS: Lösungsweg klar, hier nicht testbar** (5) | #126, #157, #172, #173, #175 |
| **4. Erweiterung oder Dokumentation** (7) | #67, #73, #78, #108, #114, #133, #176 |
| **5. Vorerst kein Handlungsbedarf** (10) | #12, #79, #83, #109, #121, #123, #135, #151, #158, #174 |

Am wichtigsten sind #149 (Absturz und Endlosschleife bei Speichermangel), #60 (falsch übersprungene Frames), #72/#91
(relative Pfade) sowie #155 und #186, die schon durch PRs abgedeckt sind.

**Prüfumfang:** Ubuntu 24.04, GCC 13.3, x86-64. „Erprobt“ heißt: Prototyp gebaut und den Fehler ohne und mit Änderung
verglichen. Die Prototypen zu #60, #72, #149 und #154 bestehen `make check` mit 42 von 42. Windows, macOS, OpenBSD,
ARM und PowerPC standen nicht zur Verfügung.

## 1. Durch einen PR lösbar

| Issue | Problem | Lösung |
|---|---|---|
| #155 | Tiefe Rekursion bei verschachtelten Adressbereichen, Stapelüberlauf in Fibers | PR #183 (iterativ). Nicht #156, der ist fehlerhaft |
| #170 | Sortierung wird quadratisch, 12 s bei großen Go-Programmen | PR #171 |
| #186 | Falsche Symbolnamen bei LLVM-Coverage | PR #187 (noch Entwurf) |
| #139 | Inline-Funktionen fehlen im Vergleich zu `addr2line` | PR #184. Der Melder nennt als Ursache einen leeren Bereich, genau den überspringt der PR |
| #65 | pkg-config-Datei | PR #92 nach Anpassung |

## 2. Eigene Lösung, erprobt

### #149 – Absturz bei Speichermangel
**Ursache:** Schlägt eine Anforderung fehl, gibt `free_line_header` einen NULL-Zeiger frei. Der `mmap`-Allokator
(`mmap.c`) schreibt dann an Adresse 0. Das betrifft DWARF 2 bis 4.
**Vorschlag im Issue:** NULL-Prüfungen in `free_line_header`.
**Besser:** eine Prüfung in `backtrace_free`, wie bei `free`. Sie deckt alle Aufrufer ab:

```c
if (addr == NULL)
  return;
```

**Nachweis:** In 2000 Läufen jeweils ab einer anderen Speicheranforderung Fehler erzeugt. Vorher mindestens
43 Abstürze und zusätzlich Endlosschleifen, nachher keins von beidem.

### #60 – `skip` überspringt zu viele Frames
**Ursache:** `backtrace_full` zählt physische Frames. Sind mehrere Funktionen in einen Frame eingebettet, verschwinden
alle auf einmal. Upstream nennt das Verhalten selbst einen Fehler.
**Lösung:** Nur den eigenen Frame physisch überspringen, alle weiteren über einen vorgeschalteten Callback zählen.
MOREDATA und der Fehler-Callback müssen durchgereicht werden.
**Nachweis** für `main` → `mid` → `inner` (eingebettet), `skip=1`:
vorher `__libc_start_call_main …`, nachher `mid main __libc_start_call_main …`.
**Zu beachten:** Das Verhalten ändert sich für Programme, die den Fehler mit angepassten Werten umgehen.
Übersprungene Frames werden jetzt mit aufgelöst. `backtrace_simple` bleibt unverändert.

### #72 und #91 – Relative statt absoluter Pfade
**Ursache:** Ist das Verzeichnis in der Zeilentabelle selbst relativ (`..`), wird es nicht um das
Kompilierverzeichnis ergänzt.
**Lösung:** Relative Verzeichnisse und Dateinamen mit `comp_dir` verbinden, in `read_v2_paths` und `read_lnct`.
Ausnahme: Ist `comp_dir` selbst relativ, etwa durch `-ffile-prefix-map`, bleibt der Pfad unverändert.
**Nachweis** (DWARF 4 und 5): `../sub/r.c` → `/…/build/../sub/r.c`.
**Zu beachten:** Ausgegebene Pfade ändern sich. Die Änderung berührt dieselbe Stelle wie PR #181 und sollte
nach ihm umgesetzt werden.

### #154 – `b3test_dwz_buildidfull` schlägt sporadisch fehl
**Ursache:** Die Regeln `%_buildid` und `%_buildidfull` schreiben bei parallelem `make` dieselbe Debug-Datei. Ein Test
kann sie halb geschrieben lesen.
**Lösung:** In `install-debuginfo-for-buildid.sh.in` erst in eine temporäre Datei schreiben, dann umbenennen:

```sh
$objcopy --only-keep-debug $src $dst.$$
mv -f $dst.$$ $dst
```

**Nachweis:** Unvollständig gelesene Dateien vorher 4 von 46, nachher 0 von 42. Der Testfehler selbst trat hier nicht
auf, da `dwz` nicht installiert ist.

### #152 – Tests scheitern mit LTO
Reproduziert: 5 Fehler mit `-O3 -flto`. Nur Tests sind betroffen, nicht die Bibliothek. Zwei Ursachen:
- GCC klont Testfunktionen (`f3.constprop.0`). **Lösung:** Attribut `noipa` an den Testfunktionen. Danach bleibt
  1 Fehler. Für Compiler ohne `noipa` absichern.
- `mtest_minidebug` scheitert, weil `global` durch LTO zum lokalen Symbol wird. **Lösung:** siehe #163.

### #163 – `mtest_minidebug` auf powerpc64
**Ursache (Test, nicht Bibliothek):** Der `awk`-Filter in `Makefile.am` übernimmt nur Symbole der Typen `T`, `t` und
`D`. Bei ELFv1 liegen Funktionssymbole in der Datensektion `.opd`, statische haben dort sehr wahrscheinlich Typ `d`
und fallen heraus. Dazu passt, dass nur die statischen Testfunktionen fehlen.
**Lösung:** In `%_minidebug` und `%_minidebug2` zusätzlich `$$2 == "d"` zulassen.
**Nachweis:** Behebt den gleichartigen LTO-Fehler aus #152 auf x86-64. Auf powerpc64 nicht geprüft.

### #134 – `--sysroot` fehlt beim Linken
**Ursache:** Das mitgelieferte, sehr alte `ltmain.sh` verwirft `--sysroot` beim Linken der Shared Library.
**Vorschlag im Issue:** `autoreconf --install --force`, also ein neueres libtool. Das entfernt sich von GCC.
**Besser:** In `ltmain.sh` das Muster `--sysroot=*` in die Liste der durchgereichten Optionen aufnehmen (eine Zeile).
**Nachweis:** Option fehlt vorher im Link-Befehl, nachher ist sie vorhanden.
**Umgehung ohne Änderung:** `CC="gcc --sysroot=…"`.

## 3. Windows und macOS: Lösungsweg klar, hier nicht testbar

**#172 – `make check` bricht unter MSYS2 ab.** Ein Patch von Bruno Haible hängt am Issue: `%_gnudebuglink` und
`%_gnudebuglinkfull` müssen von `%$(EXEEXT)` abhängen. Klein und schlüssig, übernehmen.

**#173 – 9 Testfehler unter MSYS2/x86_64.** Drei Ursachen:
- 5 Tests (`btest`, `dwarf5`, `mtest` und Varianten) finden stets das falsche Symbol `register_frame_ctor`. Das passt
  genau zur falschen Basisadresse bei ASLR, die **PR #167** behebt.
- 2 Tests brauchen `.gnu_debuglink` für PE. Das fehlt (Ansatz: PR #159, überarbeitet). Bis dahin die Tests unter PE
  nicht ausführen.
- 2 Tests (`ttest`) stürzen ab, Ursache offen. Zuerst #175 beheben, dann erneut prüfen.

**#175 – Absturz von `backtrace_print` unter Windows/arm64.** Ursache nicht gesichert. Ein Kandidat ist ein Fehler
im DLL-Benachrichtigungscode (`pecoff.c`), der alle Windows-Varianten betrifft:
- In Zeile 976 wird der Datenzeiger als Fehler-Callback verwendet.
- Der gespeicherte Datenzeiger stammt vom ersten Aufruf. Bei `backtrace_print` zeigt er auf eine lokale Variable, die
  beim späteren Laden einer DLL nicht mehr existiert.

**Lösung:** Im Benachrichtigungscode einen eigenen, leeren Fehler-Callback ohne Datenzeiger verwenden.
Danach auf arm64 mit Debugger prüfen, ob der Absturz weiter besteht.

**#157 – Keine Angaben zu fremden DLLs.** Lösung in zwei Schritten: Modulnamen melden (siehe #108), danach Namen
aus der Exporttabelle als Ersatz für fehlende Symbole lesen.

**#126 – dSYM bei macOS-App-Bundles nicht gefunden.** `macho_add_dsym` sucht nur neben der Programmdatei.
**Lösung:** Wird dort nichts gefunden, den Pfad aufwärts nach `<Name>.app/Contents/MacOS/` durchsuchen und
`<Name>.app.dSYM/Contents/Resources/DWARF/<Programm>` öffnen. Für `.framework` entsprechend. Die vorhandene
UUID-Prüfung verhindert falsche Treffer. Der Melder hat den Zielpfad bestätigt.

## 4. Erweiterung oder Dokumentation

**#176 – Nachträglich mit `dlopen` geladene Bibliotheken.** Reproduziert: Mit bestehendem State wird die Funktion nicht
aufgelöst, mit neuem State schon. Upstream wartet auf eine neue Schnittstelle `dl_events_subscribe`, die es in glibc
noch nicht gibt.
**Eigener Vorschlag:** Bei erfolgloser Suche `_dl_find_object` aufrufen (glibc ab 2.35). Es liefert Pfad und Basisadresse
des Moduls, das dann einmalig per `elf_add` ergänzt wird. Geprüft ist bisher nur, dass die Funktion die nötigen Daten
liefert. Offen sind Sperren bei mehreren Threads und entladene Bibliotheken. Nutzen hoch für Programme mit Plugins.

**#108 – Name der Bibliothek je Frame.** Vorschlag: `struct backtrace_moredata` um ein Feld für den Modulpfad erweitern
und die Version erhöhen. Die Struktur ist ausdrücklich für Erweiterungen gedacht. Das ist einfacher als die im Issue
vorgeschlagenen neuen Funktionen. Bis dahin hilft `dladdr`. Weicht von der Upstream-Schnittstelle ab, daher möglichst
zuerst dort vorschlagen.

**#133 – Betrieb in einer Sandbox.** Geprüft mit `strace`: Nach einem ersten Aufruf öffnet die Bibliothek keine Dateien
mehr, auch nicht für andere Quelldateien. `mmap` kann weiter nötig sein. Lösung: im README dokumentieren, dass vor dem Aktivieren
der Sandbox ein Aufruf von `backtrace_pcinfo` genügt. Eine eigene Preload-Funktion ist entbehrlich.

**#114 – Leerer Backtrace auf ARM 32 Bit.** Dem Programm fehlen Unwind-Daten. Lösung laut Diskussion: Anwendung mit
`-fasynchronous-unwind-tables` (oder `-funwind-tables`) übersetzen. Im README ergänzen.

**#78 – Keine Debug-Informationen unter macOS.** Der Melder hat die Lösung gefunden: `dsymutil <Programm>`
ausführen. Im README ergänzen. Direktes Lesen aus den Objektdateien wäre deutlich aufwendiger.

**#67 und #73 – Versionen und Tags.** Upstream lehnt das ab („always use HEAD“). Dieser Fork kann eigene Tags vergeben,
etwa `v1.0.0-dirkjink.1`. Sinnvoll zusammen mit einem Release-Workflow und nötig für PR #92.

## 5. Vorerst kein Handlungsbedarf

| Issue | Begründung und möglicher Weg |
|---|---|
| #12 | CMake: doppelter Pflegeaufwand. Bei Bedarf PR #132 als Grundlage |
| #79 | debuginfod: Netzwerkzugriff verträgt sich nicht mit Signal-Handlern. Denkbar wäre ein optionaler Callback, der zu einer Build-ID einen Dateideskriptor liefert |
| #151 | Auflösung außerhalb des Prozesses: Upstream sieht das skeptisch. Denkbar: State ohne Selbstanalyse plus Funktion „Datei mit Basisadresse hinzufügen“ |
| #121 | JIT-Code: Weg über die GDB-Schnittstelle `__jit_debug_descriptor` und `elf_add` aus dem Speicher. Hoher Aufwand, spezieller Bedarf |
| #109 | Fehlende Zeilen bei Templates: mit GCC 13 weder im Stand von Juli 2023 noch heute reproduzierbar. Gemeldet mit GCC 10. Vermutlich mit #137 oder PR #183 verwandt |
| #83 | `dl_iterate_phdr` fehlt zur Laufzeit: passt zu unterschiedlicher uClibc auf Build- und Zielsystem, Rückfrage seit 2024 offen |
| #123 | macOS 12: Rest liegt laut Upstream an `dsymutil` ohne DWARF 5. Umgehung: `libbacktrace_cv_lib_dwarf5=no ./configure` |
| #158 | macOS arm64, `DW_FORM_addrx`: tritt beim Melder nicht mehr auf, Ursache unbekannt |
| #135 | OpenBSD: Ein Teil verschwindet mit den GNU-Binutils. 4 Build-ID-Fehler bleiben, Ursache ohne Testsystem offen |
| #174 | Windows arm64: 2 `edtest`-Fehler, zu wenig Angaben. Nach #173 und #175 erneut prüfen |

## Vorgeschlagenes Vorgehen

1. PRs aus Gruppe 1 übernehmen, wie in `UPSTREAM-PRS.md` beschrieben.
2. **Kleine, risikoarme Korrekturen:** #149, #154, #163, #134, #172.
3. **Verhaltensänderungen:** #72/#91 (nach PR #181) und #60, jeweils mit neuem Test.
4. **Dokumentation:** README um #78, #114 und #133 ergänzen.
5. **Testsuite:** LTO-Korrektur #152, sinnvoll als eigener CI-Lauf.
6. **Windows:** #173 und #175 zusammen mit PR #167, sobald eine Windows-Testumgebung (CI) vorhanden ist.
7. **Danach entscheiden:** #176 und #108.

Die Lösungen zu #60, #72, #134, #149, #154 und #163 sind auch für Upstream interessant. Werden sie dort eingereicht
und angenommen, muss der Fork sie nicht dauerhaft pflegen.
