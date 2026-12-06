'use strict';
const $ = id => document.getElementById(id);
const examples = [
  ['All students', 'SELECT * FROM students;'],
  ['Primary-key lookup', 'SELECT * FROM students WHERE id = 2;'],
  ['Non-key filter', "SELECT * FROM students WHERE department = 'AI';"],
  ['Explain indexed lookup', 'EXPLAIN SELECT * FROM students WHERE id = 2;'],
  ['Table schema', 'DESCRIBE students;'],
  ['Create a table', 'CREATE TABLE employees (id INT PRIMARY KEY, name TEXT, salary INT);'],
  ['Insert a record', "INSERT INTO employees VALUES (1, 'Alex', 65000);"],
  ['Update a record', 'UPDATE employees SET salary = 70000 WHERE id = 1;'],
  ['Delete a record', 'DELETE FROM employees WHERE id = 1;']
];
let lastResult = null, busy = false;
function el(tag, text, className) {
  const node = document.createElement(tag);
  if (text !== undefined) node.textContent = text;
  if (className) node.className = className;
  return node;
}
function notice(text, kind = '') { $('notice').textContent = text; $('notice').className = 'notice ' + kind; }
function connected(ok) { $('connection').textContent = ok ? 'Engine connected' : 'Engine unavailable'; $('status-dot').className = 'dot ' + (ok ? 'online' : 'offline'); }
async function request(path, payload) {
  const response = await fetch(path, payload === undefined ? {} : {method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(payload)});
  const data = await response.json();
  if (!response.ok || !data.ok) throw new Error(data.error || 'Request failed');
  return data;
}
function loadQuery(sql) { $('query').value = sql; $('query').focus(); }
for (const [label, sql] of examples) {
  const btn = el('button', label, 'example'); btn.addEventListener('click', () => loadQuery(sql)); $('examples').append(btn);
}
async function schema() {
  try {
    const data = await request('/api/schema'); connected(true); $('schema').replaceChildren();
    if (!data.tables.length) $('schema').append(el('p', 'No tables yet.', 'muted'));
    for (const t of data.tables) {
      const group = el('div', undefined, 'schema-table');
      const btn = el('button', undefined, 'schema-button');
      btn.append(el('span', '▦'), el('span', t.name), el('span', String(t.rows), 'rows'));
      btn.addEventListener('click', () => loadQuery(`SELECT * FROM ${t.name};`));
      group.append(btn); const cols = el('div', undefined, 'columns');
      for (const c of t.columns) {
        const col = el('div', undefined, 'column'); col.append(el('span', c.primaryKey ? '◆' : '·', c.primaryKey ? 'key' : ''), el('span', c.name), el('span', c.type)); cols.append(col);
      }
      group.append(cols); $('schema').append(group);
    }
  } catch (err) { connected(false); notice(err.message, 'error'); }
}
function ms(n) { return n.toFixed(3) + ' ms'; }
function resetMetrics() {
  for (const key of ['execution','row-count','scanned','method']) $(key).textContent = '—';
  $('table-count').textContent = 'Awaiting query'; $('probes').textContent = 'Awaiting query'; $('save-time').textContent = 'Snapshot write: —';
  $('result-count').textContent = 'No result'; $('results').replaceChildren(el('div', 'No result to display.', 'empty')); $('plan').replaceChildren(el('div', 'No execution plan available.', 'empty'));
  $('export').disabled = true; lastResult = null;
}
function displayResult(d) {
  lastResult = d; $('execution').textContent = ms(d.executionMs);
  $('row-count').textContent = d.explained ? '—' : d.rowCount.toLocaleString();
  $('scanned').textContent = d.accessMethod && !d.explained ? d.rowsScanned.toLocaleString() : '—';
  $('method').textContent = d.accessMethod || '—';
  $('table-count').textContent = d.table ? `${d.tableRows.toLocaleString()} rows before query` : d.statement || 'Statement';
  $('probes').textContent = d.accessMethod && !d.explained ? `${d.indexProbes} index probe(s)` : d.explained ? 'Plan only; not executed' : 'Not applicable';
  $('save-time').textContent = 'Snapshot write: ' + (d.changed ? ms(d.saveMs) : 'not needed');
  $('results').replaceChildren(); $('plan').replaceChildren();
  $('result-count').textContent = d.explained ? 'Plan only' : d.columns.length ? `${d.rowCount.toLocaleString()} row(s)` : 'Statement result';
  if (d.columns.length) {
    const table = el('table'), head = el('thead'), hr = el('tr');
    for (const c of d.columns) hr.append(el('th', c)); head.append(hr); table.append(head);
    const body = el('tbody');
    for (const row of d.rows) { const tr = el('tr'); for (const v of row) tr.append(el('td', v)); body.append(tr); }
    table.append(body); $('results').append(table);
    if (!d.rows.length) $('results').append(el('div', 'No matching records.', 'empty'));
    if (d.truncated) $('results').append(el('div', 'Showing the first 500 rows. Total count reflects all matches.', 'empty'));
  } else $('results').append(el('div', d.explained ? 'EXPLAIN does not execute the query.' : d.message.trim() || 'Statement completed.', 'empty'));
  $('export').disabled = !d.columns.length;
  if (d.accessMethod) {
    const node = (caption, title, extra) => { const n = el('div', undefined, 'plan-node ' + (extra || '')); n.append(el('span', caption), el('strong', title)); return n; };
    $('plan').append(node('Statement', d.explained ? 'SELECT (plan only)' : d.statement), el('div','↓','plan-arrow'), node('Access path', d.accessMethod, 'access'), el('div','↓','plan-arrow'), node('Table', d.table), el('p', d.reason, 'plan-description'));
  } else $('plan').append(el('div', 'Access-path statistics apply to SELECT, UPDATE and DELETE. Use EXPLAIN SELECT to inspect the planned path.', 'empty'));
  notice(d.explained ? 'Plan generated without executing the SELECT.' : d.message.trim() || 'Query completed.', 'good');
}
function setBusy(value) { busy = value; for (const id of ['run','explain','benchmark','refresh']) $(id).disabled = value; }
async function run(explain = false) {
  if (busy) return;
  let sql = $('query').value.trim();
  if (!sql) { notice('Enter a SQL-like statement.', 'error'); return; }
  if (explain && !/^EXPLAIN\b/i.test(sql)) sql = 'EXPLAIN ' + sql;
  setBusy(true); notice('Running…'); resetMetrics();
  try { const d = await request('/api/query', {sql}); connected(true); displayResult(d); if (d.changed) await schema(); }
  catch (err) { notice(err.message, 'error'); }
  finally { setBusy(false); }
}
$('run').addEventListener('click', () => run()); $('explain').addEventListener('click', () => run(true));
$('clear').addEventListener('click', () => { $('query').value = ''; $('query').focus(); });
$('refresh').addEventListener('click', schema);
$('query').addEventListener('keydown', e => { if ((e.metaKey || e.ctrlKey) && e.key === 'Enter') { e.preventDefault(); run(); } });
$('export').addEventListener('click', () => {
  if (!lastResult || !lastResult.columns.length) return;
  // Neutralize spreadsheet formula prefixes in text fields, preserve ordinary numeric values.
  const quote = v => { let s = String(v); if (/^[\t\r\n]|^\s*[=+@-]/.test(s) && !/^-?\d+$/.test(s)) s = "'" + s; return '"' + s.replaceAll('"', '""') + '"'; };
  const csv = [lastResult.columns, ...lastResult.rows].map(row => row.map(quote).join(',')).join('\r\n');
  const url = URL.createObjectURL(new Blob([csv], {type: 'text/csv;charset=utf-8'}));
  const a = el('a'); a.href = url; a.download = lastResult.truncated ? 'minidb-first-500.csv' : 'minidb-results.csv'; document.body.append(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(url),1000);
});
$('benchmark').addEventListener('click', async () => {
  if (busy) return; setBusy(true); $('bench-results').replaceChildren(el('div','Measuring on the C++ engine…','empty'));
  try {
    const d = await request('/api/benchmark', {}); $('bench-results').replaceChildren();
    for (const r of d.results) {
      const row = el('div', undefined, 'bench-row'); const head = el('div', undefined, 'bench-head');
      head.append(el('strong', r.rows.toLocaleString() + ' rows'), el('strong', r.speedup.toFixed(1) + '× faster indexed')); row.append(head);
      const max = Math.max(r.linearMs, r.indexedMs, Number.EPSILON);
      for (const [label, value, cls] of [['Linear scan',r.linearMs,'linear'],['Hash index',r.indexedMs,'indexed']]) {
        const line = el('div',undefined,'bar-line'), track = el('div',undefined,'bar-track'), bar = el('div',undefined,'bar ' + cls);
        bar.style.width = (value/max*100) + '%'; track.append(bar); line.append(el('span',label),track,el('span',ms(value),'bar-value')); row.append(line);
      }
      $('bench-results').append(row);
    }
    $('bench-results').append(el('p','In-memory lookup batches only; each pair is scaled to its larger time. Excludes parsing, persistence and HTTP. Timings vary by machine.','muted small'));
  } catch (err) { $('bench-results').replaceChildren(el('div',err.message,'empty')); }
  finally { setBusy(false); }
});
schema().then(() => { if ($('connection').textContent === 'Engine connected') run(); });
