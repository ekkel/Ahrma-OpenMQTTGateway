"""Gateway 3 lab checks. No uploader, server or automatic network activity."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

ID = 'AHRMA-G3-U5-015-34865D221BF0'
RETURN_SHA = '46df239e3278b61bd16cdf8745d7924176004ab78e206aa674019520937ebfa8'
RETURN_SIZE = 1747664
RETURN_TO = 'OMG-v1.9.1'
LAYOUT = '96dbd24e2ff5f91c588439b6e87d36bc6e7e7e53c3fe511bc77f04d01c22a434'
PINS = [35, 34, 36, 39, 4, 32, 33] * 2
TOPIC = 'epicdrive/AHRMA-01B0F/U5toMQTT/listen015'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check_return(data):
    require(len(data) == RETURN_SIZE and hashlib.sha256(data).hexdigest() == RETURN_SHA,
            'Wrong OpenMQTTGateway v1.9.1 application')


def image(data, commit):
    require(re.fullmatch('[a-f0-9]{40}', commit), 'Missing commit')
    require(320 <= len(data) <= 0x640000 and data[0] == 0xe9 and
            data[3] >> 4 == 4 and data[12:14] == bytes(2) and data[23] == 1
            and data[32:36] == bytes.fromhex('3254cdab'), 'Wrong ESP32 app header')
    require(bytes.fromhex(RETURN_SHA) in data and ID.encode()+bytes(1) in data and b'/listen015' in data and
            b'/u6-update' not in data and b'ROLLBACK-TEST-011' not in data,
            'Wrong application')
    require(data[176:208] != bytes(32) and hashlib.sha256(data[:-32]).digest() == data[-32:],
            'Bad application hash')
    return dict(build=ID, commit=commit, size=len(data), sha256=hashlib.sha256(data).hexdigest(),
                elf=data[176:208].hex(), layout=LAYOUT, application_only=True,
                return_to=RETURN_TO, return_sha256=RETURN_SHA, return_size=RETURN_SIZE)


def check_report(d):
    require(set(d)=={'build','return_to','return_slot','uptime_ms','early','rows'} and d['build']==ID
            and d['return_to']==RETURN_TO,
            'Unexpected device report')
    require(type(d['return_slot']) is int and d['return_slot'] in (0,1)
            and type(d['uptime_ms']) is int and 0 <= d['uptime_ms'] < 900000, 'Report timing or slot')
    e=d['early']
    require(isinstance(e,dict) and set(e)=={'start_ms','ms','u5_reset','samples','pins'}
            and all(type(e[k]) is int and 0<=e[k]<2**32 for k in set(e)-{'pins'})
            and 5000<=e['ms']<=6000 and e['samples']>0 and isinstance(e['pins'],list)
            and len(e['pins'])==7, 'Invalid startup')
    for pin,r in zip(PINS,e['pins']):
        require(isinstance(r,dict) and set(r)=={'gpio','high','changes','first_change_sample'}
                and all(type(v) is int and v>=0 for v in r.values()) and r['gpio']==pin,
                'Invalid startup pin')
        h,c,f,n=r['high'],r['changes'],r['first_change_sample'],e['samples']
        require(c<=2*min(h,n-h) and ((c==0 and f==0 and h in (0,n))
                or (c>0 and 2<=f<=n-c+1)), 'Invalid startup levels')
    rows=d['rows']
    require(isinstance(rows,list) and len(rows)==len(PINS), 'Need all fourteen windows')
    numbers={'rst','boot','download','window','gpio','ms','bytes','version_frames','sensor_frames','ah_text',
             'manufacturer_text','uart_events','samples','high','changes',
             'version_14','bad_sums','max_gap_ms'}
    for n,r in enumerate(rows):
        require(set(r)==numbers|{'last','state'} and r['state']=='sample' and
                all(type(r[k]) is int and 0<=r[k]<2**32 for k in numbers), 'Invalid row')
        require(max(6*r['rst'],7*r['boot'],20*r['download'])<=r['bytes'], 'Invalid markers')
        require(r['window']==n+1 and r['gpio']==PINS[n] and r['last'] is (n==len(PINS)-1)
                and 30000<=r['ms']<=35000, 'Invalid measurement order')
        require(0 < r['samples'] and r['high']<=r['samples'] and
                r['changes']<r['samples'] and
                r['changes']<=2*min(r['high'],r['samples']-r['high']) and
                r['version_14']<=r['version_frames'] and r['max_gap_ms']<=r['ms'] and
                (r['bytes'] or r['max_gap_ms']==r['ms']), 'Invalid signal counters')
        require(r['version_frames']*8+r['sensor_frames']*16 <= r['bytes']
                and (r['ah_text']+r['manufacturer_text'])*19 <= r['bytes'], 'Inconsistent counters')
    require(d['uptime_ms'] >= (len(PINS)-1)*250+sum(r['ms'] for r in rows), 'Incomplete runtime')
    require(e['start_ms']+e['ms']<=d['uptime_ms'], 'Startup timing')
    half=len(PINS)//2
    valid=all(not r['uart_events'] and r['version_14']>0 for r in rows[::half])
    pairs=list(zip(rows[1:half],rows[half+1:]))
    return dict(reference_ok=valid, u5_reset=e['u5_reset'],
                early_changes=[r['gpio'] for r in e['pins'] if r['changes']],
                rom_markers=[(r['window'],r['gpio'],r['rst'],r['boot'],r['download'])
                             for r in rows if r['rst'] or r['boot'] or r['download']],
                candidates=[a['gpio'] for a,b in pairs if valid and
                            all(r['ah_text']>=2 and r['manufacturer_text']>=2 and
                                not r['uart_events'] for r in (a,b))],
                repeated_activity=[a['gpio'] for a,b in pairs if
                                   all(r['changes'] or r['bytes'] for r in (a,b))],
                uart_events=sum(r['uart_events'] for r in rows),
                bad_sums=sum(r['bad_sums'] for r in rows))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest='mode',required=True)
    for name in ('image','verify','report'):
        cmd=sub.add_parser(name)
        cmd.add_argument('path',type=Path)
        if name!='report':
            cmd.add_argument('--commit',required=True)
        if name=='verify':
            cmd.add_argument('--sha256',required=True)
        if name=='report':
            cmd.add_argument('--publish',action='store_true')
    sub.add_parser('reference').add_argument('path',type=Path)
    args=parser.parse_args()
    root=args.path
    if args.mode=='reference':
        check_return(root.read_bytes())
        print(RETURN_TO, RETURN_SHA)
        return
    if args.mode=='report':
        d=json.loads(root.read_text())
        result=check_report(d)
        print(json.dumps(result))
        if args.publish:
            # Operator-managed mosquitto_pub config. No credentials in arguments.
            subprocess.run(['mosquitto_pub','-h','192.168.50.40','-p','1883','-q','1',
                            '-t',TOPIC,'-s'],input=json.dumps(d).encode(),timeout=10,check=True)
        return
    m=image((root/'firmware.bin').read_bytes(),args.commit)
    manifest=root/'manifest.json'
    if args.mode=='image':
        elf=(root/'firmware.elf').read_bytes()
        require(hashlib.sha256(elf).hexdigest()==m['elf'] and b'__wrap_nvs_flash_init' in elf,
                'Wrong ELF or missing guard')
        require(hashlib.sha256((root/'partitions.bin').read_bytes()).hexdigest()==LAYOUT,
                'Unexpected layout')
        manifest.write_text(json.dumps(m,indent=2)+'\n')
    else:
        require(json.loads(manifest.read_text())==m and m['sha256']==args.sha256, 'Artifact mismatch')
    print(json.dumps(m))


if __name__=='__main__':
    main()
