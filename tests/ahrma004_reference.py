"""Offline Build 004 wire examples. No hardware/network access."""
from struct import Struct, pack
from zlib import crc32

HEADER = Struct('<BBQIH')
RECORD = Struct('<I6sBBbBBB')
MAX = 532

def encode(raw):
    dst = bytearray([0])
    mark = 0
    for b in raw:
        if b:
            dst.append(b)
        if not b or len(dst)-mark == 255:
            dst[mark] = len(dst)-mark
            mark = len(dst)
            dst.append(0)
    dst[mark] = len(dst)-mark
    return bytes(dst) + b'\0'

def decode(block):
    if not block or len(block)>555 or 0 in block:
        raise ValueError('frame')
    out = bytearray()
    i = 0
    while i < len(block):
        n = block[i]
        if i+n > len(block):
            raise ValueError('COBS')
        out.extend(block[i+1:i+n])
        i += n
        if n < 255 and i < len(block):
            out.append(0)
    return bytes(out)

def frame(kind, session, seq, payload):
    if not session or len(payload)>MAX:
        raise ValueError('bounds')
    body = HEADER.pack(1,kind,session,seq,len(payload)) + payload
    return encode(body + pack('<I',crc32(body)))

def parse(wire):
    if wire[-1:] != b'\0':
        raise ValueError('delimiter')
    raw = decode(wire[:-1])
    if not 20 <= len(raw) <= 552 or raw[-4:] != pack('<I',crc32(raw[:-4])):
        raise ValueError('length or CRC')
    ver,kind,session,seq,n = HEADER.unpack_from(raw)
    if ver!=1 or not session or n!=len(raw)-20:
        raise ValueError('header')
    p = raw[16:-4]
    if kind == 0x10:
        if n<16:
            raise ValueError('metadata')
        t,addr,at,et,rssi,flags,a,b = RECORD.unpack_from(p)
        if a>31 or b>31 or n!=16+a+b or flags & ~3 or bool(flags&1)!=bool(b):
            raise ValueError('advertisement')
    return kind,session,seq,p

def reject(w):
    try:
        parse(w)
    except ValueError:
        return
    raise AssertionError('accepted invalid input')

if __name__ == '__main__':
    assert crc32(b'123456789') == 0xcbf43926
    mac = bytes.fromhex('a0e6f8010203')
    md = bytes.fromhex('2d030000fe05')
    adv = bytes.fromhex('0201060309414807ff') + md
    rsp = bytes.fromhex('0dff') + md + mac
    p = RECORD.pack(1000, mac, 0, 0, -61, 3, len(adv), len(rsp)) + adv + rsp
    w = frame(16,1,7,p)
    assert parse(w)==(16,1,7,p)
    for i in range(len(w)):
        reject(w[:i])
        for bit in range(8):
            reject(w[:i]+bytes([w[i]^(1<<bit)])+w[i+1:])
    reject(frame(16,1,7,p[:-1]))
    for n in range(MAX+1):
        for byte in (0,255):
            d = bytes([byte])*n
            wire = frame(0x7e,1,0xffffffff,d)
            assert len(wire)<=556 and parse(wire)[3]==d
    print('ADV',len(w),w.hex())
    print('OK',len(w)*8,'bit flips,',len(w),'truncations,',2*(MAX+1),'transport roundtrips')
