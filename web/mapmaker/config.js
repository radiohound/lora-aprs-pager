// What this copy of the page uses. Change these here: nothing else needs touching.
export const CONFIG = {
  mapData: 'https://tiles.aivu.com/pager-maps/base/20261128/',      // where the public map files are (one folder for each dated copy)
  mapDataDate: '2026-11-28',
  tiles: 'https://tile.openstreetmap.org/{z}/{x}/{y}.png',          // the map you draw on: https://operations.osmfoundation.org/policies/tiles/
  // Place search: OFF while this is empty. The public OpenStreetMap search service may only be used by someone who has read its rules and
  // takes responsibility for keeping them (https://operations.osmfoundation.org/policies/nominatim/): at most 1 search a second from all
  // users together, only when a person asks, no search-as-you-type. Its address is https://nominatim.openstreetmap.org/search
  search: '',
};
