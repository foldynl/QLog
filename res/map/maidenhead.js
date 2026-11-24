(function () {
  'use strict';

  const gridColor = 'rgba(255, 0, 0, 0.5)';
  const divisions = [18, 10, 24, 10, 24];
  const pairsAtZoom = [1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5];
  const rowsPerDegree = [0.1, 1, 24, 240, 5760];
  const labelSize = [0, 10, 12, 16, 20, 26, 12, 16, 24, 36, 12, 14, 20, 36, 60, 12, 20, 36, 60, 12, 24];
  const labelOffset = [8, 8, 8, 8, 10, 14, 6, 8, 8, 8, 1.4, 2.5, 3, 3.5, 4, 4, 3.5, 3.5, 3, 1.8, 1.6];

  function locator(column, row, pairs) {
    let result = '';
    for (let pair = pairs - 1; pair >= 0; --pair) {
      const radix = divisions[pair];
      const x = column % radix;
      const y = row % radix;
      const letters = pair % 2 === 0;
      result = (letters ? String.fromCharCode(65 + x, 65 + y) : String(x) + String(y)) + result;
      column = Math.floor(column / radix);
      row = Math.floor(row / radix);
    }
    return result;
  }

  function squareOrigin(grid) {
    return {
      south: (grid.charCodeAt(1) - 65) * 10 + Number(grid[3]) - 90,
      west: (grid.charCodeAt(0) - 65) * 20 + Number(grid[2]) * 2 - 180
    };
  }

  function visibleSquares(squares, bounds) {
    const south = bounds.getSouth();
    const north = bounds.getNorth();
    const west = bounds.getWest();
    const east = bounds.getEast();
    const polygons = [];
    for (const square of squares) {
      const top = square.south + 1;
      if (top <= south || square.south >= north)
        continue;

      // Leaflet's viewport can span the antimeridian or show repeated worlds.
      const offset = 360 * Math.floor((west - square.west) / 360);
      for (let left = square.west + offset; left < east; left += 360) {
        const right = left + 2;
        if (right > west)
          polygons.push([[[square.south, left], [top, left], [top, right], [square.south, right]]]);
      }
    }
    return polygons;
  }

  const GridRenderer = L.SVG.extend({
    getEvents: function () {
      const events = L.SVG.prototype.getEvents.call(this);
      // Rebase the renderer when its buffered geometry is replaced, including during a drag.
      const rebase = events.moveend;
      events.maidenheadviewchange = event => {
        if (event.renderer === this)
          rebase.call(this);
      };
      delete events.moveend;
      return events;
    }
  });

  L.MaidenheadGrid = L.LayerGroup.extend({
    options: {
      drawReference: true,
      pane: 'maidenheadStatusPane'
    },

    initialize: function (options) {
      L.Util.setOptions(this, options);
      this.reference = L.layerGroup();
      this.status = L.layerGroup();
      this.renderer = new GridRenderer({pane: this.options.pane});
      this.confirmed = [];
      this.worked = [];
      this.coverage = null;
      L.LayerGroup.prototype.initialize.call(this, [this.status, this.reference]);
    },

    getEvents: function () {
      // Leaflet can reset the SVG clipping bounds even without a change of zoom.
      return {
        viewprereset: this.invalidateCoverage,
        zoomstart: this.invalidateCoverage,
        move: this.redraw,
        moveend: this.redraw
      };
    },

    invalidateCoverage: function () {
      this.coverage = null;
    },

    onAdd: function (map) {
      L.LayerGroup.prototype.onAdd.call(this, map);
      map.addLayer(this.renderer);
      this.redraw();
    },

    onRemove: function (map) {
      this.reference.clearLayers();
      this.status.clearLayers();
      map.removeLayer(this.renderer);
      this.coverage = null;
      L.LayerGroup.prototype.onRemove.call(this, map);
    },

    setStatus: function (confirmed, worked) {
      this.confirmed = confirmed.map(squareOrigin);
      this.worked = worked.map(squareOrigin);
      this.status.clearLayers();
      this.redrawStatus();
    },

    redraw: function (event) {
      if (!this._map || (event && (event.flyTo || event.pinch)))
        return;

      const zoom = this._map.getZoom();
      const viewport = this._map.getPixelBounds();
      if (this.coverage && this.coverageZoom === zoom && this.coverage.contains(viewport))
        return;

      // Stay within the SVG renderer's padding and cap extra work on large screens.
      const padding = viewport.getSize().multiplyBy(this.renderer.options.padding);
      const margin = L.point(Math.min(64, Math.floor(padding.x)), Math.min(64, Math.floor(padding.y)));
      this.coverage = L.bounds(viewport.min.subtract(margin), viewport.max.add(margin));
      this.coverageZoom = zoom;
      this.coverageBounds = L.latLngBounds(this._map.unproject(this.coverage.getBottomLeft()),
                                          this._map.unproject(this.coverage.getTopRight()));

      this.status.clearLayers();
      this.reference.clearLayers();
      this._map.fire('maidenheadviewchange', {renderer: this.renderer});
      this.redrawStatus();
      if (this.options.drawReference)
        this.redrawReference();
    },

    redrawStatus: function () {
      if (!this.coverage)
        return;

      const addFill = (squares, fillColor) => {
        const polygons = visibleSquares(squares, this.coverageBounds);
        if (polygons.length) {
          const fill = L.polygon(polygons, {
            stroke: false,
            fillColor,
            fillOpacity: 0.8,
            // Simplification can collapse a one-pixel square to a line at low zoom.
            smoothFactor: 0,
            interactive: false,
            renderer: this.renderer
          });
          this.status.addLayer(fill);
          fill.bringToBack();
        }
      };
      addFill(this.worked, '#ffff00');
      addFill(this.confirmed, '#00f78c');
    },

    redrawReference: function () {
      const bounds = this.coverageBounds;
      const south = Math.max(-85, bounds.getSouth());
      const north = Math.min(85, bounds.getNorth());
      if (south >= north)
        return;

      const zoom = Math.max(1, Math.min(20, Math.floor(this.coverageZoom)));
      const pairs = pairsAtZoom[zoom];
      const rows = rowsPerDegree[pairs - 1];
      const columns = rows / 2;
      const firstRow = Math.floor((south + 90) * rows);
      const lastRow = Math.ceil((north + 90) * rows);
      const firstColumn = Math.floor((bounds.getWest() + 180) * columns);
      const lastColumn = Math.ceil((bounds.getEast() + 180) * columns);
      const worldColumns = Math.round(360 * columns);
      const lines = [];

      for (let column = firstColumn; column <= lastColumn; ++column) {
        const west = column / columns - 180;
        lines.push([[firstRow / rows - 90, west], [lastRow / rows - 90, west]]);
      }
      for (let row = firstRow; row <= lastRow; ++row) {
        const latitude = row / rows - 90;
        lines.push([[latitude, firstColumn / columns - 180], [latitude, lastColumn / columns - 180]]);
      }
      this.reference.addLayer(L.polyline(lines, {color: gridColor, weight: 1, interactive: false,
                                                 renderer: this.renderer}));

      const dx = 0.5 - 0.5 / labelOffset[zoom];
      const dy = 0.5 + (zoom === 1 ? 2 : 0.1) / labelOffset[zoom];
      for (let column = firstColumn; column < lastColumn; ++column) {
        const wrappedColumn = (column % worldColumns + worldColumns) % worldColumns;
        const longitude = (column + dx) / columns - 180;
        for (let row = firstRow; row < lastRow; ++row) {
          const text = locator(wrappedColumn, row, pairs);
          const icon = L.divIcon({className: 'my-div-icon',
            html: '<span style="color:' + gridColor + ';font-size:' + labelSize[zoom]
                + 'px;font-weight:900">' + text + '</span>'});
          this.reference.addLayer(L.marker([(row + dy) / rows - 90, longitude], {icon, interactive: false}));
        }
      }
    }
  });
}());
