# Pi touchscreen dashboard: library and layout research

Read-only device inspection confirmed DSI-1 at 800 x 480, landscape, scale 1.
The physical display reports 154 x 86 mm. The current Chromium launcher uses
software rendering (--disable-gpu) and opens both the local HUD and scanner
/pi tabs. Preserve that configuration during dashboard prototyping.

## Recommended candidates

- Framework7 Core: plain JavaScript touch controls, tab navigation, sheets,
  dialogs, segmented controls and dark themes. Use a small component selection
  and the Material theme with animations/translucency disabled. Its templates
  are starting points; the vehicle layout still needs explicit 800 x 480 design.
  https://framework7.io/
  https://framework7.io/docs/custom-build
  https://framework7.io/docs/tabs
  https://framework7.io/kitchen-sink/core/
- Apache ECharts: preferred chart candidate for interactive history and optional
  gauges. Provides touch zoom/pan, legends and tooltips; build only needed
  chart/components and compare Canvas/SVG on the actual software-rendered Pi.
  https://echarts.apache.org/en/feature.html
  https://echarts.apache.org/handbook/en/basics/import/
  https://echarts.apache.org/examples/en/index.html
- uPlot: smaller canvas time-series alternative if chart asset size or Pi
  measurements favor it. Touch zoom/pan needs the supplied plugin approach.
  https://github.com/leeoniya/uPlot
  https://leeoniya.github.io/uPlot/demos/zoom-touch.html

No device performance comparison has been performed. Bundle size will depend
on selected components. Pin and bundle assets for use without internet.

## Proposed screen budget (design targets, not deployed)

28 px status strip + 392 px dashboard content + 60 px bottom navigation = 480 px.
Dashboard content includes padding: one prominent RPM panel, four companion
cards (coolant, charging voltage, rail actual/target, boost actual/target), and
a small secondary strip for speed/transmission information. Use large numeric
readings and restrained gauges. Aim for 48-56 px touch controls. Main dashboard
requires no vertical scrolling; detail lists can scroll within their page.

History uses most of the content area, with explicit touch controls for range,
series selection, zoom reset and closing the picker. Preserve UTC timestamps,
missing intervals, saved min/average/max and units. Prefer separate plots for
unrelated units over crowding many axes onto 800 pixels.

Keep the existing T1NData API client, bounded history requests and shared
freshness/status rules. Rendering stays in Chromium. No browser-generated
measurement history, API polling increase, UART changes or new data backend
is needed for this design work.

Next implementation: an offline 800 x 480 fixture preview using the selected
components, then measure chart interaction and update cost on the real Pi
before replacing its dashboard asset. Firmware and kiosk were not modified
by this research.
