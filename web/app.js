/* ============================================================
   城市通信网络布线优化系统 · Frontend Controller
   This file handles presentation, interaction, SVG drawing and
   animation playback ONLY. All graph algorithms, validation and
   persistence are implemented by the C17 backend and MySQL.
   ============================================================ */
(() => {
  'use strict';

  const $ = (id) => document.getElementById(id);
  const SVG_NS = 'http://www.w3.org/2000/svg';
  const COMP_COLORS = ['#149b86', '#4672d3', '#d8963e', '#8668ca', '#d3606c', '#3b97b3', '#6b9b4a', '#bd74a9'];
  const ROUTE_META = {
    overview: { title: '系统总览', kicker: 'NETWORK PLANNING CONSOLE', enter: enterOverview },
    editor: { title: '网络图编辑', kicker: 'TOPOLOGY & DATA MANAGEMENT', enter: enterEditor },
    algorithm: { title: '算法可视化', kicker: 'ALGORITHM PLAYBACK', enter: enterAlgorithm },
    comparison: { title: '结果与对比', kicker: 'RESULT COMPARISON', enter: enterComparison },
    history: { title: '历史方案', kicker: 'IMMUTABLE SNAPSHOTS', enter: enterHistory },
    data: { title: '数据管理', kicker: 'MYSQL PERSISTENCE', enter: enterData }
  };

  const ALGO_CODE = {
    kruskal: {
      heading: 'Kruskal 核心代码',
      sub: '核心逻辑示意 · 排序 + 并查集',
      lines: [
        'void kruskal(const Graph *g, AlgoResult *res) {',
        '    /* ① 边按 (cost, u, v, id) 升序 */',
        '    merge_sort_edges(order, g->m);',
        '    dsu_init(&dsu, g->n);',
        '    for (int i = 0; i < g->m; i++) {',
        '        int ei = order[i]; Edge *e = &g->edges[ei];',
        '        int ru = dsu_find(&dsu, e->u);',
        '        int rv = dsu_find(&dsu, e->v);',
        '        if (ru != rv) {             /* 不成环 */',
        '            dsu_union_roots(&dsu, ru, rv);',
        '            accept(e); cost += e->cost; /* 接纳 */',
        '        } else {',
        '            reject(e);              /* 已连通，拒绝 */',
        '        }',
        '    }',
        '    finish(res);',
        '}'
      ],
      active: { init: 3, accept: 11, reject: 13, finish: 16 }
    },
    prim: {
      heading: 'Prim 核心代码',
      sub: '核心逻辑示意 · 邻接表 + 小顶堆',
      lines: [
        'void prim(const Graph *g, int start, AlgoResult *res) {',
        '    for (v = 0; v < g->n; v++) key[v] = INF;',
        '    key[start] = 0; visited[start] = 1; cur = start;',
        '    for (;;) {',
        '        for (ei : cur 的邻接边) {          // 扫描邻接边',
        '            if (!visited[to] && e->cost < key[to]) {',
        '                key[to] = e->cost; parent_edge[to] = ei;',
        '                heap_push(&heap, {e->cost, to, cur, ei});',
        '            } else reject(e);             // 不松弛',
        '        }',
        '        if (heap_is_empty(&heap)) break;  // 当前分量完成',
        '        HeapItem it = heap_pop(&heap);',
        '        if (visited[v] || it.cost != key[v]) continue;',
        '        visited[v] = 1; accept(e); cost += e->cost;',
        '    }',
        '    finish(res);',
        '}'
      ],
      active: { init: 2, select: 3, relax: 8, reject: 9, discard: 13, accept: 14, component_done: 11, finish: 16 }
    }
  };

  const state = {
    health: null,
    graph: null,
    dashboard: null,
    route: 'overview',
    initialized: false,
    routeSeq: 0,
    runCache: new Map(),
    overviewHighlight: null,
    editor: { selectedCityId: null, selectedRoadId: null, view: { x: 0, y: 0, w: 1000, h: 640 }, drag: null, pan: null, pointerBound: false },
    algo: { algorithm: 'kruskal', results: { kruskal: null, prim: null }, stepIndex: -1, playing: false, timer: null, speedMs: 850, startCityId: null, runSeq: 0 },
    comparison: { view: 'kruskal', startCityId: null, loading: false },
    history: { runs: [], filter: 'all' },
    confirmResolver: null,
    booted: false
  };

  class ApiError extends Error {
    constructor(message, status = 0, code = 'NETWORK_ERROR', field = '', payload = null) {
      super(message);
      this.name = 'ApiError'; this.status = status; this.code = code; this.field = field; this.payload = payload;
    }
  }

  async function api(path, options = {}) {
    let res;
    try {
      res = await fetch(path, { cache: 'no-store', ...options });
    } catch (err) {
      throw new ApiError('无法连接本地服务。请确认 citywire_server 仍在运行，然后重试。', 0, 'NETWORK_ERROR');
    }
    let data = null;
    try { data = await res.json(); } catch (err) { /* handled below */ }
    if (!res.ok || !data || data.ok !== true) {
      const info = (data && data.error) || {};
      throw new ApiError(info.message || ('请求失败（HTTP ' + res.status + '）'), res.status, info.code || 'HTTP_ERROR', info.field || '', data);
    }
    return data;
  }
  function apiJson(path, method, body) {
    return api(path, { method, headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body === undefined ? {} : body) });
  }

  /* ---------------- DOM helpers ---------------- */
  function clear(el) { if (el) { while (el.firstChild) el.removeChild(el.firstChild); } }
  function h(tag, props, ...children) {
    const el = document.createElement(tag);
    if (props) {
      for (const [k, v] of Object.entries(props)) {
        if (v === null || v === undefined || v === false) continue;
        if (k === 'class') el.className = v;
        else if (k === 'text') el.textContent = v;
        else if (k === 'html') el.innerHTML = v;
        else if (k === 'dataset') Object.assign(el.dataset, v);
        else if (k === 'style') Object.assign(el.style, v);
        else if (k.startsWith('on') && typeof v === 'function') el.addEventListener(k.slice(2).toLowerCase(), v);
        else if (v === true) el.setAttribute(k, '');
        else el.setAttribute(k, String(v));
      }
    }
    appendChildren(el, children);
    return el;
  }
  function appendChildren(el, children) {
    for (const c of children) {
      if (c === null || c === undefined || c === false) continue;
      if (Array.isArray(c)) appendChildren(el, c);
      else if (c instanceof Node) el.appendChild(c);
      else el.appendChild(document.createTextNode(String(c)));
    }
  }
  function svgEl(tag, attrs, text) {
    const el = document.createElementNS(SVG_NS, tag);
    if (attrs) for (const [k, v] of Object.entries(attrs)) {
      if (v === null || v === undefined || v === false) continue;
      el.setAttribute(k, String(v));
    }
    if (text !== undefined) el.textContent = String(text);
    return el;
  }
  function setText(id, text) { const el = $(id); if (el) el.textContent = text; }
  function show(el, visible) { if (el) el.hidden = !visible; }
  function round2(v) { return Math.round((Number(v) + Number.EPSILON) * 100) / 100; }
  function clamp(v, lo, hi) { return Math.min(hi, Math.max(lo, v)); }
  function escapeRegExp(s) { return String(s).replace(/[{}.*+?^$()|[\]\\]/g, '\\$&'); }

  function fmtCost(n) { return Number(n || 0).toFixed(2); }
  function fmtInt(n) { return Number(n || 0).toLocaleString('en-US'); }
  function fmtElapsed(ms) {
    const v = Number(ms || 0);
    if (v < 0.01) return v.toFixed(4) + ' ms';
    if (v < 1) return v.toFixed(3) + ' ms';
    if (v < 100) return v.toFixed(2) + ' ms';
    return v.toFixed(1) + ' ms';
  }
  function fmtTimestamp(ts) { return ts ? String(ts).replace(/\.\d+$/, '') : '—'; }
  function shortTimestamp(ts) {
    if (!ts) return { date: '—', time: '' };
    const s = String(ts);
    return { date: s.slice(0, 10), time: s.slice(11, 19) };
  }
  function componentColor(comp) {
    const i = Math.abs(Number(comp || 1) - 1) % COMP_COLORS.length;
    return COMP_COLORS[i];
  }
  function algorithmLabel(alg) { return alg === 'prim' ? 'Prim' : 'Kruskal'; }
  function resultKindLabel(r) {
    if (!r) return '未运行';
    if (r.result_kind === 'empty') return '空图';
    if (r.result_kind === 'trivial') return '单城市';
    return r.connected ? '最小生成树' : '最小生成森林';
  }
  function currentFingerprint() { return state.graph && state.graph.stats ? state.graph.stats.fingerprint : ''; }
  function getCityByIndex(graph, index) { return graph && graph.cities ? graph.cities[index] : undefined; }
  function getRoadByIndex(graph, index) { return graph && graph.roads ? graph.roads[index] : undefined; }

  /* ---------------- Toasts / fatal overlay ---------------- */
  function toast(message, kind = 'success', duration = 4400) {
    const host = $('toastHost'); if (!host) return;
    const mark = kind === 'error' ? '!' : (kind === 'info' ? 'i' : '✓');
    const el = h('div', { class: 'toast ' + (kind === 'success' ? '' : kind), role: kind === 'error' ? 'alert' : 'status' }, h('span', { class: 'toast-mark', text: mark }), h('span', { text: message }));
    host.appendChild(el);
    const remove = () => { el.classList.add('out'); setTimeout(() => el.remove(), 280); };
    setTimeout(remove, duration);
    el.addEventListener('click', remove);
  }
  function handleActionError(err, fallback = '操作没有完成') {
    console.error(err);
    if (err && err.code === 'DB_UNAVAILABLE') showFatalError(err);
    else toast((err && err.message) || fallback, 'error');
  }
  function showFatalError(err) {
    const isDb = err && err.code === 'DB_UNAVAILABLE';
    const isNet = err && err.code === 'NETWORK_ERROR';
    setStatusPill('error', isDb ? '数据库不可用' : '服务不可用');
    $('fatalTitle').textContent = isDb ? '数据库尚未就绪' : (isNet ? '无法连接本地服务' : '系统暂时不可用');
    $('fatalKicker').textContent = isDb ? 'DATABASE CHECK' : 'SYSTEM CHECK';
    $('fatalMessage').textContent = (err && err.message) || '系统遇到未知问题，请检查服务日志。';
    $('fatalHelp').textContent = isDb
      ? '请按以下顺序检查：\n1. MySQL 服务是否正在运行（本机服务名 MySQL96）；\n2. 环境变量 CITYWIRE_DB_HOST / PORT / NAME / USER / PASSWORD 是否指向正确的数据库连接；\n3. 未设置环境变量时，检查项目根目录 config.ini 的 [database] 段（host/port/name/user/password）；\n4. 是否已执行 database/schema.sql 与 database/seed.sql；\n5. 修复后点击下方“重新检查连接”。'
      : '请确认 citywire_server 后端已启动（在 CLion 中 Run citywire_server），再点击“重新检查连接”。\n若用命令行，可查看 Run 控制台的启动日志。';
    $('fatalOverlay').hidden = false;
  }
  function hideFatalOverlay() { $('fatalOverlay').hidden = true; }
  function setStatusPill(mode, text) {
    const el = $('dbStatus'); if (!el) return;
    el.classList.toggle('is-error', mode === 'error');
    el.classList.toggle('is-warn', mode === 'warn');
    setText('dbStatusText', text);
  }
  function updateDbStatus() {
    const hlt = state.health;
    if (!hlt || !hlt.database || !hlt.database.connected) { setStatusPill('error', '数据库不可用'); return; }
    setStatusPill('ok', 'MySQL 已连接');
    $('dbStatus').title = 'MySQL ' + (hlt.database.server_version || '') + ' · ' + (hlt.database.name || '') + ' · utf8mb4';
  }

  /* ---------------- Bootstrap, routing, data refresh ---------------- */
  let booting = false;
  async function bootstrapApp() {
    if (booting) return;
    booting = true;
    setStatusPill('warn', '正在连接…');
    try {
      const health = await api('/api/health');
      state.health = health;
      updateDbStatus();
    } catch (err) {
      showFatalError(err);
      booting = false;
      return;
    }
    try {
      const [graph, dashboard] = await Promise.all([api('/api/graph'), api('/api/dashboard')]);
      state.graph = graph; state.dashboard = dashboard;
      hideFatalOverlay();
      afterGraphChanged();
      state.initialized = true;
      await handleRoute();
    } catch (err) {
      console.error(err);
      showFatalError(err);
    } finally {
      booting = false;
    }
  }

  function parseRoute() {
    const raw = (location.hash || '').replace(/^#\/?/, '').split('?')[0].toLowerCase();
    return ROUTE_META[raw] ? raw : 'overview';
  }
  async function handleRoute() {
    if (!state.initialized) return;
    const route = parseRoute();
    state.route = route;
    const meta = ROUTE_META[route];
    document.querySelectorAll('.page').forEach((p) => p.classList.toggle('active', p.id === 'page-' + route));
    document.querySelectorAll('.nav-link').forEach((a) => {
      const active = a.dataset.route === route;
      a.classList.toggle('active', active);
      if (active) a.setAttribute('aria-current', 'page'); else a.removeAttribute('aria-current');
    });
    setText('pageTitle', meta.title);
    setText('pageKicker', meta.kicker);
    document.title = meta.title + ' · 城市通信网络布线优化系统';
    document.body.classList.remove('nav-open');
    const token = ++state.routeSeq;
    try { await meta.enter(token); } catch (err) { if (token === state.routeSeq) handleActionError(err); }
  }
  function navigate(route) {
    const target = '#/' + route;
    if (location.hash === target) handleRoute(); else location.hash = target;
  }

  function afterGraphChanged() {
    const g = state.graph;
    if (!g) return;
    const cityIds = new Set(g.cities.map((c) => c.id));
    const roadIds = new Set(g.roads.map((r) => r.id));
    if (!cityIds.has(state.editor.selectedCityId)) state.editor.selectedCityId = null;
    if (!roadIds.has(state.editor.selectedRoadId)) state.editor.selectedRoadId = null;
    state.overviewHighlight = null;
    populateStartSelects();
    if (state.route === 'data') renderDataTables();
  }
  async function refreshGraphAndDashboard(options = {}) {
    const [graph, dashboard] = await Promise.all([api('/api/graph'), api('/api/dashboard')]);
    state.graph = graph; state.dashboard = dashboard;
    if (options.health) { state.health = await api('/api/health'); updateDbStatus(); }
    afterGraphChanged();
  }
  async function refreshHealth() { state.health = await api('/api/health'); updateDbStatus(); }

  function populateStartSelects() {
    const g = state.graph;
    const cities = g && g.cities ? g.cities : [];
    const ids = new Set(cities.map((c) => c.id));
    if (!ids.has(state.algo.startCityId)) state.algo.startCityId = cities.length ? cities[0].id : null;
    if (!ids.has(state.comparison.startCityId)) state.comparison.startCityId = state.algo.startCityId;
    for (const [id, value] of [['algoStartSelect', state.algo.startCityId], ['compareStartSelect', state.comparison.startCityId]]) {
      const sel = $(id); if (!sel) continue;
      clear(sel);
      if (!cities.length) sel.appendChild(h('option', { value: '', text: '暂无城市' }));
      else cities.forEach((c) => sel.appendChild(h('option', { value: String(c.id), text: c.name + '（' + c.code + '）' })));
      sel.value = value == null ? '' : String(value);
      sel.disabled = cities.length === 0 || (id === 'algoStartSelect' && state.algo.algorithm === 'kruskal');
    }
  }

  function getLatestCurrentSummary(algorithm) {
    const d = state.dashboard;
    if (!d || !d.latest_by_algorithm) return null;
    const s = d.latest_by_algorithm[algorithm];
    if (!s || s.graph_fingerprint !== currentFingerprint()) return null;
    return s;
  }
  function newestSummary() {
    const d = state.dashboard;
    if (!d) return null;
    const k = d.latest_by_algorithm && d.latest_by_algorithm.kruskal;
    const p = d.latest_by_algorithm && d.latest_by_algorithm.prim;
    if (k && p) return Number(k.id) > Number(p.id) ? k : p;
    return k || p || null;
  }
  async function getRunDetail(id, options = {}) {
    const key = String(id);
    if (!options.force && state.runCache.has(key)) return state.runCache.get(key);
    const data = await api('/api/runs/' + encodeURIComponent(id));
    const entry = { run: data.run, result: data.result };
    state.runCache.set(key, entry);
    return entry;
  }

  /* ---------------- Static topology drawing (overview / history / comparison) ---------------- */
  function ensureSvg(container, cls) {
    let svg = container.querySelector('svg.topology-svg');
    if (!svg) { clear(container); svg = svgEl('svg', { class: 'topology-svg ' + (cls || ''), viewBox: '0 0 1000 640', preserveAspectRatio: 'xMidYMid meet', 'aria-hidden': 'true' }); container.appendChild(svg); }
    return svg;
  }

  function edgeLabelGeometry(a, b, text, offset) {
    const dx = b.x - a.x, dy = b.y - a.y;
    const len = Math.hypot(dx, dy) || 1;
    let nx = -dy / len, ny = dx / len;
    if (ny > 0) { nx = -nx; ny = -ny; }
    const off = offset === undefined ? 13 : offset;
    return { x: (a.x + b.x) / 2 + nx * off, y: (a.y + b.y) / 2 + ny * off, w: Math.max(31, text.length * 6.4 + 12) };
  }

  function drawStaticTopology(svg, cities, roads, labels, selectedEdges, options = {}) {
    svg.replaceChildren();
    svg.setAttribute('viewBox', '0 0 1000 640');
    svg.setAttribute('preserveAspectRatio', 'xMidYMid meet');
    const selected = selectedEdges instanceof Set ? selectedEdges : new Set(selectedEdges || []);
    const labelMode = options.labelMode || 'none';
    const edgeLayer = svgEl('g', { class: 'static-edges' });
    const labelLayer = svgEl('g', { class: 'static-edge-labels' });
    const nodeLayer = svgEl('g', { class: 'static-nodes' });
    svg.appendChild(edgeLayer); svg.appendChild(labelLayer); svg.appendChild(nodeLayer);

    roads.forEach((r, i) => {
      const a = cities[r.u_index], b = cities[r.v_index];
      if (!a || !b) return;
      const idx = r.index === undefined ? i : r.index;
      const isSel = selected.has(idx);
      edgeLayer.appendChild(svgEl('line', { x1: a.x, y1: a.y, x2: b.x, y2: b.y, class: 'topo-edge' + (isSel ? ' selected' : '') + ((options.dimUnselected && !isSel) ? ' faint' : ''), 'data-edge-index': idx }));
      if (labelMode === 'all' || (labelMode === 'selected' && isSel)) {
        const text = fmtCost(r.cost);
        const geo = edgeLabelGeometry(a, b, text);
        const group = svgEl('g', { class: 'topo-edge-label' + (isSel ? ' selected' : ''), transform: 'translate(' + geo.x.toFixed(2) + ' ' + geo.y.toFixed(2) + ')' });
        group.appendChild(svgEl('rect', { class: 'label-bg', x: (-geo.w / 2).toFixed(2), y: '-10', width: geo.w.toFixed(2), height: '20', rx: '6' }));
        group.appendChild(svgEl('text', { x: '0', y: '0.5' }, text));
        labelLayer.appendChild(group);
      }
    });
    cities.forEach((c, i) => {
      const comp = labels && labels[i] ? labels[i] : 1;
      const g = svgEl('g', { class: 'topo-node', transform: 'translate(' + c.x + ' ' + c.y + ')', 'data-city-index': i });
      g.style.setProperty('--node-color', componentColor(comp));
      g.appendChild(svgEl('circle', { class: 'node-halo', r: '29', cx: '0', cy: '0' }));
      g.appendChild(svgEl('circle', { class: 'node-circle', r: '19', cx: '0', cy: '0' }));
      g.appendChild(svgEl('text', { class: 'node-code', x: '0', y: '0.5' }, c.code || ''));
      g.appendChild(svgEl('text', { class: 'node-name', x: '0', y: '38' }, c.name || ''));
      nodeLayer.appendChild(g);
    });
  }

  /* ---------------- Overview ---------------- */
  function renderOverviewEmptyMap() {
    const map = $('overviewMap');
    clear(map);
    map.appendChild(h('div', { class: 'overview-svg-empty' },
      h('div', null, h('div', { style: { fontSize: '24px', marginBottom: '6px', color: '#4d8f92' }, text: '◇' }), h('strong', { text: '当前没有城市节点' }), h('p', { style: { marginTop: '4px' }, text: '到“网络图编辑”添加城市，或到“数据管理”导入样例网络。' }))));
  }

  function renderOverviewMap() {
    const g = state.graph, stats = g.stats;
    const map = $('overviewMap');
    if (!g.cities.length) { renderOverviewEmptyMap(); return; }
    const svg = ensureSvg(map, 'overview-svg');
    const selected = new Set();
    const hl = state.overviewHighlight;
    if (hl && hl.result && hl.result.graph_fingerprint === stats.fingerprint) {
      (hl.result.selected_edges || []).forEach((e) => selected.add(e.edge_index));
    }
    drawStaticTopology(svg, g.cities, g.roads, stats.vertex_component, selected, { labelMode: 'none', dimUnselected: selected.size > 0 });
    setText('overviewMapCaption', g.cities.length + ' 个节点 · ' + g.roads.length + ' 条链路' + (selected.size ? ' · 深绿线路为最近方案' : ''));
  }

  function renderOverviewLatest() {
    const box = $('overviewLatest'); clear(box);
    const d = state.dashboard;
    const k = d && d.latest_by_algorithm ? d.latest_by_algorithm.kruskal : null;
    const p = d && d.latest_by_algorithm ? d.latest_by_algorithm.prim : null;
    if (!k && !p) {
      box.appendChild(h('div', { class: 'latest-empty' },
        h('div', { class: 'empty-orbit', html: '<svg viewBox="0 0 24 24" width="25" height="25" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M4 18 9 8l4 5 3-7 4 12"/><path d="M3 21h18"/></svg>' }),
        h('h3', { text: '还没有布线方案' }),
        h('p', { text: '对当前网络运行一次优化，C17 后端会生成完整方案、动画步骤与 MySQL 快照。' }),
        h('button', { class: 'btn btn-primary btn-sm', type: 'button', onclick: () => quickOptimize($('heroOptimizeBtn')) }, '运行并比较两种算法')
      ));
      return;
    }
    const fp = currentFingerprint();
    let staleShown = false;
    [['kruskal', k], ['prim', p]].forEach(([alg, s]) => {
      if (!s) return;
      const item = h('div', { class: 'latest-item' },
        h('div', { class: 'latest-item-head' },
          h('span', { class: 'alg-badge ' + alg, text: s.algorithm_label || algorithmLabel(alg) }),
          h('span', { class: 'run-ref', text: '运行 #' + s.id + ' · ' + fmtTimestamp(s.created_at).slice(5, 16) })
        ),
        h('div', { class: 'latest-cost-row' }, h('div', { class: 'latest-cost' }, fmtCost(s.total_cost), h('small', { text: '万元' })), h('span', { class: 'count-chip', text: resultKindLabel(s) })),
        h('div', { class: 'latest-meta' },
          h('span', null, '选边 ', h('b', { text: s.selected_count }), ' 条'),
          h('span', null, '分量 ', h('b', { text: s.component_count }), ' 个'),
          h('span', null, '耗时 ', h('b', { text: fmtElapsed(s.elapsed_ms) })),
          s.has_start ? h('span', null, '起点 ', h('b', { text: s.start_city_name })) : null
        )
      );
      if (s.graph_fingerprint !== fp) { item.appendChild(h('div', { class: 'stale-hint', text: '此记录基于旧图数据，是保留的历史快照。' })); staleShown = true; }
      box.appendChild(item);
    });
    if (staleShown) box.appendChild(h('div', { class: 'stale-hint', text: '当前网络图已修改。点击“运行并比较两种算法”即可得到同期的新方案；旧记录继续保留在历史中。' }));
  }

  function renderOverview() {
    const g = state.graph, d = state.dashboard;
    if (!g || !d) return;
    const stats = g.stats;
    setText('statCities', fmtInt(stats.city_count));
    setText('statRoads', fmtInt(stats.road_count));
    const connEl = $('statConnectivity'), badge = $('overviewConnBadge');
    connEl.classList.remove('is-good', 'is-warn');
    badge.classList.remove('warn', 'neutral');
    if (stats.city_count === 0) {
      connEl.textContent = '暂无网络'; connEl.classList.add('is-warn');
      setText('statConnectivityFoot', '添加城市后由 C 后端判断连通性');
      badge.textContent = '待添加节点'; badge.classList.add('neutral');
    } else if (stats.connected) {
      connEl.textContent = '全网连通'; connEl.classList.add('is-good');
      setText('statConnectivityFoot', '1 个连通分量 · C 后端 BFS 判定');
      badge.textContent = '单连通分量';
    } else {
      connEl.textContent = stats.component_count + ' 个分量'; connEl.classList.add('is-warn');
      setText('statConnectivityFoot', 'C 后端 BFS 判定 · 需生成最小生成森林');
      badge.textContent = stats.component_count + ' 个连通分量'; badge.classList.add('warn');
    }
    const newest = newestSummary();
    const costLabel = $('statCostLabel'), costEl = $('statCost'), costFoot = $('statCostFoot');
    if (newest) {
      costEl.textContent = fmtCost(newest.total_cost);
      costLabel.textContent = newest.result_kind === 'msf' ? '最近森林总成本' : '最近方案总成本';
      costFoot.textContent = algorithmLabel(newest.algorithm) + ' · ' + newest.selected_count + ' 条线路 · 运行 #' + newest.id + (newest.graph_fingerprint === stats.fingerprint ? '' : ' · 图已变更');
    } else {
      costEl.textContent = '—'; costLabel.textContent = '最近方案总成本'; costFoot.textContent = '尚未生成运行记录 · 点击“运行并比较两种算法”开始';
    }
    renderOverviewMap();
    renderOverviewLatest();
  }

  async function enterOverview(token) {
    renderOverview();
    const k = getLatestCurrentSummary('kruskal'), p = getLatestCurrentSummary('prim');
    let summary = null;
    if (k && p) summary = Number(k.id) > Number(p.id) ? k : p; else summary = k || p;
    if (!summary) { state.overviewHighlight = null; renderOverview(); return; }
    if (state.overviewHighlight && state.overviewHighlight.id === summary.id && state.overviewHighlight.result && state.overviewHighlight.result.graph_fingerprint === currentFingerprint()) { renderOverviewMap(); return; }
    try {
      const detail = await getRunDetail(summary.id);
      if (token !== state.routeSeq) return;
      state.overviewHighlight = { id: summary.id, result: detail.result };
      renderOverviewMap();
    } catch (err) { if (token === state.routeSeq) handleActionError(err); }
  }

  async function withButtonBusy(button, busyText, action) {
    if (!button) return action();
    const oldHtml = button.innerHTML; const oldDisabled = button.disabled;
    button.disabled = true; button.textContent = busyText;
    try { return await action(); }
    finally { button.disabled = oldDisabled; button.innerHTML = oldHtml; }
  }
  function cacheOptimizeResponse(data) {
    const entries = [];
    (data.runs || []).forEach((entry) => {
      const cached = { run: entry.summary, result: entry.result };
      state.runCache.set(String(entry.run_id), cached);
      entries.push(entry);
    });
    return entries;
  }
  function syncAlgoResultsFromEntries(entries) {
    (entries || []).forEach((entry) => { if (entry && entry.result) state.algo.results[entry.result.algorithm] = { run: entry.summary, result: entry.result }; });
  }
  async function quickOptimize(button) {
    const g = state.graph;
    if (!g || !g.cities.length) { toast('当前网络为空，请先添加城市或导入样例网络。', 'info'); return; }
    if (button && button.dataset.busy === '1') return;
    if (button) button.dataset.busy = '1';
    try {
      await withButtonBusy(button, '正在运行并比较…', async () => {
        const body = { algorithm: 'both' };
        if (state.algo.startCityId) body.start_city_id = state.algo.startCityId;
        const data = await apiJson('/api/optimize', 'POST', body);
        cacheOptimizeResponse(data);
        const entries = data.runs || [];
        syncAlgoResultsFromEntries(entries);
        state.dashboard = await api('/api/dashboard');
        const last = entries[entries.length - 1];
        if (last) state.overviewHighlight = { id: last.run_id, result: last.result };
        if (entries.length >= 2) {
          const a = entries.find((x) => x.result.algorithm === 'kruskal'), b = entries.find((x) => x.result.algorithm === 'prim');
          if (a && b) toast('优化与对比完成：Kruskal 与 Prim 总成本均为 ' + fmtCost(a.result.total_cost) + ' 万元（' + a.result.selected_count + ' 条线路）。', 'success', 5200);
        } else if (last) toast('优化完成：总成本 ' + fmtCost(last.result.total_cost) + ' 万元。', 'success');
        if (state.route === 'overview') renderOverview(); else await handleRoute();
      });
    } catch (err) { handleActionError(err, '运行并比较失败'); }
    finally { if (button) button.dataset.busy = '0'; }
  }

  /* ---------------- Editor: SVG canvas, selection, drag, zoom/pan ---------------- */
  function editorSvgPoint(evt) {
    const svg = $('editorSvg');
    const ctm = svg.getScreenCTM(); if (!ctm) return { x: 0, y: 0 };
    const pt = svg.createSVGPoint(); pt.x = evt.clientX; pt.y = evt.clientY;
    const p = pt.matrixTransform(ctm.inverse()); return { x: p.x, y: p.y };
  }
  function updateZoomLabel() { setText('zoomLabel', Math.round(1000 / state.editor.view.w * 100) + '%'); }
  function applyEditorView() {
    const v = state.editor.view, svg = $('editorSvg');
    svg.setAttribute('viewBox', v.x.toFixed(2) + ' ' + v.y.toFixed(2) + ' ' + v.w.toFixed(2) + ' ' + v.h.toFixed(2));
    updateZoomLabel();
  }
  function fitEditorView() { state.editor.view = { x: 0, y: 0, w: 1000, h: 640 }; applyEditorView(); }
  function zoomEditorAt(clientX, clientY, factor) {
    const svg = $('editorSvg'); const rect = svg.getBoundingClientRect(); if (!rect.width || !rect.height) return;
    const v = state.editor.view;
    const fx = clamp((clientX - rect.left) / rect.width, 0, 1), fy = clamp((clientY - rect.top) / rect.height, 0, 1);
    const newW = clamp(v.w * factor, 270, 1600); const newH = newW * 0.64;
    v.x = v.x + (v.w - newW) * fx; v.y = v.y + (v.h - newH) * fy; v.w = newW; v.h = newH;
    applyEditorView();
  }
  function zoomEditorCenter(factor) { const r = $('editorSvg').getBoundingClientRect(); zoomEditorAt(r.left + r.width / 2, r.top + r.height / 2, factor); }

  function renderEditorSvg() {
    const g = state.graph; const svg = $('editorSvg'); if (!g || !svg) return;
    clear(svg); applyEditorView();
    if (!g.roads.length && !g.cities.length) return;
    const edgeLayer = svgEl('g', { class: 'edges-layer' }), labelLayer = svgEl('g', { class: 'edge-labels-layer' }), nodeLayer = svgEl('g', { class: 'nodes-layer' });
    svg.appendChild(edgeLayer); svg.appendChild(labelLayer); svg.appendChild(nodeLayer);
    g.roads.forEach((r, i) => {
      const a = g.cities[r.u_index], b = g.cities[r.v_index]; if (!a || !b) return;
      const isSel = r.id === state.editor.selectedRoadId;
      const line = svgEl('line', { x1: a.x, y1: a.y, x2: b.x, y2: b.y, class: 'edge-line' + (isSel ? ' selected' : ''), 'data-road-id': r.id });
      edgeLayer.appendChild(line);
      const hit = svgEl('line', { x1: a.x, y1: a.y, x2: b.x, y2: b.y, class: 'edge-hit', 'data-road-id': r.id });
      hit.addEventListener('click', (evt) => { evt.stopPropagation(); selectRoad(r.id); });
      edgeLayer.appendChild(hit);
    });
    g.roads.forEach((r, i) => {
      const a = g.cities[r.u_index], b = g.cities[r.v_index]; if (!a || !b) return;
      const isSel = r.id === state.editor.selectedRoadId;
      const text = fmtCost(r.cost);
      const geo = edgeLabelGeometry(a, b, text, (i % 2 === 0) ? 13 : -13);
      const grp = svgEl('g', { class: 'edge-label' + (isSel ? ' selected' : ''), transform: 'translate(' + geo.x.toFixed(2) + ' ' + geo.y.toFixed(2) + ')' });
      grp.appendChild(svgEl('rect', { class: 'label-bg', x: (-geo.w / 2).toFixed(2), y: '-10', width: geo.w.toFixed(2), height: '20', rx: '6' }));
      grp.appendChild(svgEl('text', { x: '0', y: '0.5' }, text));
      grp.addEventListener('click', (evt) => { evt.stopPropagation(); selectRoad(r.id); });
      labelLayer.appendChild(grp);
    });
    g.cities.forEach((c, i) => {
      const comp = g.stats.vertex_component[i] || 1; const isSel = c.id === state.editor.selectedCityId;
      const grp = svgEl('g', { class: 'node-group' + (isSel ? ' selected' : ''), transform: 'translate(' + c.x + ' ' + c.y + ')', tabindex: '0', role: 'button', 'aria-label': '城市 ' + c.name + '，编码 ' + c.code + '，坐标 ' + c.x + '，' + c.y });
      grp.style.setProperty('--node-color', componentColor(comp));
      grp.appendChild(svgEl('circle', { class: 'node-halo', cx: '0', cy: '0', r: '31' }));
      grp.appendChild(svgEl('circle', { class: 'node-circle', cx: '0', cy: '0', r: '21' }));
      grp.appendChild(svgEl('text', { class: 'node-code', x: '0', y: '0.5' }, c.code || ''));
      grp.appendChild(svgEl('text', { class: 'node-name', x: '0', y: '42' }, c.name || ''));
      grp.addEventListener('pointerdown', (evt) => onEditorNodePointerDown(evt, c));
      grp.addEventListener('keydown', (evt) => { if (evt.key === 'Enter' || evt.key === ' ') { evt.preventDefault(); selectCity(c.id); } });
      nodeLayer.appendChild(grp);
    });
  }

  function onEditorNodePointerDown(evt, city) {
    if (evt.button !== 0) return;
    evt.stopPropagation(); evt.preventDefault();
    const p = editorSvgPoint(evt);
    state.editor.pan = null;
    state.editor.drag = { cityId: city.id, start: p, offsetX: city.x - p.x, offsetY: city.y - p.y, moved: false };
  }
  function editorBackgroundPointerDown(evt) {
    if (evt.button !== 0) return;
    const target = evt.target;
    if (target && target.closest && target.closest('.node-group, .edge-hit, .edge-label')) return;
    evt.preventDefault();
    state.editor.drag = null; state.editor.pan = { clientX: evt.clientX, clientY: evt.clientY, view: { ...state.editor.view }, moved: false };
    $('editorCanvasWrap').classList.add('dragging');
  }
  function editorPointerMove(evt) {
    const ed = state.editor;
    if (ed.drag) {
      const city = state.graph && state.graph.cities.find((c) => c.id === ed.drag.cityId); if (!city) return;
      const p = editorSvgPoint(evt);
      if (!ed.drag.moved) {
        if (Math.hypot(p.x - ed.drag.start.x, p.y - ed.drag.start.y) < 3.2) return;
        ed.drag.moved = true;
      }
      const nx = clamp(round2(p.x + ed.drag.offsetX), 24, 976), ny = clamp(round2(p.y + ed.drag.offsetY), 24, 616);
      if (nx !== city.x || ny !== city.y) { city.x = nx; city.y = ny; renderEditorSvg(); renderInspector(); }
      return;
    }
    if (ed.pan) {
      const dx = evt.clientX - ed.pan.clientX, dy = evt.clientY - ed.pan.clientY;
      if (!ed.pan.moved) { if (Math.hypot(dx, dy) < 3) return; ed.pan.moved = true; }
      const svg = $('editorSvg'); const w = svg.clientWidth || 1, h = svg.clientHeight || 1;
      ed.view.x = ed.pan.view.x - dx * (ed.pan.view.w / w);
      ed.view.y = ed.pan.view.y - dy * (ed.pan.view.h / h);
      applyEditorView();
    }
  }
  function editorPointerUp(evt) {
    const ed = state.editor;
    if (ed.drag) {
      const drag = ed.drag; ed.drag = null;
      if (drag.moved) {
        state.editor.selectedCityId = drag.cityId; state.editor.selectedRoadId = null; renderEditor();
        saveCityPosition(drag.cityId);
      } else { selectCity(drag.cityId); }
      return;
    }
    if (ed.pan) {
      const pan = ed.pan; ed.pan = null; $('editorCanvasWrap').classList.remove('dragging');
      if (!pan.moved) { state.editor.selectedCityId = null; state.editor.selectedRoadId = null; renderEditor(); }
    }
  }
  function editorWheel(evt) {
    evt.preventDefault();
    zoomEditorAt(evt.clientX, evt.clientY, evt.deltaY > 0 ? 1.12 : 0.89);
  }
  async function saveCityPosition(cityId) {
    const city = state.graph.cities.find((c) => c.id === cityId); if (!city) return;
    try {
      await apiJson('/api/cities/' + cityId + '/position', 'PATCH', { x: round2(city.x), y: round2(city.y) });
      await refreshGraphAndDashboard();
      state.editor.selectedCityId = cityId; state.editor.selectedRoadId = null; renderEditor();
      toast('「' + city.name + '」坐标已保存到 MySQL（X=' + fmtCost(city.x) + '，Y=' + fmtCost(city.y) + '）。', 'success', 3200);
    } catch (err) { handleActionError(err, '保存坐标失败'); try { await refreshGraphAndDashboard(); renderEditor(); } catch (_) { /* handled by overlay/toast */ } }
  }

  function selectCity(id) { state.editor.selectedCityId = id; state.editor.selectedRoadId = null; renderEditor(); }
  function selectRoad(id) { state.editor.selectedRoadId = id; state.editor.selectedCityId = null; renderEditor(); }

  /* ---------------- Editor: metadata, legend, inspector, ledgers ---------------- */
  function renderEditorMeta() {
    const g = state.graph, s = g.stats;
    setText('editorCanvasMeta', s.city_count + ' 个节点 · ' + s.road_count + ' 条链路 · ' + (s.city_count === 0 ? '空白网络' : (s.connected ? '全网连通' : s.component_count + ' 个连通分量（C 后端 BFS）')));
    const legend = $('editorLegend'); clear(legend);
    if (!s.city_count) { legend.appendChild(h('span', { text: '导入或添加城市后，这里会显示连通分量图例。' })); return; }
    const counts = {};
    (s.vertex_component || []).forEach((c) => { counts[c] = (counts[c] || 0) + 1; });
    Object.keys(counts).sort((a, b) => Number(a) - Number(b)).forEach((c) => {
      legend.appendChild(h('span', { class: 'comp-chip' }, h('i', { style: { background: componentColor(Number(c)) } }), 'C' + c + ' · ' + counts[c] + ' 城'));
    });
    legend.appendChild(h('span', { class: 'comp-chip', style: { color: '#91a4ae' }, text: '颜色由后端连通分量确定' }));
  }

  function renderInspector() {
    const box = $('inspectorBody'); clear(box);
    const g = state.graph;
    if (!g) return;
    if (state.editor.selectedCityId) {
      const cityId = state.editor.selectedCityId;
      const city = g.cities.find((c) => c.id === cityId);
      if (!city) { state.editor.selectedCityId = null; return renderInspector(); }
      const comp = g.stats.vertex_component[city.index] || 1;
      box.appendChild(h('div', { class: 'inspector-selected' },
        h('span', { class: 'selected-type', text: '城市节点' }),
        h('div', { class: 'inspector-title-row' }, h('div', { class: 'inspector-title' }, city.name, h('small', { text: '编码 ' + city.code + ' · 数据库 ID #' + city.id }))),
        h('p', { class: 'inspector-desc', text: city.description || '暂无简介。点击“编辑信息”可补充节点说明。' }),
        h('div', { class: 'inspector-grid' },
          h('div', { class: 'inspector-kv' }, h('span', { text: '横坐标 X' }), h('b', { class: 'num', text: fmtCost(city.x) })),
          h('div', { class: 'inspector-kv' }, h('span', { text: '纵坐标 Y' }), h('b', { class: 'num', text: fmtCost(city.y) })),
          h('div', { class: 'inspector-kv' }, h('span', { text: '所属连通分量' }), h('b', { text: 'C' + comp + (g.stats.component_count === 1 ? '（全网连通）' : '') })),
          h('div', { class: 'inspector-kv' }, h('span', { text: '关联道路' }), h('b', { class: 'num', text: g.roads.filter((r) => r.u_index === city.index || r.v_index === city.index).length + ' 条' }))
        ),
        h('div', { class: 'inspector-actions' }, h('button', { type: 'button', class: 'btn btn-secondary btn-sm', text: '编辑信息', onclick: () => openCityDialog('edit', city) }), h('button', { type: 'button', class: 'btn btn-danger-ghost btn-sm', text: '删除城市', onclick: () => deleteCity(city.id) })),
        h('div', { class: 'inspector-foot', text: '拖动节点即可调整坐标，松开后自动保存。创建于 ' + fmtTimestamp(city.created_at) + '，更新于 ' + fmtTimestamp(city.updated_at) + '。' })
      ));
      return;
    }
    if (state.editor.selectedRoadId) {
      const roadId = state.editor.selectedRoadId;
      const road = g.roads.find((r) => r.id === roadId);
      if (!road) { state.editor.selectedRoadId = null; return renderInspector(); }
      const comp = g.stats.vertex_component[road.u_index] || 1;
      box.appendChild(h('div', { class: 'inspector-selected' },
        h('span', { class: 'selected-type road', text: '无向道路' }),
        h('div', { class: 'inspector-title-row' }, h('div', { class: 'inspector-title' }, road.a_name + ' ↔ ' + road.b_name, h('small', { text: '道路 #' + road.id + ' · 两端已按城市 ID 规范化存储' }))),
        h('p', { class: 'inspector-desc', text: road.note || '暂无备注。可点击“编辑信息”补充线路用途或建设说明。' }),
        h('div', { class: 'inspector-grid' },
          h('div', { class: 'inspector-kv' }, h('span', { text: '建设成本' }), h('b', { class: 'num', text: fmtCost(road.cost) + ' 万元' })),
          h('div', { class: 'inspector-kv' }, h('span', { text: '所属连通分量' }), h('b', { text: 'C' + comp + (g.stats.component_count === 1 ? '（全网连通）' : '') })),
          h('div', { class: 'inspector-kv' }, h('span', { text: '起点编码' }), h('b', { class: 'num', text: road.a_code })),
          h('div', { class: 'inspector-kv' }, h('span', { text: '终点编码' }), h('b', { class: 'num', text: road.b_code }))
        ),
        h('div', { class: 'inspector-actions' }, h('button', { type: 'button', class: 'btn btn-secondary btn-sm', text: '编辑信息', onclick: () => openRoadDialog('edit', road) }), h('button', { type: 'button', class: 'btn btn-danger-ghost btn-sm', text: '删除道路', onclick: () => deleteRoad(road.id) })),
        h('div', { class: 'inspector-foot', text: '业务规则：同一无序城市对仅允许一条道路，成本必须大于 0。创建于 ' + fmtTimestamp(road.created_at) + '，更新于 ' + fmtTimestamp(road.updated_at) + '。' })
      ));
      return;
    }
    box.appendChild(h('div', { class: 'inspector-empty' },
      h('div', { class: 'inspector-hero' }, h('div', { class: 'empty-orbit', html: '<svg viewBox="0 0 24 24" width="24" height="24" fill="none" stroke="currentColor" stroke-width="1.7"><circle cx="12" cy="12" r="8"/><path d="M12 8v4l2.5 2"/></svg>' }), h('h3', { text: '选择一个节点或道路' }), h('p', { text: '查看数据库字段、坐标与连通分量。' })),
      h('ul', { class: 'inspector-tips' },
        h('li', null, h('b', { text: '1' }), h('span', null, '点击圆点选中城市，拖动后松开自动保存坐标。')),
        h('li', null, h('b', { text: '2' }), h('span', null, '点击连线或成本标签选中道路，在详情中编辑或删除。')),
        h('li', null, h('b', { text: '3' }), h('span', null, '删除城市会由一个 MySQL 事务同步清理关联道路。'))
      )
    ));
  }

  function emptyTableRow(cols, message) { return h('tr', { class: 'table-empty' }, h('td', { colspan: String(cols), text: message })); }
  function renderCityTable() {
    const g = state.graph; const body = $('cityTableBody'); if (!body) return; clear(body);
    const q = (state.editor.cityQuery || '').trim().toLowerCase();
    const all = g.cities || [];
    const list = q ? all.filter((c) => (c.name + ' ' + c.code + ' ' + (c.description || '')).toLowerCase().includes(q)) : all;
    setText('cityTableCount', list.length === all.length ? all.length + ' 座' : list.length + ' / ' + all.length + ' 座');
    if (!list.length) { body.appendChild(emptyTableRow(4, all.length ? '没有匹配的城市记录。' : '尚无城市记录。点击“添加城市”开始。')); return; }
    list.forEach((c) => {
      const tr = h('tr', { class: c.id === state.editor.selectedCityId ? 'is-selected' : '' },
        h('td', null, h('div', { class: 'table-primary' }, c.name, h('span', { class: 'table-code', text: c.code })), h('span', { class: 'table-sub', text: 'ID #' + c.id })),
        h('td', null, h('span', { class: 'cheap', text: fmtCost(c.x) + ' , ' + fmtCost(c.y) })),
        h('td', null, h('span', { class: 'ellipsis-cell', text: c.description || '—', title: c.description || '' })),
        h('td', { class: 'text-right' }, h('span', { class: 'table-actions' },
          h('button', { type: 'button', class: 'mini-btn', text: '编辑', onclick: (evt) => { evt.stopPropagation(); openCityDialog('edit', c); } }),
          h('button', { type: 'button', class: 'mini-btn danger', text: '删除', onclick: (evt) => { evt.stopPropagation(); deleteCity(c.id); } })
        ))
      );
      tr.addEventListener('click', () => selectCity(c.id));
      body.appendChild(tr);
    });
  }
  function renderRoadTable() {
    const g = state.graph; const body = $('roadTableBody'); if (!body) return; clear(body);
    const q = (state.editor.roadQuery || '').trim().toLowerCase();
    const all = g.roads || [];
    const list = q ? all.filter((r) => (r.a_name + ' ' + r.a_code + ' ' + r.b_name + ' ' + r.b_code + ' ' + (r.note || '') + ' ' + fmtCost(r.cost) + ' ' + r.id).toLowerCase().includes(q)) : all;
    setText('roadTableCount', list.length === all.length ? all.length + ' 条' : list.length + ' / ' + all.length + ' 条');
    if (!list.length) { body.appendChild(emptyTableRow(4, all.length ? '没有匹配的道路记录。' : '尚无道路记录。点击“添加道路”开始。')); return; }
    list.forEach((r) => {
      const tr = h('tr', { class: r.id === state.editor.selectedRoadId ? 'is-selected' : '' },
        h('td', null, h('span', { class: 'route-cell' }, r.a_name, h('i', { text: '↔' }), r.b_name), h('span', { class: 'table-sub', text: r.a_code + ' · ' + r.b_code + ' · 道路 #' + r.id })),
        h('td', { class: 'cost-cell' }, fmtCost(r.cost)),
        h('td', null, h('span', { class: 'ellipsis-cell', text: r.note || '—', title: r.note || '' })),
        h('td', { class: 'text-right' }, h('span', { class: 'table-actions' },
          h('button', { type: 'button', class: 'mini-btn', text: '编辑', onclick: (evt) => { evt.stopPropagation(); openRoadDialog('edit', r); } }),
          h('button', { type: 'button', class: 'mini-btn danger', text: '删除', onclick: (evt) => { evt.stopPropagation(); deleteRoad(r.id); } })
        ))
      );
      tr.addEventListener('click', () => selectRoad(r.id));
      body.appendChild(tr);
    });
  }

  function renderEditor() {
    if (!state.graph) return;
    const g = state.graph;
    const empty = g.cities.length === 0;
    show($('editorEmptyState'), empty);
    $('btnAddRoad').disabled = g.cities.length < 2;
    $('btnAddRoad').title = g.cities.length < 2 ? '至少需要 2 座城市才能添加道路' : '添加一条无向道路';
    renderEditorMeta(); renderEditorSvg(); renderInspector(); renderCityTable(); renderRoadTable();
  }

  async function enterEditor(token) { if (token !== state.routeSeq) return; renderEditor(); }

  /* ---------------- City / Road forms ---------------- */
  function clearFormState(form, errorEl) {
    form.querySelectorAll('.invalid').forEach((el) => el.classList.remove('invalid'));
    if (errorEl) { errorEl.hidden = true; errorEl.textContent = ''; }
  }
  function showFormError(form, errorEl, message, field) {
    if (field) {
      const el = form.querySelector('[name="' + field + '"], #' + field); if (el) { el.classList.add('invalid'); el.focus(); }
    }
    if (errorEl) { errorEl.textContent = message; errorEl.hidden = false; }
  }
  function setInputValue(id, value) { const el = $(id); if (el) el.value = value == null ? '' : String(value); }

  function openCityDialog(mode, city) {
    const dialog = $('cityDialog'); dialog.dataset.mode = mode; dialog.dataset.id = city ? String(city.id) : '';
    setText('cityDialogTitle', mode === 'edit' ? '编辑城市节点' : '添加城市');
    setText('cityDialogSub', mode === 'edit' ? '修改后仍须满足编码唯一、名称唯一与坐标范围校验。' : '城市编码与名称都必须在当前图中唯一。');
    setInputValue('cityCode', city ? city.code : ''); setInputValue('cityName', city ? city.name : '');
    setInputValue('cityX', city ? fmtCost(city.x) : ''); setInputValue('cityY', city ? fmtCost(city.y) : '');
    setInputValue('cityDescription', city ? city.description : '');
    setText('citySubmit', mode === 'edit' ? '保存修改' : '保存城市');
    clearFormState($('cityForm'), $('cityFormError')); dialog.showModal();
    setTimeout(() => $('cityCode').focus(), 30);
  }
  function openRoadDialog(mode, road) {
    if (!state.graph || state.graph.cities.length < 2) { toast('至少需要 2 座城市才能添加道路。', 'info'); return; }
    const dialog = $('roadDialog'); dialog.dataset.mode = mode; dialog.dataset.id = road ? String(road.id) : '';
    setText('roadDialogTitle', mode === 'edit' ? '编辑无向道路' : '添加无向道路');
    const selA = $('roadCityA'), selB = $('roadCityB'); clear(selA); clear(selB);
    state.graph.cities.forEach((c) => { const label = c.name + '（' + c.code + '）'; selA.appendChild(h('option', { value: String(c.id), text: label })); selB.appendChild(h('option', { value: String(c.id), text: label })); });
    const c = state.graph.cities;
    if (mode === 'edit' && road) { selA.value = String(road.city_a_id); selB.value = String(road.city_b_id); setInputValue('roadCost', fmtCost(road.cost)); setInputValue('roadNote', road.note || ''); }
    else { selA.value = String(c[0].id); selB.value = String(c[1].id); setInputValue('roadCost', ''); setInputValue('roadNote', ''); }
    clearFormState($('roadForm'), $('roadFormError')); dialog.showModal();
    setTimeout(() => $('roadCost').focus(), 30);
  }
  function cityFieldId(field) { return ({ code: 'cityCode', name: 'cityName', x: 'cityX', y: 'cityY', description: 'cityDescription' })[field] || null; }
  function roadFieldId(field) { return ({ city_a_id: 'roadCityA', city_b_id: 'roadCityB', endpoints: 'roadCityA', cost: 'roadCost', note: 'roadNote' })[field] || null; }

  async function submitCityForm(evt) {
    evt.preventDefault(); const form = $('cityForm'), errorEl = $('cityFormError'); clearFormState(form, errorEl);
    const dialog = $('cityDialog'); const mode = dialog.dataset.mode === 'edit' ? 'edit' : 'create'; const id = dialog.dataset.id;
    const xRaw = $('cityX').value.trim(), yRaw = $('cityY').value.trim();
    const payload = { code: $('cityCode').value.trim(), name: $('cityName').value.trim(), x: xRaw === '' ? null : Number(xRaw), y: yRaw === '' ? null : Number(yRaw), description: $('cityDescription').value.trim() };
    const button = $('citySubmit');
    await withButtonBusy(button, '正在保存…', async () => {
      try {
        const res = mode === 'edit' ? await apiJson('/api/cities/' + id, 'PUT', payload) : await apiJson('/api/cities', 'POST', payload);
        dialog.close();
        const newId = mode === 'edit' ? Number(id) : res.id;
        await refreshGraphAndDashboard();
        state.editor.selectedCityId = newId; state.editor.selectedRoadId = null; renderEditor();
        toast(mode === 'edit' ? '城市信息已更新。' : '城市「' + payload.name + '」已创建并写入 MySQL。', 'success');
      } catch (err) {
        if (err.code === 'DB_UNAVAILABLE') { handleActionError(err); return; }
        showFormError(form, errorEl, err.message || '保存城市失败', cityFieldId(err.field)); if (!cityFieldId(err.field)) handleActionError(err, '保存城市失败');
      }
    });
  }
  async function submitRoadForm(evt) {
    evt.preventDefault(); const form = $('roadForm'), errorEl = $('roadFormError'); clearFormState(form, errorEl);
    const dialog = $('roadDialog'); const mode = dialog.dataset.mode === 'edit' ? 'edit' : 'create'; const id = dialog.dataset.id;
    const costRaw = $('roadCost').value.trim();
    const a = Number($('roadCityA').value), b = Number($('roadCityB').value);
    const payload = { city_a_id: Number.isFinite(a) && a > 0 ? a : null, city_b_id: Number.isFinite(b) && b > 0 ? b : null, cost: costRaw === '' ? null : Number(costRaw), note: $('roadNote').value.trim() };
    const button = $('roadSubmit');
    await withButtonBusy(button, '正在保存…', async () => {
      try {
        const res = mode === 'edit' ? await apiJson('/api/roads/' + id, 'PUT', payload) : await apiJson('/api/roads', 'POST', payload);
        dialog.close(); const newId = mode === 'edit' ? Number(id) : res.id;
        await refreshGraphAndDashboard();
        state.editor.selectedRoadId = newId; state.editor.selectedCityId = null; renderEditor();
        toast(mode === 'edit' ? '道路信息已更新。' : '道路已创建；无序城市对已由后端规范化。', 'success');
      } catch (err) {
        if (err.code === 'DB_UNAVAILABLE') { handleActionError(err); return; }
        showFormError(form, errorEl, err.message || '保存道路失败', roadFieldId(err.field)); if (!roadFieldId(err.field)) handleActionError(err, '保存道路失败');
      }
    });
  }

  /* ---------------- Delete confirmations and actions ---------------- */
  function confirmAction(options) {
    return new Promise((resolve) => {
      const dialog = $('confirmDialog');
      dialog.classList.toggle('danger', !!options.danger);
      setText('confirmTitle', options.title || '确认操作'); setText('confirmMessage', options.message || '');
      $('confirmOk').textContent = options.confirmLabel || '确认'; $('confirmCancel').textContent = options.cancelLabel || '取消';
      $('confirmMark').textContent = options.danger ? '!' : '?';
      state.confirmResolver = resolve;
      dialog.returnValue = 'cancel';
      dialog.showModal();
      setTimeout(() => $('confirmOk').focus(), 30);
    });
  }
  function closeConfirmDialog(result) {
    const dialog = $('confirmDialog'); if (dialog.open) dialog.close(result ? 'confirm' : 'cancel');
  }
  async function deleteCity(id) {
    const g = state.graph; const city = g.cities.find((c) => c.id === id); if (!city) return;
    const related = g.roads.filter((r) => r.u_index === city.index || r.v_index === city.index).length;
    const ok = await confirmAction({ title: '删除城市「' + city.name + '」？', message: '将同时删除该城市的 ' + related + ' 条关联道路，当前网络也随之改变。\n此操作不可恢复，历史方案快照不会被修改。', danger: true, confirmLabel: '删除城市' });
    if (!ok) return;
    try {
      const res = await api('/api/cities/' + id, { method: 'DELETE' });
      state.editor.selectedCityId = null;
      await refreshGraphAndDashboard();
      renderEditor();
      toast('已删除城市「' + city.name + '」及 ' + res.removed_roads + ' 条关联道路。', 'success');
    } catch (err) { handleActionError(err, '删除城市失败'); }
  }
  async function deleteRoad(id) {
    const g = state.graph; const road = g.roads.find((r) => r.id === id); if (!road) return;
    const ok = await confirmAction({ title: '删除道路「' + road.a_name + ' ↔ ' + road.b_name + '」？', message: '将删除这条成本为 ' + fmtCost(road.cost) + ' 万元的道路。\n当前网络与后续优化结果会受影响，历史方案快照不受影响。', danger: true, confirmLabel: '删除道路' });
    if (!ok) return;
    try {
      await api('/api/roads/' + id, { method: 'DELETE' });
      state.editor.selectedRoadId = null;
      await refreshGraphAndDashboard();
      renderEditor();
      toast('道路已删除。', 'success');
    } catch (err) { handleActionError(err, '删除道路失败'); }
  }

  /* ---------------- Algorithm visualization ---------------- */
  function algoIntroReason() {
    return state.algo.algorithm === 'prim'
      ? '选择起点并点击“运行并播放”，观察小顶堆如何逐步选择最小跨切边。'
      : '点击“运行并播放”，观察边排序与并查集如何逐条接纳或拒绝道路。';
  }
  function algoMetricNoteText(result) {
    if (!result) return '关键操作与耗时口径：Kruskal 统计排序比较、并查集 Find 与边考察；Prim 统计邻接表扫描、堆 Push/Pop 与成功松弛。';
    const common = '本次 C 后端耗时 ' + fmtElapsed(result.elapsed_ms) + '（含步骤采集），关键操作 ' + fmtInt(result.operation_count) + ' 次、比较 ' + fmtInt(result.comparison_count) + ' 次。耗时由 QueryPerformanceCounter 实测。';
    return (result.algorithm === 'prim'
      ? '关键操作 = 邻接表扫描 + 小顶堆 Push/Pop + 成功松弛。'
      : '关键操作 = 边排序比较 + 并查集 Find 调用 + 边考察。') + ' ' + common;
  }
  const CODE_KEYWORDS = new Set(['void', 'const', 'int', 'for', 'if', 'else', 'while', 'continue', 'break', 'return', 'struct', 'unsigned', 'long']);
  const CODE_TYPES = new Set(['Graph', 'AlgoResult', 'Edge', 'HeapItem']);

  function appendCodeTokens(parent, text) {
    // Tiny offline C-like highlighter for the two teaching snippets above.
    const re = /(\/\*.*?\*\/|\/\/.*$)|([A-Za-z_][A-Za-z0-9_]*)|(\d+(?:\.\d+)?)/g;
    let last = 0, m;
    while ((m = re.exec(text))) {
      if (m.index > last) parent.appendChild(document.createTextNode(text.slice(last, m.index)));
      if (m[1]) parent.appendChild(h('span', { class: 'tok-comment', text: m[1] }));
      else if (m[2]) {
        const word = m[2], after = text[re.lastIndex];
        let cls = '';
        if (CODE_KEYWORDS.has(word)) cls = 'tok-kw';
        else if (CODE_TYPES.has(word) || word === 'INF' || word === 'NULL') cls = 'tok-type';
        else if (after === '(') cls = 'tok-fn';
        if (cls) parent.appendChild(h('span', { class: cls, text: word }));
        else parent.appendChild(document.createTextNode(word));
      } else {
        parent.appendChild(h('span', { class: 'tok-num', text: m[3] }));
      }
      last = re.lastIndex;
    }
    if (last < text.length) parent.appendChild(document.createTextNode(text.slice(last)));
  }

  function buildAlgoCode(algorithm) {
    const cfg = ALGO_CODE[algorithm] || ALGO_CODE.kruskal;
    setText('algoCodeHeading', cfg.heading);
    setText('algoCodeSub', cfg.sub);
    const list = $('algoCodeLines'); if (!list) return;
    clear(list);
    cfg.lines.forEach((line, i) => {
      const code = h('code', { class: 'code-text' });
      appendCodeTokens(code, line);
      list.appendChild(h('li', { class: 'code-line', dataset: { line: String(i + 1) } },
        h('span', { class: 'code-no', text: String(i + 1) }),
        code));
    });
    list.dataset.algorithm = algorithm;
  }

  function highlightAlgoCode(step) {
    const list = $('algoCodeLines'); if (!list) return;
    const cfg = ALGO_CODE[state.algo.algorithm] || ALGO_CODE.kruskal;
    const lineNo = step ? (cfg.active[step.type] || 0) : 0;
    list.querySelectorAll('.code-line').forEach((el) => {
      el.classList.remove('active', 'pulse');
      if (lineNo && Number(el.dataset.line) === lineNo) {
        el.classList.add('active'); void el.offsetWidth; el.classList.add('pulse');
        el.setAttribute('aria-current', 'step');
      } else {
        el.removeAttribute('aria-current');
      }
    });
    list.setAttribute('aria-label', lineNo ? ('算法核心代码，当前高亮第 ' + lineNo + ' 行') : '算法核心代码，等待高亮当前执行行');
  }

  function updateAlgoHeadings() {
    const alg = state.algo.algorithm;
    buildAlgoCode(alg);
    setText('algoKicker', alg === 'prim' ? 'PRIM VISUALIZER' : 'KRUSKAL VISUALIZER');
    setText('algoTitle', alg === 'prim' ? 'Prim 算法回放' : 'Kruskal 算法回放');
    document.querySelectorAll('#algoSegmented .segment').forEach((b) => b.classList.toggle('active', b.dataset.algorithm === alg));
    const sel = $('algoStartSelect'); if (sel) sel.disabled = !state.graph || !state.graph.cities.length || alg === 'kruskal';
  }

  function currentAlgoEntry() { return state.algo.results[state.algo.algorithm]; }
  function currentAlgoResult() { const e = currentAlgoEntry(); return e ? e.result : null; }

  function computeReplayState(result, stepIndex) {
    const replay = { accepted: new Set(), rejected: new Set(), candidates: new Set(), acceptedOrder: [], currentEdge: null, currentVertex: null, step: null };
    if (!result) return replay;
    const end = Math.min(stepIndex, result.steps.length - 1);
    for (let i = 0; i <= end && i >= 0; i++) {
      const s = result.steps[i]; const ei = s.edge_index;
      if (s.type === 'accept' && ei !== null && ei !== undefined) {
        if (!replay.accepted.has(ei)) replay.acceptedOrder.push(ei);
        replay.accepted.add(ei); replay.rejected.delete(ei); replay.candidates.delete(ei);
      } else if ((s.type === 'reject' || s.type === 'discard') && ei !== null && ei !== undefined) {
        if (!replay.accepted.has(ei)) replay.rejected.add(ei);
        replay.candidates.delete(ei);
      } else if (s.type === 'relax' && ei !== null && ei !== undefined) {
        if (!replay.accepted.has(ei) && !replay.rejected.has(ei)) replay.candidates.add(ei);
      }
    }
    if (end >= 0) {
      const s = result.steps[end]; replay.step = s;
      replay.currentEdge = s.edge_index; replay.currentVertex = s.vertex_index;
    }
    return replay;
  }

  function labelsForStep(result, stepIndex) {
    if (!result) return [];
    if (stepIndex >= 0 && result.steps[stepIndex] && result.steps[stepIndex].comp_labels && result.steps[stepIndex].comp_labels.length) return result.steps[stepIndex].comp_labels;
    if (result.steps.length && result.steps[0].comp_labels && result.steps[0].comp_labels.length) return result.steps[0].comp_labels;
    return result.vertex_component || [];
  }

  function renderAlgorithmSvg(result, stepIndex, replay) {
    const svg = $('algoSvg'), empty = $('algoEmptyState'); if (!svg) return;
    clear(svg);
    if (!result) {
      show(empty, true); setText('algoEmptyTitle', '等待运行算法'); setText('algoEmptyText', '选择算法与起点后，点击右上角的“运行并播放”。'); return;
    }
    if (!result.cities || !result.cities.length) {
      show(empty, true); setText('algoEmptyTitle', '当前图为空'); setText('algoEmptyText', 'C 后端已完成空图处理：没有可接纳的道路，累计成本为 0.00 万元。'); return;
    }
    show(empty, false);
    const labels = labelsForStep(result, stepIndex);
    const edgeLayer = svgEl('g', { class: 'algo-edges-layer' });
    const labelLayer = svgEl('g', { class: 'algo-edge-labels-layer' });
    const nodeLayer = svgEl('g', { class: 'algo-nodes-layer' });
    svg.appendChild(edgeLayer); svg.appendChild(labelLayer); svg.appendChild(nodeLayer);
    const curEdge = replay.currentEdge, curVertex = replay.currentVertex;
    const endpointSet = new Set();
    if (curEdge !== null && curEdge !== undefined) { const ce = result.roads[curEdge]; if (ce) { endpointSet.add(ce.u_index); endpointSet.add(ce.v_index); } }
    result.roads.forEach((r, i) => {
      const a = result.cities[r.u_index], b = result.cities[r.v_index]; if (!a || !b) return;
      let cls = 'topo-edge';
      if (replay.rejected.has(i)) cls += ' rejected';
      if (replay.candidates.has(i)) cls += ' candidate';
      if (replay.accepted.has(i)) cls += ' accepted';
      if (curEdge === i) cls += ' current';
      edgeLayer.appendChild(svgEl('line', { x1: a.x, y1: a.y, x2: b.x, y2: b.y, class: cls, 'data-edge-index': i }));
    });
    result.roads.forEach((r, i) => {
      const a = result.cities[r.u_index], b = result.cities[r.v_index]; if (!a || !b) return;
      const text = fmtCost(r.cost); const geo = edgeLabelGeometry(a, b, text, (i % 2 === 0) ? 13 : -13);
      let cls = 'topo-edge-label';
      if (replay.rejected.has(i)) cls += ' rejected';
      if (replay.accepted.has(i)) cls += ' accepted';
      if (curEdge === i) cls += ' current';
      const grp = svgEl('g', { class: cls, transform: 'translate(' + geo.x.toFixed(2) + ' ' + geo.y.toFixed(2) + ')' });
      grp.appendChild(svgEl('rect', { class: 'label-bg', x: (-geo.w / 2).toFixed(2), y: '-10', width: geo.w.toFixed(2), height: '20', rx: '6' }));
      grp.appendChild(svgEl('text', { x: '0', y: '0.5' }, text)); labelLayer.appendChild(grp);
    });
    const visitedSet = new Set();
    if (result.steps && result.steps[stepIndex] && result.steps[stepIndex].visited) {
      result.steps[stepIndex].visited.forEach((v, i) => { if (v) visitedSet.add(i); });
    } else {
      replay.accepted.forEach((ei) => { const r = result.roads[ei]; if (r) { visitedSet.add(r.u_index); visitedSet.add(r.v_index); } });
    }
    result.cities.forEach((c, i) => {
      const comp = labels[i] || 1;
      let cls = 'topo-node';
      if (visitedSet.has(i)) cls += ' visited';
      if (curVertex === i && curVertex !== null) cls += ' current';
      else if (curVertex === null && endpointSet.has(i)) cls += ' current-endpoint';
      const grp = svgEl('g', { class: cls, transform: 'translate(' + c.x + ' ' + c.y + ')', 'data-city-index': i });
      grp.style.setProperty('--node-color', componentColor(comp));
      grp.appendChild(svgEl('circle', { class: 'node-halo', cx: '0', cy: '0', r: '30' }));
      grp.appendChild(svgEl('circle', { class: 'node-circle', cx: '0', cy: '0', r: '20' }));
      grp.appendChild(svgEl('text', { class: 'node-code', x: '0', y: '0.5' }, c.code || ''));
      grp.appendChild(svgEl('text', { class: 'node-name', x: '0', y: '40' }, c.name || ''));
      nodeLayer.appendChild(grp);
    });
  }

  function buildStepList(result) {
    const list = $('stepList'); clear(list); setText('stepsCountChip', result ? (result.steps.length + ' 步') : '0 步');
    if (!result) { list.appendChild(h('div', { class: 'empty-inline', text: '运行算法后，这里会列出 C 后端生成的完整步骤。' })); return; }
    result.steps.forEach((s, i) => {
      const button = h('button', { type: 'button', class: 'step-item', dataset: { index: String(i) }, title: s.reason },
        h('span', { class: 'step-num', text: String(s.seq).padStart(2, '0') }),
        h('span', { class: 'step-copy' }, h('span', { class: 'step-copy-top' }, h('span', { class: 'step-badge', dataset: { type: s.type }, text: s.type_label })), h('span', { class: 'step-reason', text: s.reason })),
        h('span', { class: 'step-cost', text: fmtCost(s.cumulative_cost) })
      );
      button.addEventListener('click', () => { pauseAlgoPlayback(); setAlgorithmStep(i); });
      list.appendChild(button);
    });
  }
  function updateStepListActive() {
    const list = $('stepList'); if (!list) return;
    const items = list.querySelectorAll('.step-item');
    items.forEach((el) => { const active = Number(el.dataset.index) === state.algo.stepIndex; el.classList.toggle('active', active); if (active) el.setAttribute('aria-current', 'step'); else el.removeAttribute('aria-current'); });
    const active = list.querySelector('.step-item.active');
    if (active) {
      const lr = list.getBoundingClientRect(), ar = active.getBoundingClientRect();
      if (ar.top < lr.top + 4 || ar.bottom > lr.bottom - 4) list.scrollTop += ar.top - lr.top - 10;
    }
  }

  function updateNotice(el, kind, html, text) {
    if (!el) return; clear(el);
    if (kind === null || kind === undefined) return;
    const box = h('div', { class: 'notice ' + (kind === 'warn' ? 'warn' : kind === 'success' ? 'success' : ''), role: kind === 'warn' ? 'status' : undefined });
    if (html) box.innerHTML = html; else box.textContent = text || '';
    el.appendChild(box);
  }

  function updateAlgoCockpit(result, replay) {
    const idx = state.algo.stepIndex;
    const steps = result ? result.steps : [];
    const step = result && idx >= 0 && idx < steps.length ? steps[idx] : null;
    const total = steps.length;
    const now = step ? idx + 1 : 0;
    setText('algoStepNow', step ? String(step.seq) : '—'); setText('algoStepTotal', String(total));
    const pct = total ? Math.round(now / total * 1000) / 10 : 0;
    $('algoProgressFill').style.width = pct + '%';
    setText('algoProgressChip', now + ' / ' + total + ' 步');
    const pill = $('algoEventPill'); pill.className = 'event-pill ' + (step ? 'event-' + step.type.replace(/_/g, '-') : 'event-idle');
    pill.textContent = step ? step.type_label : '待播放';
    setText('algoStepTypeHint', step ? ('第 ' + step.seq + ' 步 · ' + step.type_label) : (result ? '准备就绪' : '等待运行'));
    setText('algoReason', step ? step.reason : (result ? '回放尚未开始。点击“开始”或“单步”进入 C 后端生成的执行步骤。' : algoIntroReason()));
    setText('algoCumulative', fmtCost(step ? step.cumulative_cost : 0));
    setText('algoAccepted', String(replay.accepted.size));
    setText('algoRejected', String(replay.rejected.size));
    const labels = labelsForStep(result, idx);
    const comps = new Set(labels).size;
    setText('algoComponents', result ? (comps || result.component_count || '—') : '—');
    setText('algoSelectedChip', replay.accepted.size + ' 条');
    setText('algoMetricNote', algoMetricNoteText(result));
    highlightAlgoCode(step);
    const notice = $('algoNotice');
    if (!result) updateNotice(notice, null);
    else if (result.result_kind === 'msf') {
      updateNotice(notice, 'warn', null, '网络不连通：不存在覆盖全部城市的单棵最小生成树。后端已按 ' + result.component_count + ' 个连通分量生成最小生成森林，各分量成本合计 ' + fmtCost(result.total_cost) + ' 万元。');
    } else if (step && step.type === 'finish') {
      updateNotice(notice, 'success', null, result.message);
    } else if (result.result_kind === 'empty') {
      updateNotice(notice, '', null, result.message);
    } else { updateNotice(notice, null); }
    const has = !!result;
    $('btnAlgoPrev').disabled = !has || idx <= -1;
    $('btnAlgoNext').disabled = !has || idx >= total - 1;
    $('btnAlgoPlay').disabled = !has;
    $('btnAlgoReset').disabled = !has || (idx < 0 && !state.algo.playing);
    const playing = state.algo.playing;
    setText('algoPlayLabel', playing ? '暂停' : (idx < 0 ? '开始' : (idx >= total - 1 ? '重播' : '继续')));
    const icon = $('algoPlayIcon'); if (icon) icon.setAttribute('d', playing ? 'M7 5h3v14H7V5Zm7 0h3v14h-3V5Z' : 'M7 5v14l11-7L7 5Z');
    $('btnAlgoPlay').setAttribute('aria-label', playing ? '暂停回放' : (idx < 0 ? '开始回放' : (idx >= total - 1 ? '重新播放' : '继续播放')));
    const hint = $('algoCanvasHint');
    if (hint) hint.textContent = result ? ('当前步骤 ' + now + ' / ' + total + ' · 点击下方时间线可跳到任意步骤') : '当前步骤的线路与节点高亮已同步到右侧代码当前行';
  }

  function renderAlgoAccepted(result, replay) {
    const box = $('algoResultBody'); clear(box);
    if (!result) { box.appendChild(h('div', { class: 'empty-inline compact', text: '运行后同步显示当前已接纳的线路。' })); return; }
    const order = replay.acceptedOrder;
    if (!order.length) { box.appendChild(h('div', { class: 'empty-inline compact', text: '当前步骤尚未接纳任何线路。尝试点击“下一步”或“开始”。' })); return; }
    const table = h('table', { class: 'mini-result-table' }, h('thead', null, h('tr', null, h('th', { text: '顺序' }), h('th', { text: '已接纳线路' }), h('th', { class: 'text-right', text: '成本（万元）' }))));
    const tbody = h('tbody');
    order.forEach((ei, n) => {
      const r = result.roads[ei]; if (!r) return;
      const comp = result.vertex_component ? result.vertex_component[r.u_index] : 1;
      tbody.appendChild(h('tr', null, h('td', null, h('span', { class: 'mini-order', text: String(n + 1).padStart(2, '0') })), h('td', null, h('span', { class: 'route-cell' }, r.u_name, h('i', { text: '↔' }), r.v_name), h('span', { class: 'table-sub', text: 'C' + comp + ' · 成本 ' + fmtCost(r.cost) + ' 万元' })), h('td', { class: 'cost-cell' }, fmtCost(r.cost))));
    });
    table.appendChild(tbody); box.appendChild(table);
    box.appendChild(h('div', { class: 'mini-result-total' }, h('span', { text: '当前累计 · ' + order.length + ' 条线路' }), h('b', { text: fmtCost(replay.step ? replay.step.cumulative_cost : 0) + ' 万元' })));
  }

  function renderAlgorithmFrame() {
    const result = currentAlgoResult();
    const idx = state.algo.stepIndex;
    const replay = computeReplayState(result, idx);
    renderAlgorithmSvg(result, idx, replay);
    updateStepListActive();
    updateAlgoCockpit(result, replay);
    renderAlgoAccepted(result, replay);
  }

  function renderAlgorithmEmpty(hasStale) {
    state.algo.results[state.algo.algorithm] = null; state.algo.stepIndex = -1;
    buildStepList(null);
    const replay = computeReplayState(null, -1);
    renderAlgorithmSvg(null, -1, replay); updateAlgoCockpit(null, replay); renderAlgoAccepted(null, replay);
    setText('algoEmptyTitle', hasStale ? '当前网络图已更新' : '等待运行算法');
    setText('algoEmptyText', hasStale ? '最近一次方案属于旧图快照。点击“运行并播放”为当前图生成新的后端步骤。' : '选择算法与起点后，点击右上角的“运行并播放”。');
    show($('algoEmptyState'), true);
  }

  function setAlgorithmResult(entry, options = {}) {
    if (!entry) return;
    const alg = entry.result.algorithm;
    state.algo.results[alg] = entry;
    state.algo.algorithm = alg;
    updateAlgoHeadings(); populateStartSelects();
    if (options.reset !== false) state.algo.stepIndex = 0; else if (state.algo.stepIndex >= entry.result.steps.length) state.algo.stepIndex = entry.result.steps.length - 1;
    if (state.algo.stepIndex < 0) state.algo.stepIndex = 0;
    buildStepList(entry.result);
    renderAlgorithmFrame();
    if (options.autoplay) startAlgoPlayback();
  }

  function pauseAlgoPlayback() {
    state.algo.playing = false; if (state.algo.timer) { clearTimeout(state.algo.timer); state.algo.timer = null; }
    const result = currentAlgoResult(); if (result) { const replay = computeReplayState(result, state.algo.stepIndex); updateAlgoCockpit(result, replay); }
  }
  function scheduleAlgoTick() {
    if (state.algo.timer) clearTimeout(state.algo.timer);
    state.algo.timer = setTimeout(() => {
      state.algo.timer = null; const result = currentAlgoResult(); if (!result || !state.algo.playing) return;
      if (state.algo.stepIndex >= result.steps.length - 1) { state.algo.playing = false; renderAlgorithmFrame(); return; }
      state.algo.stepIndex++; renderAlgorithmFrame(); scheduleAlgoTick();
    }, state.algo.speedMs);
  }
  function startAlgoPlayback() {
    const result = currentAlgoResult(); if (!result) return;
    if (state.algo.stepIndex >= result.steps.length - 1) state.algo.stepIndex = 0;
    if (state.algo.stepIndex < 0) state.algo.stepIndex = 0;
    state.algo.playing = true; renderAlgorithmFrame(); scheduleAlgoTick();
  }
  function toggleAlgoPlayback() {
    if (!currentAlgoResult()) return;
    if (state.algo.playing) { pauseAlgoPlayback(); return; }
    startAlgoPlayback();
  }
  function setAlgorithmStep(index) {
    const result = currentAlgoResult(); if (!result) return;
    state.algo.stepIndex = clamp(index, -1, result.steps.length - 1);
    renderAlgorithmFrame();
  }
  function stepAlgorithmNext() { pauseAlgoPlayback(); setAlgorithmStep(state.algo.stepIndex + 1); }
  function stepAlgorithmPrev() { pauseAlgoPlayback(); setAlgorithmStep(state.algo.stepIndex - 1); }
  function resetAlgorithmPlayback() { pauseAlgoPlayback(); state.algo.stepIndex = -1; renderAlgorithmFrame(); }

  async function ensureAlgorithmForCurrent(token) {
    const alg = state.algo.algorithm;
    const loaded = state.algo.results[alg];
    if (loaded && loaded.result && loaded.result.graph_fingerprint === currentFingerprint()) {
      setAlgorithmResult(loaded, { reset: false }); return;
    }
    const summary = getLatestCurrentSummary(alg);
    if (!summary) {
      const anyLatest = state.dashboard.latest_by_algorithm ? state.dashboard.latest_by_algorithm[alg] : null;
      if (token === state.routeSeq) renderAlgorithmEmpty(!!anyLatest);
      return;
    }
    try {
      const detail = await getRunDetail(summary.id);
      if (token !== state.routeSeq || state.algo.algorithm !== alg) return;
      if (detail.result.graph_fingerprint !== currentFingerprint()) { renderAlgorithmEmpty(true); return; }
      setAlgorithmResult({ run: detail.run, result: detail.result }, { reset: false });
    } catch (err) { if (token === state.routeSeq) { renderAlgorithmEmpty(false); handleActionError(err, '读取最近方案失败'); } }
  }

  async function enterAlgorithm(token) {
    updateAlgoHeadings(); populateStartSelects();
    const result = currentAlgoResult();
    if (result) {
      if (result.graph_fingerprint !== currentFingerprint()) { await ensureAlgorithmForCurrent(token); }
      else { buildStepList(result); renderAlgorithmFrame(); }
    } else {
      renderAlgorithmEmpty(false);
      await ensureAlgorithmForCurrent(token);
    }
  }

  async function switchAlgorithm(algorithm) {
    if (state.algo.algorithm === algorithm) return;
    pauseAlgoPlayback(); state.algo.algorithm = algorithm; state.algo.stepIndex = -1;
    updateAlgoHeadings(); populateStartSelects();
    const token = state.routeSeq;
    state.algo.results[algorithm] = state.algo.results[algorithm] || null;
    const loaded = state.algo.results[algorithm];
    if (loaded && loaded.result.graph_fingerprint === currentFingerprint()) setAlgorithmResult(loaded, { reset: true });
    else { renderAlgorithmEmpty(false); await ensureAlgorithmForCurrent(token); }
  }

  async function runAlgorithmOptimization(button) {
    pauseAlgoPlayback();
    const alg = state.algo.algorithm;
    const body = { algorithm: alg };
    if (alg === 'prim' && state.algo.startCityId) body.start_city_id = state.algo.startCityId;
    await withButtonBusy(button, '正在计算并写入 MySQL…', async () => {
      try {
        const data = await apiJson('/api/optimize', 'POST', body);
        cacheOptimizeResponse(data);
        const entry = data.runs[0];
        syncAlgoResultsFromEntries(data.runs || []);
        state.dashboard = await api('/api/dashboard');
        setAlgorithmResult({ run: entry.summary, result: entry.result }, { reset: true });
        toast(algorithmLabel(alg) + ' 方案已生成并保存为运行 #' + entry.run_id + '，共 ' + entry.result.selected_count + ' 条线路。', 'success');
        startAlgoPlayback();
      } catch (err) { handleActionError(err, '运行算法失败'); }
    });
  }

  /* ---------------- Result comparison page ---------------- */
  function comparisonTable(result, algorithm) {
    const wrap = h('article', { class: 'card table-card' },
      h('div', { class: 'card-head' },
        h('div', null, h('span', { class: 'card-kicker', text: 'SELECTED EDGES · ' + algorithm.toUpperCase() }), h('h2', { text: algorithmLabel(algorithm) + ' 选中线路' })),
        h('span', { class: 'count-chip', text: result.selected_count + ' 条' })
      )
    );
    const scroll = h('div', { class: 'table-scroll' });
    const table = h('table', null, h('thead', null, h('tr', null, h('th', { text: '顺序' }), h('th', { text: '线路（无向）' }), h('th', { class: 'text-right', text: '成本（万元）' }), h('th', { text: '所属分量' }))));
    const tbody = h('tbody');
    if (!result.selected_edges.length) tbody.appendChild(emptyTableRow(4, result.city_count ? '单城市无需铺设道路。' : '当前为空图，没有选中线路。'));
    else result.selected_edges.forEach((e) => {
      tbody.appendChild(h('tr', null,
        h('td', null, h('span', { class: 'run-id', text: String(e.order).padStart(2, '0') })),
        h('td', null, h('span', { class: 'route-cell' }, e.u_name, h('i', { text: '↔' }), e.v_name), h('span', { class: 'table-sub', text: e.u_code + ' · ' + e.v_code + ' · 道路 #' + e.road_id })),
        h('td', { class: 'cost-cell' }, fmtCost(e.cost)),
        h('td', null, h('span', { class: 'count-chip', text: 'C' + e.component_no }))
      ));
    });
    table.appendChild(tbody); scroll.appendChild(table); wrap.appendChild(scroll); return wrap;
  }

  function buildCompareCard(algorithm, entry, maxMs) {
    const r = entry.result; const isPrim = algorithm === 'prim';
    const ms = Number(r.elapsed_ms || 0); const pct = maxMs > 0 ? Math.max(6, Math.min(100, ms / maxMs * 100)) : 0;
    const card = h('article', { class: 'compare-card ' + algorithm },
      h('div', { class: 'compare-card-top' }, h('span', { class: 'alg-badge ' + algorithm, text: r.algorithm_label || algorithmLabel(algorithm) }), h('span', { class: 'run-ref', text: '运行 #' + entry.run.id })),
      h('div', { class: 'compare-cost' }, h('span', { text: r.connected || r.result_kind === 'trivial' ? '总成本' : '森林总成本' }), h('strong', { text: fmtCost(r.total_cost) }), h('em', { text: '万元' })),
      h('div', { class: 'compare-tagline', text: isPrim ? '邻接表 + 自行实现的小顶堆（惰性删除）' : '动态边数组 + 归并排序 + 并查集（路径压缩 + 按秩合并）' }),
      h('div', { class: 'compare-metrics' },
        h('div', null, h('span', { text: '选中边数' }), h('b', { text: String(r.selected_count) })),
        h('div', null, h('span', { text: '连通分量' }), h('b', { text: String(r.component_count) })),
        h('div', null, h('span', { text: '关键操作数' }), h('b', { text: fmtInt(r.operation_count) })),
        h('div', null, h('span', { text: '比较次数' }), h('b', { text: fmtInt(r.comparison_count) }))
      ),
      h('div', { class: 'time-bar-row' }, h('span', { text: '实测耗时' }), h('div', { class: 'time-track' }, h('i', { style: { width: pct + '%' } })), h('b', { text: fmtElapsed(ms) }))
    );
    return card;
  }

  function renderComparison() {
    const box = $('compareContent'); clear(box);
    const entries = state.comparison.entries;
    if (!entries || !entries.kruskal || !entries.prim) { renderComparisonEmpty(false); return; }
    const k = entries.kruskal, p = entries.prim; const kr = k.result, pr = p.result;
    const costEqual = Math.abs(Number(kr.total_cost) - Number(pr.total_cost)) < 0.005;
    const countEqual = kr.selected_count === pr.selected_count && kr.component_count === pr.component_count;
    const setK = (kr.selected_edges || []).map((e) => e.edge_index).sort((a, b) => a - b).join(',');
    const setP = (pr.selected_edges || []).map((e) => e.edge_index).sort((a, b) => a - b).join(',');
    const setsEqual = setK === setP;
    const stack = h('div', { class: 'compare-stack' });

    let bannerClass = 'compare-banner', bannerIcon = '✓', bannerTitle = '', bannerText = '';
    if (!kr.city_count) {
      bannerClass += ' neutral'; bannerIcon = '∅'; bannerTitle = '当前图为空，没有可对比的线路';
      bannerText = 'Kruskal 与 Prim 均返回空方案（0 条边，成本 0.00 万元）。添加城市与道路后重新运行即可得到真实对比。';
    } else if (!costEqual) {
      bannerClass += ' warn'; bannerIcon = '!'; bannerTitle = '总成本不一致，请重新运行对比';
      bannerText = 'Kruskal 为 ' + fmtCost(kr.total_cost) + ' 万元，Prim 为 ' + fmtCost(pr.total_cost) + ' 万元。请检查后端返回。';
    } else if (!kr.connected) {
      bannerIcon = '!'; bannerTitle = '不存在覆盖全部城市的单棵最小生成树 · 森林总成本 ' + fmtCost(kr.total_cost) + ' 万元';
      bannerText = '图包含 ' + kr.component_count + ' 个连通分量。Kruskal 与 Prim 均按分量生成最小生成森林，共 ' + kr.selected_count + ' 条线路；' + (setsEqual ? '本次选边集合一致。' : '总成本一致，选边集合因等权/并列候选不同。');
    } else if (kr.result_kind === 'trivial') {
      bannerTitle = '单城市网络：无需铺设道路，成本为 0.00 万元';
      bannerText = 'Kruskal 与 Prim 均返回 0 条选中边、1 个连通分量，结果一致。';
    } else {
      bannerTitle = '同一张图，两种算法得到一致的最小总成本 · ' + fmtCost(kr.total_cost) + ' 万元';
      bannerText = '两种算法均选中 ' + kr.selected_count + ' 条线路、' + kr.component_count + ' 个连通分量；' + (setsEqual ? '本次选边集合一致，成本与边数校验通过。' : '总成本一致，但选边集合不同——等权边或并列候选允许存在多个最优解。');
    }
    stack.appendChild(h('div', { class: bannerClass + (costEqual && kr.connected ? ' success' : '') },
      h('span', { class: 'compare-banner-icon', text: bannerIcon }),
      h('div', { class: 'compare-banner-copy' }, h('strong', { text: bannerTitle }), h('span', { text: bannerText })),
      h('span', { class: 'compare-badge', text: '同期同图 · 运行 #' + k.run.id + ' / #' + p.run.id })
    ));

    const maxMs = Math.max(Number(kr.elapsed_ms || 0), Number(pr.elapsed_ms || 0));
    stack.appendChild(h('div', { class: 'compare-grid' }, buildCompareCard('kruskal', k, maxMs), buildCompareCard('prim', p, maxMs)));

    /* main map + insights */
    const viewAlg = state.comparison.view === 'prim' ? 'prim' : 'kruskal';
    const chosen = viewAlg === 'prim' ? pr : kr;
    const mapCard = h('article', { class: 'card compare-topology-card' });
    const mapHead = h('div', { class: 'card-head' },
      h('div', null, h('span', { class: 'card-kicker', text: 'SELECTED TOPOLOGY' }), h('h2', { text: '选中线路拓扑' })),
      h('div', { class: 'segmented mini', role: 'tablist', 'aria-label': '选择对比展示的算法' })
    );
    ['kruskal', 'prim'].forEach((a) => {
      const b = h('button', { type: 'button', class: 'segment' + (viewAlg === a ? ' active' : ''), text: algorithmLabel(a), onclick: () => { state.comparison.view = a; renderComparison(); } });
      mapHead.lastChild.appendChild(b);
    });
    mapCard.appendChild(mapHead);
    const mapDiv = h('div', { class: 'compare-map', id: 'compareMap' });
    if (!chosen.cities || !chosen.cities.length) mapDiv.appendChild(h('div', { class: 'overview-svg-empty', text: '当前图为空，没有可展示的线路。' }));
    else {
      const mapSvg = svgEl('svg', { class: 'topology-svg', viewBox: '0 0 1000 640', 'aria-hidden': 'true' });
      mapDiv.appendChild(mapSvg);
      const selected = new Set((chosen.selected_edges || []).map((e) => e.edge_index));
      drawStaticTopology(mapSvg, chosen.cities, chosen.roads, chosen.vertex_component, selected, { labelMode: 'selected', dimUnselected: true });
    }
    mapCard.appendChild(mapDiv);
    mapCard.appendChild(h('div', { class: 'map-caption' },
      h('span', null, h('i', { class: 'legend-dot' }), '当前显示：' + algorithmLabel(viewAlg) + ' · 绿色线路为选中边'),
      h('span', { text: (chosen.result_kind === 'msf' ? '按分量展示' : '单棵生成树') + ' · ' + chosen.selected_count + ' 条线路' })
    ));

    const insights = h('article', { class: 'card compare-insights' },
      h('div', { class: 'card-head' }, h('div', null, h('span', { class: 'card-kicker', text: 'READ-OUT' }), h('h2', { text: kr.connected ? '结果校验与口径' : '分量结果与口径' }))),
      h('div', { class: 'insight-body' })
    );
    const ib = insights.lastChild;
    const il = h('ul', { class: 'insight-list' });
    il.appendChild(h('li', { class: costEqual ? '' : 'warn', text: costEqual ? '总成本一致：两种算法均为 ' + fmtCost(kr.total_cost) + ' 万元。' : '总成本不一致：请点击右上角重新运行对比。' }));
    il.appendChild(h('li', { class: countEqual ? '' : 'warn', text: countEqual ? '选中边数与连通分量数一致：' + kr.selected_count + ' 条边 / ' + kr.component_count + ' 个分量。' : '选中边数或连通分量数不同，请重新检查。' }));
    il.appendChild(h('li', { class: setsEqual ? '' : 'note', text: setsEqual ? '本次选边集合一致（同一条边在两算法中均被选中）。' : '本次选边集合不同，但总成本一致：这是等权边或并列候选造成的多个最优解。' }));
    il.appendChild(h('li', { class: 'note', text: '耗时为同一台机器上的真实后端测量，含 JSON 步骤采集；极小图会受系统调度影响，请多看趋势而非只看单次。' }));
    ib.appendChild(il);
    if (!kr.connected && kr.city_count > 0) {
      ib.appendChild(h('div', { class: 'snapshot-section-title', text: '各连通分量的最小生成树' }));
      const ct = h('table', { class: 'component-table' }, h('thead', null, h('tr', null, h('th', { text: '分量' }), h('th', { text: '包含城市' }), h('th', { text: '选边' }), h('th', { class: 'text-right', text: '成本（万元）' }))));
      const ctb = h('tbody');
      (kr.components || []).forEach((c) => {
        const names = (c.city_indices || []).map((i) => kr.cities[i] ? kr.cities[i].name : '').filter(Boolean).join('、');
        ctb.appendChild(h('tr', null, h('td', null, h('span', { class: 'count-chip', text: 'C' + c.component_no })), h('td', { text: names }), h('td', { text: c.edge_count + ' 条' }), h('td', { class: 'cost-cell' }, fmtCost(c.total_cost))));
      });
      ct.appendChild(ctb); ib.appendChild(ct);
    }
    ib.appendChild(h('div', { class: 'definition-box', html: '<b>操作口径</b><br>Kruskal：排序比较次数 + 并查集 Find 调用次数 + 边考察次数。<br>Prim：邻接表扫描次数 + 小顶堆 Push/Pop 次数 + 成功松弛次数。<br>两套计数定义不同，关键操作数不直接横向比较，仅用于解释各自执行代价。' }));
    stack.appendChild(h('div', { class: 'compare-main' }, mapCard, insights));

    stack.appendChild(h('div', { class: 'compare-tables' }, comparisonTable(kr, 'kruskal'), comparisonTable(pr, 'prim')));
    box.appendChild(stack);
  }

  function renderComparisonEmpty(hasStale) {
    const box = $('compareContent'); clear(box);
    const card = h('div', { class: 'card compare-empty' },
      h('div', { class: 'empty-orbit', html: '<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="currentColor" stroke-width="1.7"><path d="M4 18 9 8l4 5 3-7 4 12"/><path d="M3 21h18"/></svg>' }),
      h('h2', { text: hasStale ? '当前网络图已更新，旧方案不再适合直接对比' : '还没有可对比的同期方案' }),
      h('p', { text: hasStale ? '历史运行快照仍然保留。请点击下方按钮，为当前图同时运行 Kruskal 与 Prim，得到同一份图的同期结果。' : '点击“运行一轮对比”，C17 后端会在同一份图数据与同一个 Prim 起点上分别运行 Kruskal 和 Prim，并新增两条运行记录。' }),
      h('button', { class: 'btn btn-primary', type: 'button', text: '运行 Kruskal / Prim 对比', onclick: (evt) => runComparison(evt.currentTarget) })
    );
    box.appendChild(card);
  }

  async function loadComparisonData(token) {
    const kSum = getLatestCurrentSummary('kruskal'), pSum = getLatestCurrentSummary('prim');
    const anyLatest = state.dashboard && state.dashboard.latest_by_algorithm && (state.dashboard.latest_by_algorithm.kruskal || state.dashboard.latest_by_algorithm.prim);
    if (!kSum || !pSum) { state.comparison.entries = null; if (token === state.routeSeq) renderComparisonEmpty(!!anyLatest); return; }
    const previous = state.comparison.entries;
    if (previous && previous.kruskal.run.id === kSum.id && previous.prim.run.id === pSum.id) { renderComparison(); return; }
    $('compareContent').replaceChildren(h('div', { class: 'card loading-panel' }, h('span', { class: 'spinner' }), h('span', { text: '正在读取 Kruskal 与 Prim 的同期结果…' })));
    try {
      const [kd, pd] = await Promise.all([getRunDetail(kSum.id), getRunDetail(pSum.id)]);
      if (token !== state.routeSeq) return;
      state.comparison.entries = { kruskal: { run: kd.run, result: kd.result }, prim: { run: pd.run, result: pd.result } };
      state.comparison.view = 'kruskal';
      renderComparison();
    } catch (err) { if (token === state.routeSeq) { renderComparisonEmpty(false); handleActionError(err, '读取对比结果失败'); } }
  }

  async function enterComparison(token) { populateStartSelects(); await loadComparisonData(token); }

  async function runComparison(button) {
    const g = state.graph;
    if (!g || !g.cities.length) { toast('当前网络为空，请先添加城市或导入样例网络。', 'info'); return; }
    if (button && button.dataset.busy === '1') return;
    if (button) button.dataset.busy = '1';
    try {
      await withButtonBusy(button, '正在计算 Kruskal 与 Prim…', async () => {
        const body = { algorithm: 'both' };
        if (state.comparison.startCityId) body.start_city_id = state.comparison.startCityId;
        let data;
        try { data = await apiJson('/api/optimize', 'POST', body); }
        catch (err) { handleActionError(err, '运行对比失败'); return; }
        cacheOptimizeResponse(data);
        const entries = data.runs || [];
        syncAlgoResultsFromEntries(entries);
        state.dashboard = await api('/api/dashboard');
        if (entries.length >= 2) toast('同期对比完成：Kruskal ' + fmtCost(entries[0].result.total_cost) + ' 万元，Prim ' + fmtCost(entries[1].result.total_cost) + ' 万元；已保存运行 #' + entries[0].run_id + '、#' + entries[1].run_id + '。', 'success', 5200);
        await loadComparisonData(state.routeSeq);
      });
    } catch (err) { handleActionError(err, '运行对比失败'); }
    finally { if (button) button.dataset.busy = '0'; }
  }

  /* ---------------- History ---------------- */
  function renderHistory() {
    const body = $('historyTableBody'); if (!body) return; clear(body);
    const all = state.history.runs || [];
    const list = state.history.filter === 'all' ? all : all.filter((r) => r.algorithm === state.history.filter);
    setText('historyCountChip', list.length === all.length ? (all.length + ' 条') : (list.length + ' / ' + all.length + ' 条'));
    document.querySelectorAll('#historyFilters .filter-chip').forEach((b) => b.classList.toggle('active', b.dataset.filter === state.history.filter));
    show($('historyEmpty'), !list.length);
    if (!list.length) return;
    list.forEach((r) => {
      const ts = shortTimestamp(r.created_at);
      const isMsf = r.result_kind === 'msf';
      const statusClass = r.result_kind === 'empty' ? 'neutral' : (isMsf ? 'warn' : 'good');
      const statusText = isMsf ? ('最小生成森林 · ' + r.component_count + ' 个分量') : (r.result_kind === 'empty' ? '空图' : (r.result_kind === 'trivial' ? '单城市 · 无需铺路' : '最小生成树 · 连通'));
      const tr = h('tr', null,
        h('td', null, h('span', { class: 'run-id', text: '#' + r.id })),
        h('td', null, h('span', { class: 'run-time' }, ts.date, h('small', { text: ts.time }))),
        h('td', null, h('span', { class: 'alg-badge ' + r.algorithm, text: r.algorithm_label || algorithmLabel(r.algorithm) }), r.has_start ? h('span', { class: 'table-sub', text: '起点 ' + r.start_city_name }) : null),
        h('td', { text: r.city_count + ' 城 / ' + r.road_count + ' 路' }),
        h('td', null, h('span', { class: 'status-dot-inline ' + statusClass, text: statusText })),
        h('td', { class: 'cost-cell' }, fmtCost(r.total_cost)),
        h('td', { class: 'text-right', text: fmtElapsed(r.elapsed_ms) }),
        h('td', { class: 'text-right', text: fmtInt(r.operation_count) }),
        h('td', { class: 'text-right' }, h('span', { class: 'history-actions' }, h('button', { type: 'button', class: 'btn-view', text: '查看快照', onclick: () => openRunSnapshot(r.id) }), h('button', { type: 'button', class: 'mini-btn danger', text: '删除', onclick: () => deleteRun(r.id) })))
      );
      body.appendChild(tr);
    });
  }
  async function loadHistory(token) {
    const body = $('historyTableBody'); if (body) { clear(body); body.appendChild(emptyTableRow(9, '正在读取历史运行记录…')); }
    try { const data = await api('/api/runs?limit=100'); if (token !== state.routeSeq) return; state.history.runs = data.runs || []; renderHistory(); }
    catch (err) { if (token === state.routeSeq) { renderHistory(); handleActionError(err, '读取历史方案失败'); } }
  }
  async function enterHistory(token) { await loadHistory(token); }

  async function deleteRun(id) {
    const ok = await confirmAction({ title: '删除历史运行 #' + id + '？', message: '将永久删除这条运行记录、分量汇总及选中边快照。\n当前城市、道路与其他历史运行不会受影响。', danger: true, confirmLabel: '删除运行' });
    if (!ok) return;
    try {
      await api('/api/runs/' + id, { method: 'DELETE' });
      state.runCache.delete(String(id));
      state.algo.results = { kruskal: null, prim: null }; state.comparison.entries = null; state.algo.stepIndex = -1; state.overviewHighlight = null;
      state.dashboard = await api('/api/dashboard');
      await loadHistory(state.routeSeq);
      toast('历史运行 #' + id + ' 已删除。', 'success');
    } catch (err) { handleActionError(err, '删除历史运行失败'); }
  }

  function snapshotSelectedTable(result) {
    const wrap = h('div', { class: 'snapshot-selected' }, h('div', { class: 'snapshot-section-title', text: '选中线路快照 · ' + result.selected_count + ' 条' }));
    const scroll = h('div', { class: 'table-scroll' });
    const table = h('table', null, h('thead', null, h('tr', null, h('th', { text: '顺序' }), h('th', { text: '线路（快照端点）' }), h('th', { class: 'text-right', text: '成本（万元）' }), h('th', { text: '分量' }))));
    const tb = h('tbody');
    if (!result.selected_edges.length) tb.appendChild(emptyTableRow(4, result.city_count ? '单城市无需铺设道路。' : '空图，没有选中线路。'));
    else result.selected_edges.forEach((e) => tb.appendChild(h('tr', null, h('td', null, h('span', { class: 'run-id', text: String(e.order).padStart(2, '0') })), h('td', null, h('span', { class: 'route-cell' }, e.u_name, h('i', { text: '↔' }), e.v_name), h('span', { class: 'table-sub', text: e.u_code + ' · ' + e.v_code + ' · 成本快照保留' })), h('td', { class: 'cost-cell' }, fmtCost(e.cost)), h('td', null, h('span', { class: 'count-chip', text: 'C' + e.component_no })))));
    table.appendChild(tb); scroll.appendChild(table); wrap.appendChild(scroll); return wrap;
  }

  async function openRunSnapshot(id) {
    let detail;
    try { detail = await getRunDetail(id); } catch (err) { handleActionError(err, '读取历史快照失败'); return; }
    const r = detail.result, run = detail.run; const dialog = $('runDialog'), bodyEl = $('runDialogBody'); clear(bodyEl);
    setText('runDialogTitle', '历史方案快照 · 运行 #' + run.id);
    setText('runDialogSub', (run.algorithm_label || algorithmLabel(run.algorithm)) + ' · ' + fmtTimestamp(run.created_at) + ' · ' + run.city_count + ' 城 / ' + run.road_count + ' 路');

    const mapCard = h('div', { class: 'snapshot-map-card' });
    const mapDiv = h('div', { class: 'snapshot-map' });
    if (r.cities && r.cities.length) { const svg = svgEl('svg', { class: 'topology-svg', viewBox: '0 0 1000 640', 'aria-hidden': 'true' }); mapDiv.appendChild(svg); drawStaticTopology(svg, r.cities, r.roads, r.vertex_component, new Set(r.selected_edges.map((e) => e.edge_index)), { labelMode: 'selected', dimUnselected: true }); }
    else mapDiv.appendChild(h('div', { class: 'overview-svg-empty', text: '该快照对应的图为空。' }));
    mapCard.appendChild(mapDiv); mapCard.appendChild(h('p', { class: 'snapshot-note', style: { marginTop: '8px' }, text: '网络图来自本次运行的图数据快照；后来修改或删除城市、道路不会改变这里。' }));

    const side = h('div', { class: 'snapshot-side-card' },
      h('span', { class: 'card-kicker', text: 'RUN RESULT' }),
      h('div', { class: 'snapshot-cost' }, fmtCost(r.total_cost), h('small', { text: '万元 · ' + resultKindLabel(r) })),
      h('p', { class: 'snapshot-desc', text: r.message }),
      h('div', { class: 'snapshot-kvs' },
        h('div', { class: 'snapshot-kv' }, h('span', { text: '算法' }), h('b', { text: algorithmLabel(r.algorithm) })),
        h('div', { class: 'snapshot-kv' }, h('span', { text: '连通分量' }), h('b', { text: r.component_count })),
        h('div', { class: 'snapshot-kv' }, h('span', { text: '选中边数' }), h('b', { text: r.selected_count })),
        h('div', { class: 'snapshot-kv' }, h('span', { text: 'Prim 起点' }), h('b', { text: r.start_city_name || '不适用' })),
        h('div', { class: 'snapshot-kv' }, h('span', { text: '实测耗时' }), h('b', { text: fmtElapsed(r.elapsed_ms) })),
        h('div', { class: 'snapshot-kv' }, h('span', { text: '关键操作' }), h('b', { text: fmtInt(r.operation_count) })),
        h('div', { class: 'snapshot-kv' }, h('span', { text: '比较次数' }), h('b', { text: fmtInt(r.comparison_count) })),
        h('div', { class: 'snapshot-kv' }, h('span', { text: '回放步骤' }), h('b', { text: r.steps.length + ' 步' }))
      )
    );
    bodyEl.appendChild(h('div', { class: 'snapshot-top' }, mapCard, side));
    if (r.result_kind === 'msf') bodyEl.appendChild(h('div', { class: 'notice warn', text: '不存在覆盖全部城市的单棵最小生成树。该快照按 ' + r.component_count + ' 个连通分量保存了最小生成森林。' }));
    if (!r.connected && r.city_count > 0) {
      const components = h('div', { class: 'snapshot-components' }, h('div', { class: 'snapshot-section-title', text: '各连通分量汇总' }));
      const ct = h('table', { class: 'component-table' }, h('thead', null, h('tr', null, h('th', { text: '分量' }), h('th', { text: '包含城市' }), h('th', { text: '选边数' }), h('th', { class: 'text-right', text: '分量成本（万元）' }))));
      const tb = h('tbody');
      (r.components || []).forEach((c) => tb.appendChild(h('tr', null, h('td', null, h('span', { class: 'count-chip', text: 'C' + c.component_no })), h('td', { text: c.city_indices.map((i) => r.cities[i] ? r.cities[i].name : '').filter(Boolean).join('、') }), h('td', { text: c.edge_count + ' 条' }), h('td', { class: 'cost-cell' }, fmtCost(c.total_cost)))));
      ct.appendChild(tb); components.appendChild(ct); bodyEl.appendChild(components);
    }
    bodyEl.appendChild(snapshotSelectedTable(r));
    bodyEl.appendChild(h('p', { class: 'snapshot-note', text: '快照包含：运行元数据、图数据、选中边端点/成本、分量汇总、算法步骤。历史运行与当前网络相互独立。' }));
    dialog.showModal();
  }

  /* ---------------- Data management ---------------- */
  function renderDataTables() {
    if (!state.graph) return;
    const citiesBody = $('dataCityTableBody'), roadsBody = $('dataRoadTableBody'); if (!citiesBody || !roadsBody) return;
    clear(citiesBody); clear(roadsBody);
    const cities = state.graph.cities || [], roads = state.graph.roads || [];
    setText('dataCityCount', cities.length + ' 行'); setText('dataRoadCount', roads.length + ' 行');
    if (!cities.length) citiesBody.appendChild(emptyTableRow(6, 'cities 表当前没有记录。'));
    else cities.forEach((c) => citiesBody.appendChild(h('tr', null, h('td', { class: 'run-id', text: '#' + c.id }), h('td', null, h('span', { class: 'table-code', text: c.code })), h('td', { class: 'table-primary', text: c.name }), h('td', { class: 'cheap', text: fmtCost(c.x) }), h('td', { class: 'cheap', text: fmtCost(c.y) }), h('td', null, h('span', { class: 'ellipsis-cell', text: c.description || '—', title: c.description || '' })))));
    if (!roads.length) roadsBody.appendChild(emptyTableRow(5, 'roads 表当前没有记录。'));
    else roads.forEach((r) => roadsBody.appendChild(h('tr', null, h('td', { class: 'run-id', text: '#' + r.id }), h('td', null, h('span', { class: 'route-cell', text: r.a_name }), h('span', { class: 'table-sub', text: r.a_code })), h('td', null, h('span', { class: 'route-cell', text: r.b_name }), h('span', { class: 'table-sub', text: r.b_code })), h('td', { class: 'cost-cell' }, fmtCost(r.cost)), h('td', null, h('span', { class: 'ellipsis-cell', text: r.note || '—', title: r.note || '' })))));
  }
  function renderDataPage() {
    const hlt = state.health;
    if (hlt && hlt.ok && hlt.database) {
      setText('dbStripTitle', 'MySQL 已连接 · 数据已持久化');
      setText('dbStripSub', '数据库 ' + hlt.database.name + ' 使用 InnoDB 与 ' + (hlt.database.charset || 'utf8mb4') + '；城市、道路、运行与选中边快照均已写入。');
      setText('dbServerVersion', 'MySQL ' + hlt.database.server_version);
      setText('dbName', hlt.database.name + ' / ' + (hlt.database.charset || 'utf8mb4'));
      setText('dbRunCount', String(hlt.counts ? hlt.counts.runs : '—') + ' 条');
    } else {
      setText('dbStripTitle', 'MySQL 连接状态待检查'); setText('dbStripSub', '点击“刷新数据库状态”重新检查。');
    }
    renderDataTables();
  }
  async function enterData(token) {
    renderDataPage();
    try { await refreshHealth(); if (token !== state.routeSeq) return; renderDataPage(); } catch (err) { if (token === state.routeSeq) handleActionError(err); }
  }
  async function refreshDataPage(button) {
    await withButtonBusy(button, '正在刷新…', async () => {
      try { await refreshHealth(); await refreshGraphAndDashboard(); renderDataPage(); toast('已刷新数据库状态与记录。', 'info', 2400); } catch (err) { handleActionError(err, '刷新数据失败'); }
    });
  }
  function resetClientRunState() {
    state.runCache.clear(); state.algo.results = { kruskal: null, prim: null }; state.algo.stepIndex = -1; state.algo.playing = false; if (state.algo.timer) { clearTimeout(state.algo.timer); state.algo.timer = null; }
    state.comparison.entries = null; state.overviewHighlight = null; state.history.runs = []; state.editor.selectedCityId = null; state.editor.selectedRoadId = null;
  }
  async function loadSample(kind, button) {
    const isDisconnected = kind === 'disconnected';
    const runs = state.health && state.health.counts ? state.health.counts.runs : null;
    const ok = await confirmAction({
      title: isDisconnected ? '导入非连通样例并替换当前图？' : '导入连通样例并替换当前图？',
      message: (isDisconnected
        ? '当前城市与道路将被 10 城市 / 12 道路、2 个连通分量的非连通样例替换，用于验证“不存在覆盖全市的单棵最小生成树”。'
        : '当前城市与道路将被 12 城市 / 25 道路、单连通分量的连通样例替换。') + '\n历史运行快照' + (runs === null ? '' : '（现有 ' + runs + ' 条）') + '仍会保留；只有“恢复初始演示数据”才会清空历史。',
      danger: false, confirmLabel: '导入并替换'
    });
    if (!ok) return;
    await withButtonBusy(button, '正在导入…', async () => {
      try {
        const res = await apiJson('/api/samples/load', 'POST', { kind, confirm: 'LOAD' });
        state.algo.results = { kruskal: null, prim: null }; state.comparison.entries = null; state.overviewHighlight = null; state.algo.stepIndex = -1;
        await refreshGraphAndDashboard({ health: true });
        renderDataPage(); toast(res.message, 'success', 5000);
      } catch (err) { handleActionError(err, '导入样例失败'); }
    });
  }
  async function adminReset(button) {
    const ok = await confirmAction({ title: '恢复初始演示数据？', message: '将清空全部城市、道路、历史运行与结果快照，并恢复 12 城市 / 25 道路的连通样例。\n此操作不可恢复。', danger: true, confirmLabel: '清空并恢复' });
    if (!ok) return;
    await withButtonBusy(button, '正在重置…', async () => {
      try {
        const res = await apiJson('/api/admin/reset', 'POST', { confirm: 'RESET' });
        resetClientRunState(); state.editor.view = { x: 0, y: 0, w: 1000, h: 640 }; state.editor.cityQuery = ''; state.editor.roadQuery = ''; $('citySearch').value = ''; $('roadSearch').value = '';
        await refreshGraphAndDashboard({ health: true }); renderDataPage(); toast(res.message, 'success', 5000);
      } catch (err) { handleActionError(err, '恢复初始样例失败'); }
    });
  }
  async function adminClear(button) {
    const ok = await confirmAction({ title: '清空全部数据？', message: '将永久清空所有城市、道路、历史运行、分量汇总与选中边快照。\n清空后系统仍在，但没有任何网络数据；可以再导入样例或手动添加。', danger: true, confirmLabel: '全部清空' });
    if (!ok) return;
    await withButtonBusy(button, '正在清空…', async () => {
      try {
        const res = await apiJson('/api/admin/clear', 'POST', { confirm: 'CLEAR' });
        resetClientRunState(); await refreshGraphAndDashboard({ health: true }); renderDataPage(); toast(res.message, 'success', 5000);
      } catch (err) { handleActionError(err, '清空数据失败'); }
    });
  }

  /* ---------------- Global event wiring ---------------- */
  let eventsBound = false;
  function bindGlobalEvents() {
    if (eventsBound) return; eventsBound = true;
    window.addEventListener('hashchange', () => { if (state.initialized) handleRoute(); });
    $('btnMobileMenu').addEventListener('click', () => document.body.classList.toggle('nav-open'));
    $('sidebarBackdrop').addEventListener('click', () => document.body.classList.remove('nav-open'));
    $('fatalRetry').addEventListener('click', async () => { hideFatalOverlay(); state.initialized = false; await bootstrapApp(); });
    $('heroOptimizeBtn').addEventListener('click', (evt) => quickOptimize(evt.currentTarget));

    /* confirm dialog */
    $('confirmOk').addEventListener('click', () => closeConfirmDialog(true));
    $('confirmCancel').addEventListener('click', () => closeConfirmDialog(false));
    $('confirmDialog').addEventListener('close', () => { const resolve = state.confirmResolver; state.confirmResolver = null; if (resolve) resolve($('confirmDialog').returnValue === 'confirm'); });
    document.querySelectorAll('[data-close-dialog]').forEach((btn) => btn.addEventListener('click', () => { const d = $(btn.dataset.closeDialog); if (d && d.open) d.close(); }));

    /* forms */
    $('cityForm').addEventListener('submit', submitCityForm);
    $('roadForm').addEventListener('submit', submitRoadForm);
    $('cityDialog').addEventListener('close', () => { $('cityForm').reset(); clearFormState($('cityForm'), $('cityFormError')); });
    $('roadDialog').addEventListener('close', () => { $('roadForm').reset(); clearFormState($('roadForm'), $('roadFormError')); });

    /* editor */
    $('btnAddCity').addEventListener('click', () => openCityDialog('create'));
    $('editorEmptyAdd').addEventListener('click', () => openCityDialog('create'));
    $('btnAddRoad').addEventListener('click', () => openRoadDialog('create'));
    $('btnZoomIn').addEventListener('click', () => zoomEditorCenter(0.82));
    $('btnZoomOut').addEventListener('click', () => zoomEditorCenter(1.2));
    $('btnZoomFit').addEventListener('click', fitEditorView);
    $('editorSvg').addEventListener('pointerdown', editorBackgroundPointerDown);
    $('editorSvg').addEventListener('wheel', editorWheel, { passive: false });
    window.addEventListener('pointermove', editorPointerMove);
    window.addEventListener('pointerup', editorPointerUp);
    window.addEventListener('pointercancel', editorPointerUp);
    $('citySearch').addEventListener('input', (evt) => { state.editor.cityQuery = evt.target.value; renderCityTable(); });
    $('roadSearch').addEventListener('input', (evt) => { state.editor.roadQuery = evt.target.value; renderRoadTable(); });

    /* algorithm */
    document.querySelectorAll('#algoSegmented .segment').forEach((b) => b.addEventListener('click', () => switchAlgorithm(b.dataset.algorithm)));
    $('algoStartSelect').addEventListener('change', (evt) => { state.algo.startCityId = evt.target.value ? Number(evt.target.value) : null; });
    $('algoSpeedSelect').addEventListener('change', (evt) => { state.algo.speedMs = Number(evt.target.value) || 850; if (state.algo.playing) scheduleAlgoTick(); });
    $('btnRunAlgorithm').addEventListener('click', (evt) => runAlgorithmOptimization(evt.currentTarget));
    $('btnAlgoPlay').addEventListener('click', toggleAlgoPlayback);
    $('btnAlgoNext').addEventListener('click', stepAlgorithmNext);
    $('btnAlgoPrev').addEventListener('click', stepAlgorithmPrev);
    $('btnAlgoReset').addEventListener('click', resetAlgorithmPlayback);

    /* comparison */
    $('compareStartSelect').addEventListener('change', (evt) => { state.comparison.startCityId = evt.target.value ? Number(evt.target.value) : null; });
    $('btnRunComparison').addEventListener('click', (evt) => runComparison(evt.currentTarget));

    /* history */
    document.querySelectorAll('#historyFilters .filter-chip').forEach((b) => b.addEventListener('click', () => { state.history.filter = b.dataset.filter || 'all'; renderHistory(); }));
    $('btnRefreshHistory').addEventListener('click', async (evt) => { await withButtonBusy(evt.currentTarget, '正在刷新…', async () => { await loadHistory(state.routeSeq); toast('历史方案已刷新。', 'info', 2000); }); });

    /* data */
    document.querySelectorAll('.load-sample-btn').forEach((b) => b.addEventListener('click', () => loadSample(b.dataset.kind, b)));
    $('btnAdminReset').addEventListener('click', (evt) => adminReset(evt.currentTarget));
    $('btnAdminClear').addEventListener('click', (evt) => adminClear(evt.currentTarget));
    $('btnRefreshData').addEventListener('click', (evt) => refreshDataPage(evt.currentTarget));
  }

  function init() {
    bindGlobalEvents();
    bootstrapApp();
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init, { once: true }); else init();
})();
