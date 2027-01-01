# Generoidut kuvaukset / Generated descriptions

Älä muokkaa näitä tiedostoja käsin. `openapi.json`, `asyncapi.json` ja ohjesivu `docs.html`
(`GET /api/docs`, V-SPEC-6) tuotetaan tiedostoista `doc/api/openapi.yaml` ja
`doc/api/asyncapi.yaml`:

```
python -I doc/api/tools/kuvaukset.py tuota
```

Komento myös validoi lähteet (vaatimus V-TST-7). HkKisaWin ja ViestiWin sulauttavat YAML- ja
JSON-tiedostot sek� ohjesivun resursseina (`TPsource/V52/Tp/RestApi.rc`, V-SPEC-2). `build-gui.ps1` ja CI
ajavat `kuvaukset.py tarkista`, joka keskeyttää käännöksen, jos nämä tiedostot eivät vastaa
lähteitä.

Do not edit these files by hand. They (and the page of GET /api/docs, V-SPEC-6) are generated from the
YAML sources with the command above, which also validates them (V-TST-7). The GUI programs embed them as resources
(V-SPEC-2); `build-gui.ps1` and CI stop if they are out of date.
