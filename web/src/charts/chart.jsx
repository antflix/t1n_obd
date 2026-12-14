import * as echarts from 'echarts/core';
import {LineChart, ScatterChart, BarChart, HeatmapChart, GaugeChart, CustomChart, BoxplotChart} from 'echarts/charts';
import {GridComponent, TooltipComponent, LegendComponent, DataZoomComponent, MarkLineComponent, MarkAreaComponent,
  VisualMapComponent, ToolboxComponent, BrushComponent, TitleComponent, AxisPointerComponent, MarkPointComponent} from 'echarts/components';
import {CanvasRenderer} from 'echarts/renderers';
import {useEffect, useRef} from 'preact/hooks';

echarts.use([LineChart, ScatterChart, BarChart, HeatmapChart, GaugeChart, CustomChart, BoxplotChart, GridComponent, TooltipComponent,
  LegendComponent, DataZoomComponent, MarkLineComponent, MarkAreaComponent, VisualMapComponent, ToolboxComponent, BrushComponent,
  TitleComponent, AxisPointerComponent, MarkPointComponent, CanvasRenderer]);

export {echarts};

export function palette() {
  const css = getComputedStyle(document.documentElement), v = n => css.getPropertyValue(n).trim();
  return {
    series: Array.from({length: 10}, (_, i) => v('--series-' + (i + 1))),
    text: v('--text'), muted: v('--text-muted'), faint: v('--text-faint'), border: v('--border'), grid: v('--chart-grid'),
    surface: v('--surface-2'), bg: v('--surface'), accent: v('--accent'), ok: v('--ok'), warn: v('--warn'), bad: v('--bad'),
    font: v('--font')
  };
}

// Shared axis/tooltip styling so every chart reads the same.
export function baseOption(p = palette()) {
  return {
    color: p.series, animation: false, textStyle: {fontFamily: p.font, color: p.muted},
    tooltip: {trigger: 'axis', confine: true, backgroundColor: p.surface, borderColor: p.border, textStyle: {color: p.text, fontSize: 12},
      axisPointer: {type: 'line', lineStyle: {color: p.muted, type: 'dashed'}}},
    grid: {left: 52, right: 16, top: 16, bottom: 28, containLabel: false}
  };
}

export function axisStyle(p = palette()) {
  return {axisLine: {lineStyle: {color: p.border}}, axisTick: {show: false}, axisLabel: {color: p.muted, fontSize: 11, hideOverlap: true},
    splitLine: {lineStyle: {color: p.grid}}, nameTextStyle: {color: p.muted, fontSize: 11}};
}

export function Chart({option, height = 280, group, onReady, className = '', notMerge = true, onEvents}) {
  const el = useRef(null), chart = useRef(null);
  useEffect(() => {
    const instance = echarts.init(el.current, null, {renderer: 'canvas'});
    chart.current = instance;
    if (group) { instance.group = group; echarts.connect(group); }
    const ro = new ResizeObserver(() => instance.resize());
    ro.observe(el.current);
    onReady?.(instance);
    return () => { ro.disconnect(); instance.dispose(); chart.current = null; };
  }, [group]);
  useEffect(() => {
    if (chart.current && option) chart.current.setOption(option, {notMerge, lazyUpdate: true});
  }, [option]);
  useEffect(() => {
    const c = chart.current;
    if (!c || !onEvents) return;
    for (const [name, fn] of Object.entries(onEvents)) c.on(name, fn);
    return () => { for (const [name, fn] of Object.entries(onEvents)) c.off(name, fn); };
  }, [onEvents]);
  return <div ref={el} class={'chart ' + className} style={{height: typeof height === 'number' ? height + 'px' : height}} />;
}

// Tiny inline sparkline (SVG, no chart instance) for cards and tables.
export function Sparkline({values, width = 120, height = 32, color = 'var(--accent)', fill = true}) {
  const v = (values || []).filter(Number.isFinite);
  if (v.length < 2) return <svg class="spark" width={width} height={height} />;
  let min = Math.min(...v), max = Math.max(...v);
  if (max - min < 1e-9) { min -= 1; max += 1; }
  const pts = v.map((y, i) => [i / (v.length - 1) * width, height - 2 - (y - min) / (max - min) * (height - 4)]);
  const d = pts.map((p, i) => (i ? 'L' : 'M') + p[0].toFixed(1) + ' ' + p[1].toFixed(1)).join(' ');
  return (
    <svg class="spark" width={width} height={height} viewBox={`0 0 ${width} ${height}`} preserveAspectRatio="none" aria-hidden="true">
      {fill && <path d={d + ` L${width} ${height} L0 ${height} Z`} fill={color} opacity="0.12" />}
      <path d={d} fill="none" stroke={color} stroke-width="1.6" vector-effect="non-scaling-stroke" stroke-linejoin="round" />
    </svg>
  );
}
