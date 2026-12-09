# Arbeitsregeln für OpenTwin

## Repository-Struktur

- Das Repository `OpenTwin` enthält die eigenen Projektdateien. Der Code ist in Bibliotheken (`Libraries`) und eigenständige Dienste (`Services`) gegliedert.
- Drittanbieterkomponenten einschließlich ihrer mitgelieferten Lizenzdateien gehören in das separate Repository `ThirdParty`. Lege keine Drittanbieterdateien in `OpenTwin` ab. Build- und Konfigurationsdateien in `OpenTwin` dürfen auf Abhängigkeiten in `ThirdParty` verweisen.

## Coding-Stil

- Halte dich bei Änderungen an den vorhandenen Stil der jeweiligen Library oder des jeweiligen Service. Orientiere dich am umliegenden Code bei Namensgebung, Formatierung und Dateistruktur.

## Build und Tests

- Verwende für den Build eines einzelnen Moduls das vorhandene Skript im jeweiligen Modulverzeichnis, beispielsweise `build.bat`.
- Für einen Gesamttest führe in `Scripts/BuildAndTest` zuerst `BuildAll.bat` aus, um alle Libraries und Services zu bauen. Führe nach erfolgreichem Build `CreateDeployment.bat` aus, um das Deployment-Verzeichnis für den Gesamttest zu erstellen.

## Lokale Änderungen

- Nimm Änderungen ausschließlich lokal in den betroffenen Repositories vor. Der Nutzer prüft und committet sie selbst. Erstelle keine Commits und pushe keine Änderungen.
