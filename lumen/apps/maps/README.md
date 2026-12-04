# Maps

- Search for a place (name or street), select a result, and swipe the map after it loads. The minus/plus buttons change scale. Cached tiles appear first; new tiles load from the center of the current view outward. While waiting or if street tiles are unavailable, Maps shows a bundled world overview with the current map center marked. Retry street tiles when the connection is back. That overview is not a street map; download an area in advance to see its streets without Wi-Fi.
- Under **Route**, choose start and destination and select Drive, Bike or Walk. The current map center or pinned search result can be used as the start, and Swap reverses the endpoints. The map shows the route, distance and estimated time. This is a route preview, not GPS navigation.
- To save a neighborhood, zoom in and tap **Save this area**. Use **Offline areas** to reopen or delete the download. Up to eight named areas, each about 240 KiB maximum. In an offline area, you can zoom and pan within its saved bounds. It contains streets, paths and selected rail and water lines; online map tiles, search, and route calculation are not part of the download.

## Services

The bundled world overview is made with [Natural Earth](https://www.naturalearthdata.com/downloads/110m-physical-vectors/110m-land/) 1:110m Land, public-domain [vector data](https://www.naturalearthdata.com/about/terms-of-use/). The pinned archive and build steps are recorded in `world_overview.py`.

The online map loads only visible tiles from [OpenStreetMap's tile service](https://operations.osmfoundation.org/policies/tiles/), bearing LUMEN's identifying user agent. Its small seven-day on-disk display cache is separate from the offline feature, which requests raw road vectors instead of prefetching tiles. Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL.

Explicit searches send the typed place to [Photon's public API](https://github.com/komoot/photon). Routes send the selected endpoints to [FOSSGIS's OSRM service](https://routing.openstreetmap.de/about.html); it may log a route request. An explicit offline download sends the visible map bounds to [Dresel Systems Overpass](https://ovp.dresel.systems/) for most of Europe, or [Private.coffee Overpass](https://overpass.private.coffee/) globally. Public services have no uptime guarantee; if a densely mapped area exceeds the per-download limit, zoom further and try again. No accounts or location permissions are used.

Fixture integration test after building the host package:

```sh
python3 lumen/apps/maps/test_maps.py
```
