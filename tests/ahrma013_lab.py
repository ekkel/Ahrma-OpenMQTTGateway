"""Offline fixtures only. No OTA, MQTT or device access."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
import ahrma013_lab as lab


def fixture():
    return dict(build=lab.ID, return_to=lab.RETURN_TO, uptime_ms=440000, return_slot=0,
                early=dict(start_ms=500,ms=5000,u5_reset=3,samples=4200,
                           pins=[dict(gpio=g,high=0,changes=0,first_change_sample=0)
                                 for g in lab.PINS[:7]]),
                rows=[dict(rst=0,boot=0,download=0,window=i+1,state='sample',gpio=g,ms=30000,bytes=512,
                           version_frames=int(g==35),sensor_frames=0,ah_text=2*int(g==34),
                           manufacturer_text=2*int(g==34),uart_events=0,last=i==13,
                           version_14=int(g==35),bad_sums=0,samples=14000,high=12000,
                           changes=30,max_gap_ms=200)
                      for i,g in enumerate(lab.PINS)])


def fake(marker=lab.ID, digest=lab.RETURN_SHA):
    data=bytearray(512)
    data[0]=0xe9
    data[3]=0x40
    data[23]=1
    data[32:36]=bytes.fromhex('3254cdab')
    data[176:208]=bytes(range(32))
    data.extend(bytes.fromhex(digest))
    data.extend(marker.encode()+b'\0/listen015\0')
    return bytes(data)+hashlib.sha256(data).digest()


class Lab(unittest.TestCase):
    def test_startup(self):
        d=fixture()
        pin=d['early']['pins'][1]
        pin.update(high=4199,changes=1,first_change_sample=2)
        d['rows'][1].update(rst=1,boot=1)
        result=lab.check_report(d)
        self.assertEqual(result['early_changes'],[34])
        self.assertEqual(result['rom_markers'],[(2,34,1,1,0)])
        pin['first_change_sample']=0
        with self.assertRaises(ValueError):
            lab.check_report(d)
        with self.assertRaises(ValueError):
            lab.check_report(dict(fixture(),early=None))

    def test_return_identity(self):
        for slot in (0, 1):
            self.assertTrue(lab.check_report(dict(fixture(), return_slot=slot))['reference_ok'])
        for target in ('WiFi-2.2', 'OMG-v1.9.0', ''):
            with self.assertRaises(ValueError):
                lab.check_report(dict(fixture(), return_to=target))

    def test_timeout(self):
        self.assertTrue(lab.check_report(dict(fixture(), uptime_ms=899999))['reference_ok'])
        with self.assertRaises(ValueError):
            lab.check_report(dict(fixture(), uptime_ms=900000))

    def test_wrong_reference(self):
        for data in (b'', bytes(lab.RETURN_SIZE), bytes(lab.RETURN_SIZE+1)):
            with self.assertRaises(ValueError):
                lab.check_return(data)

    def test_reference(self):
        d=fixture()
        self.assertEqual(lab.check_report(d)['candidates'],[34])
        d['rows'][7]['version_14']=0
        self.assertFalse(lab.check_report(d)['reference_ok'])
        self.assertEqual(lab.check_report(d)['candidates'],[])

    def test_repeated_text_only(self):
        for field,value in [('ah_text',0),('manufacturer_text',1),('uart_events',1)]:
            d=fixture()
            d['rows'][8][field]=value
            self.assertEqual(lab.check_report(d)['candidates'],[])

    def test_levels(self):
        for k,v in [('samples',0),('high',14001),('changes',4001),('max_gap_ms',30001),
                    ('version_14',2)]:
            d=fixture()
            d['rows'][0][k]=v
            with self.assertRaises(ValueError):
                lab.check_report(d)

    def test_silent_and_noisy(self):
        d=fixture()
        d['rows'][4].update(bytes=0,changes=0,high=0,max_gap_ms=30000)
        d['rows'][8].update(uart_events=1,bad_sums=2)
        result=lab.check_report(d)
        self.assertNotIn(4,result['repeated_activity'])
        self.assertIn(34,result['repeated_activity'])
        self.assertEqual(result['candidates'],[])
        self.assertEqual(result['bad_sums'],2)
        self.assertEqual(result['uart_events'],1)

    def test_malformed(self):
        for field,value in [('window',2),('bytes',-1),('gpio',16),('ms',2),
                            ('raw','forbidden'),('state','read_error'),('last',True)]:
            d=fixture()
            d['rows'][0][field]=value
            with self.assertRaises(ValueError):
                lab.check_report(d)

    def test_target(self):
        for field,value in [('build','other'),('return_slot',2),('uptime_ms',10),
                            ('rows',fixture()['rows'][:-1])]:
            with self.assertRaises(ValueError):
                lab.check_report(dict(fixture(),**{field:value}))

    def test_image(self):
        data=fake()
        self.assertEqual(lab.image(data,'a'*40)['size'],len(data))
        for bad in [data[:-1],fake('other'),fake(digest='00'*32),fake(lab.ID+'-other'),bytes(320)]:
            with self.assertRaises(ValueError):
                lab.image(bad,'a'*40)

    def test_offline(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/'report.json'
            p.write_text(json.dumps(fixture()))
            with patch.object(sys,'argv',['lab','report',str(p)]), patch.object(lab.subprocess,'run') as run:
                lab.main()
                run.assert_not_called()


if __name__=='__main__':
    unittest.main()
