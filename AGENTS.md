# Arbeitsregeln für OpenTwin

## Repository-Struktur

- Das Repository `OpenTwin` enthält die eigenen Projektdateien. Der Code ist in Bibliotheken (`Libraries`) und eigenständige Dienste (`Services`) gegliedert.
- Drittanbieterkomponenten einschließlich ihrer mitgelieferten Lizenzdateien gehören in das separate Repository `ThirdParty`. Lege keine Drittanbieterdateien in `OpenTwin` ab. Build- und Konfigurationsdateien in `OpenTwin` dürfen auf Abhängigkeiten in `ThirdParty` verweisen.

## Coding-Stil

- Halte dich bei Änderungen an den vorhandenen Stil der jeweiligen Library oder des jeweiligen Service. Orientiere dich am umliegenden Code bei Namensgebung, Formatierung und Dateistruktur.

## Build und Tests

- Verwende für den Build eines einzelnen Moduls das vorhandene Skript im jeweiligen Modulverzeichnis, beispielsweise `build.bat`.
- Verwende bei MSVC-Debug-Builds innerhalb der Sandbox automatisch `/Z7`, um den PDB-Server-Fehler C1902 zu vermeiden. Hänge `/Z7` nur für den jeweiligen Debug-Build an die Umgebungsvariable `_CL_` an (in PowerShell `$env:_CL_ = "$env:_CL_ /Z7".Trim()`). Verwende dafür einen separaten Prozess oder stelle anschließend den ursprünglichen Wert wieder her. Ändere keine Projekteinstellungen oder Build-Skripte. Release-Builds und Builds außerhalb der Sandbox bleiben unverändert.
- Für einen Gesamttest führe in `Scripts/BuildAndTest` zuerst `BuildAll.bat` aus, um alle Libraries und Services zu bauen. Führe nach erfolgreichem Build `CreateDeployment.bat` aus, um das Deployment-Verzeichnis für den Gesamttest zu erstellen.

## Lokale Änderungen

- Nimm Änderungen ausschließlich lokal in den betroffenen Repositories vor. Der Nutzer prüft und committet sie selbst. Erstelle keine Commits und pushe keine Änderungen.
