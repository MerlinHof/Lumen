# Maps

- Search for a place, then explore the street map by swiping below the normal LUMEN status bar. The floating minus/plus controls change scale. Cached tiles appear first; new tiles load from the center outward.
- Under **Route**, choose a start and destination by searching or tapping the map. Select Drive, Bike or Walk to see the route line, distance and estimated travel time. Tap the distance/time card to fit the route again. This is a route preview, not GPS navigation.
- While waiting or if street tiles are unavailable, Maps shows a bundled world overview with the current map center marked. Retry street tiles when the connection is back. The overview is not a street map. The offline-area feature has been removed. On upgrading, Maps removes its old saved vector maps while leaving the ordinary street-tile cache and other data alone.

## Services

The bundled world overview is made with [Natural Earth](https://www.naturalearthdata.com/downloads/110m-physical-vectors/110m-land/) 1:110m Land, public-domain [vector data](https://www.naturalearthdata.com/about/terms-of-use/). The pinned archive and build steps are recorded in `world_overview.py`.

The online map loads only visible tiles from [OpenStreetMap's tile service](https://operations.osmfoundation.org/policies/tiles/), bearing LUMEN's identifying user agent. Its small seven-day on-disk display cache reduces repeated traffic. Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL.

Explicit searches send the typed place to [Photon's public API](https://github.com/komoot/photon). Routes send the selected endpoints to [FOSSGIS's OSRM service](https://routing.openstreetmap.de/about.html); it may log a route request. Public services have no uptime guarantee. No accounts or location permissions are used.

Fixture integration test after building the host package:

```sh
python3 lumen/apps/maps/test_maps.py
```
