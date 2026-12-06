"""Integration checks through the real HTTP API and C++ worker; uses temporary DB."""
import contextlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import urllib.error
import urllib.request

ROOT = Path(__file__).resolve().parent.parent


class StudioTests(unittest.TestCase):
    @contextlib.contextmanager
    def server(self, path):
        with tempfile.TemporaryFile() as stderr:
            p = subprocess.Popen([sys.executable, str(ROOT / 'studio/server.py'), '--port', '0', '--database', str(path), '--binary', str(ROOT / 'minidb')], stdout=subprocess.PIPE, stderr=stderr, text=True)
            try:
                line = p.stdout.readline().strip()
                self.assertTrue(line.startswith('MiniDB Studio: http://'), line)
                self.url = line.split(': ', 1)[1]
                yield
            finally:
                p.terminate()
                try:
                    p.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    p.kill(); p.wait()
                p.stdout.close()

    def api(self, path, payload=None, headers=None, status=200):
        data = None if payload is None else json.dumps(payload).encode()
        request = urllib.request.Request(self.url + path, data=data, headers={**({'Content-Type': 'application/json'} if data is not None else {}), **(headers or {})})
        try:
            with urllib.request.urlopen(request, timeout=20) as r:
                self.assertEqual(r.status, status)
                return json.load(r)
        except urllib.error.HTTPError as e:
            self.assertEqual(e.code, status)
            return json.load(e)

    def query(self, sql, status=200):
        return self.api('/api/query', {'sql': sql}, status=status)

    def test_http_and_persistence(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / 'studio.db'
            with self.server(path):
                with self.subTest('web assets'):
                    for route in ['/', '/app.js', '/style.css']:
                        with urllib.request.urlopen(self.url + route, timeout=5) as r:
                            self.assertEqual(r.status, 200); self.assertGreater(len(r.read()), 100)
                with self.subTest('initial demo catalog'):
                    tables = self.api('/api/schema')['tables']
                    self.assertEqual([(t['name'], t['rows']) for t in tables], [('courses', 2), ('students', 12)])
                    self.assertTrue(tables[1]['columns'][0]['primaryKey'])
                with self.subTest('indexed read'):
                    r = self.query('SELECT * FROM students WHERE id = 2;')
                    self.assertEqual(r['rows'], [['2','Priya','20','AI']]); self.assertEqual(r['accessMethod'], 'HASH INDEX')
                    self.assertEqual((r['rowCount'], r['rowsScanned'], r['indexProbes']), (1,1,1))
                    self.assertGreaterEqual(r['executionMs'], 0); self.assertEqual(r['saveMs'], 0)
                with self.subTest('missing indexed row'):
                    r = self.query('SELECT * FROM students WHERE id = 999;')
                    self.assertEqual((r['rowCount'],r['rowsScanned'],r['indexProbes']), (0,0,1)); self.assertEqual(len(r['columns']),4)
                with self.subTest('full scan'):
                    r = self.query("SELECT *\nFROM students\nWHERE department = 'AI';")
                    self.assertEqual((r['rowCount'],r['rowsScanned'],r['indexProbes']), (4,12,0)); self.assertEqual(r['accessMethod'], 'FULL SCAN')
                with self.subTest('explain does not execute or mutate'):
                    snapshot = path.read_bytes(); r = self.query('EXPLAIN SELECT * FROM students WHERE id = 2;')
                    self.assertTrue(r['explained']); self.assertFalse(r['changed']); self.assertEqual((r['rowsScanned'],r['indexProbes']), (0,0)); self.assertEqual(r['rows'],[])
                    self.assertEqual(r['accessMethod'],'HASH INDEX'); self.assertEqual(path.read_bytes(),snapshot)
                    self.assertFalse(self.query('EXPLAIN DELETE FROM students WHERE id = 2;', 400)['ok'])
                    self.assertEqual(path.read_bytes(),snapshot)
                with self.subTest('create and insert quote, UTF8, tabs, newline, int64'):
                    self.assertTrue(self.query('CREATE TABLE demo (id INT PRIMARY KEY, name TEXT);')['changed'])
                    self.assertTrue(self.query("INSERT INTO demo VALUES (9223372036854775807, 'O''Brien\t\n\"é\"');")['changed'])
                    r = self.query('SELECT * FROM demo;'); self.assertEqual(r['rows'], [['9223372036854775807', 'O\'Brien\t\n"é"']])
                with self.subTest('reject invalid input, no mutation'):
                    snapshot = path.read_bytes()
                    for sql in ["INSERT INTO demo VALUES (9223372036854775807, 'dup');",'SELECT * FROM missing;', 'DELETE FROM demo;', 'UPDATE demo SET id = 8 WHERE id = 9223372036854775807;', 'CREATE TABLE invalid (id TEXT);', 'SELECT * FROM demo; DELETE FROM demo WHERE id = 1;', 'EXIT;']:
                        self.assertFalse(self.query(sql,400)['ok'])
                    self.assertEqual(path.read_bytes(),snapshot)
                with self.subTest('update and delete counts'):
                    r = self.query("UPDATE students SET name = 'Updated' WHERE id = 2;"); self.assertTrue(r['changed']); self.assertEqual(r['rowCount'],1)
                    self.assertEqual(self.query('SELECT * FROM students WHERE id = 2;')['rows'][0][1], 'Updated')
                    r = self.query('DELETE FROM students WHERE id = 1;'); self.assertEqual(r['rowCount'],1)
                    self.assertEqual(self.query('SELECT * FROM students WHERE id = 12;')['rows'][0][1], 'Dev')
                with self.subTest('metadata queries'):
                    self.assertEqual(self.query('DESCRIBE demo;')['rows'],[['id','INT','YES'],['name','TEXT','NO']])
                    self.assertEqual(self.query('SHOW TABLES;')['rowCount'],3)
                with self.subTest('benchmark batches'):
                    r = self.api('/api/benchmark', {})['results']; self.assertEqual([v['rows'] for v in r],[1000,10000,100000])
                    for v in r:
                        self.assertEqual(v['lookups'],2000); self.assertGreater(v['linearMs'],0); self.assertGreater(v['indexedMs'],0)
                with self.subTest('local-only request validation'):
                    self.assertFalse(self.api('/api/schema',headers={'Host':'external.test'},status=403)['ok'])
                    self.assertFalse(self.api('/api/query',{'sql':'SELECT * FROM students;'},headers={'Origin':'https://external.test'},status=403)['ok'])
                    self.assertFalse(self.api('/api/query',{'sql':' '},status=400)['ok'])
                    self.assertFalse(self.api('/api/query',{'sql':7},status=400)['ok'])
                    self.assertFalse(self.api('/api/query',{'sql':'a'*16385},status=400)['ok'])
                    self.assertFalse(self.api('/studio/server.py',status=404)['ok'])
            with self.server(path):
                with self.subTest('restart persistence'):
                    self.assertEqual(self.query('SELECT * FROM students WHERE id = 1;')['rowCount'],0)
                    self.assertEqual(self.query('SELECT * FROM students WHERE id = 2;')['rows'][0][1],'Updated')
                    self.assertEqual(self.query('SELECT * FROM demo;')['rows'][0][0],'9223372036854775807')


if __name__ == '__main__':
    unittest.main(verbosity=2)
