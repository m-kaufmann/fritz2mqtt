from pathlib import Path
import asyncio
import importlib.util
import json
import tempfile
import unittest
from unittest.mock import patch

root=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('observer',root/'tools/observe_gateway.py')
o=importlib.util.module_from_spec(spec);spec.loader.exec_module(o)

class ObserverTest(unittest.IsolatedAsyncioTestCase):
    def test_rotation_and_redaction(self):
        with tempfile.TemporaryDirectory() as path:
            sink=o.Sink(path,1024,3)
            for n in range(90): sink.write('test',n=n,data={'csrf':'private','nested':{'password':'secret','ok':n}},line='sid=abcd')
            sink.close();files=list(Path(path).glob('*.jsonl'))
            self.assertEqual(len(files),3)
            self.assertLessEqual(sum(f.stat().st_size for f in files),3072)
            for f in files:
                self.assertEqual(f.stat().st_mode & 0o777,0o600)
                for line in f.read_text().splitlines():
                    row=json.loads(line);self.assertNotIn('private',line);self.assertNotIn('secret',line)
                    self.assertNotIn('abcd',line);self.assertIn('utc',row);self.assertIn('monotonic_ns',row)
            resumed=o.Sink(path,1024,3);resumed.write('resume');resumed.close()
            self.assertLessEqual(sum(f.stat().st_size for f in Path(path).glob('*.jsonl')),3072)
    def test_smaller_limits_on_restart(self):
        with tempfile.TemporaryDirectory() as path:
            sink=o.Sink(path,4096,6)
            for i in range(300): sink.write('entry',message='x'*300)
            sink.close()
            sink=o.Sink(path,1024,2);sink.write('resumed');sink.close()
            files=list(Path(path).glob('*.jsonl'))
            self.assertLessEqual(len(files),2)
            self.assertLessEqual(sum(f.stat().st_size for f in files),2048)
    def test_symlink_refused(self):
        with tempfile.TemporaryDirectory() as path:
            target=Path(path)/'unrelated';target.write_text('preserve')
            (Path(path)/'observer.jsonl').symlink_to(target)
            with self.assertRaises(ValueError): o.Sink(path,1024,2)
            self.assertEqual(target.read_text(),'preserve')
    def test_large_record(self):
        with tempfile.TemporaryDirectory() as path:
            sink=o.Sink(path,1024,1);sink.write('huge',text='x'*100000);sink.close()
            row=json.loads((Path(path)/'observer.jsonl').read_text())
            self.assertEqual(row['kind'],'record_truncated')
    async def test_timeout_does_not_stop_other_probe(self):
        with tempfile.TemporaryDirectory() as path:
            sink=o.Sink(path,10240,2);stop=asyncio.Event()
            async def slow(): await asyncio.sleep(.2);return {'ok':False}
            async def fast(): return {'ok':True}
            tasks=[asyncio.create_task(o.periodic(stop,sink,'slow',.01,slow)),
                   asyncio.create_task(o.periodic(stop,sink,'fast',.01,fast))]
            await asyncio.sleep(.15);stop.set();await asyncio.gather(*tasks);sink.close()
            rows=[json.loads(l) for l in (Path(path)/'observer.jsonl').read_text().splitlines()]
            self.assertGreaterEqual(sum(r['kind']=='fast' for r in rows),2)
    async def test_http_and_secret_filter(self):
        async def fake(*args,**kwargs):
            self.assertNotIn('--location',args)
            self.assertIn('--interface',args)
            self.assertIn('http://127.0.0.1/gateway/api/status',args)
            return 0,b'{"csrf":"secret","uptime":12}\n__METRICS__200 0.01 0.02 0.03',''
        with patch.object(o,'command',fake):
            r=await o.http_probe('127.0.0.1','status','en0')
        self.assertTrue(r['ok']);self.assertEqual(r['data'],{'uptime':12})
        with self.assertRaises(ValueError): await o.http_probe('127.0.0.1','target')
    async def test_process_timeout_is_killed(self):
        with self.assertRaises(asyncio.TimeoutError):
            await o.command('/bin/sleep','2',timeout=.05)

if __name__=='__main__': unittest.main()
