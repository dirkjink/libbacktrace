# Branch `upstream-fixes`

Dieser Branch ist dauerhaft. Er enthält libbacktrace in der Fassung des Original-Repos **plus** geprüfte
Fehlerkorrekturen, die dort noch nicht aufgenommen sind.

| | |
|---|---|
| Original-Repo | <https://github.com/ianlancetaylor/libbacktrace> |
| Ausgangspunkt | `0b9b49cf4a2c9229fc052d6716e1528b2f23e91a` (03.09.2026) |
| Angelegt | 24.12.2026 |

## Warum ein eigener Branch

Upstream nimmt Änderungen nur langsam auf; manche Pull Requests sind seit Jahren offen. Hier stehen die Korrekturen
schon vorher zur Verfügung. `master` bleibt dabei ein unveränderter Spiegel des Original-Repos, sodass jederzeit
erkennbar ist, worin sich dieser Fork unterscheidet:

```sh
git log --no-merges master..upstream-fixes
git diff master...upstream-fixes
```

## Was hierher gehört

- Offene Upstream-PRs, die geprüft und für gut befunden wurden
- Eigene Korrekturen zu offenen Upstream-Issues
- Tests und Dokumentation zu diesen Korrekturen

**Nicht hierher gehören** neue Funktionen ohne Bezug zu einem Upstream-PR oder -Issue, reine Umformatierungen und
ungeprüfte Änderungen. Je kleiner die Abweichung, desto einfacher bleibt der Abgleich mit Upstream.

Die Auswahl ist hier begründet:

- [UPSTREAM-PRS.md](UPSTREAM-PRS.md): Bewertung der offenen Pull Requests
- [UPSTREAM-ISSUES.md](UPSTREAM-ISSUES.md): Bewertung der offenen Issues mit Lösungswegen

## Regeln

1. **Ein Commit je Korrektur.** Die Nachricht nennt den Upstream-PR oder das Issue mit vollständiger URL.
2. **Herkunft erhalten.** Fremde PRs mit `git cherry-pick -x` übernehmen, damit Autor und Original-Commit sichtbar
   bleiben. Anpassungen kommen in einen eigenen Commit.
3. **Getestet.** Vor jedem Commit muss `make check` bestehen. Wo möglich, kommt ein Test für den Fehler hinzu.
4. **Keine umgeschriebene Historie.** Kein Rebase und kein Force-Push, da andere auf dem Branch aufbauen können.
5. **Tabelle pflegen.** Jede Korrektur wird unten eingetragen.

## Abgleich mit Upstream

Zuerst `master` auf den Upstream-Stand bringen, dann in diesen Branch mergen:

```sh
git fetch https://github.com/ianlancetaylor/libbacktrace.git master
git switch master && git merge --ff-only FETCH_HEAD
git switch upstream-fixes && git merge master
```

Hat Upstream eine Korrektur selbst aufgenommen, gilt bei Konflikten die Upstream-Fassung. Der Eintrag in der Tabelle
erhält dann den Status „in Upstream“. Enthält Upstream alle Korrekturen, wird der Branch nicht mehr gebraucht.

## Enthaltene Korrekturen

Bisher keine. Der Quellcode entspricht noch dem Ausgangspunkt.

| Upstream | Korrektur | Commit | Status |
|---|---|---|---|
