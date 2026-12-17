// Host-side future CI test. No Arduino or hardware dependencies.
#include "../shared/ahrma/ScannerV1.h"
#include <cassert>
#include <initializer_list>

using namespace ahrma::v1;

static Event deliver(Receiver& rx, const uint8_t* bytes, size_t n, Frame& frame, uint32_t now = 0) {
  Event result = Event::Pending;
  for (size_t i = 0; i < n; ++i)
    result = rx.feed(bytes[i], now, frame);
  return result;
}

int main() {
  const uint8_t adv[] = {2,1,6,3,9,'A','H',7,255,0x2d,3,0,0,0xfe,5};
  const uint8_t rsp[] = {13,255,0x2d,3,0,0,0xfe,5,0xa0,0xe6,0xf8,1,2,3};
  Observation in{1000, {0xa0,0xe6,0xf8,1,2,3}, 0,0,-61,true,15,14,{}};
  memcpy(in.data, adv, sizeof(adv));
  memcpy(in.data + sizeof(adv), rsp, sizeof(rsp));
  uint8_t payload[78];
  const size_t n = packAdv(in, payload);
  assert(n == 45);
  Encoder tx;
  Receiver rx;
  Frame frame{};
  const uint8_t golden[] = {
    0x04, 0x01, 0x10, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x07,
    0x01, 0x01, 0x02, 0x2d, 0x03, 0xe8, 0x03, 0x01, 0x07, 0xa0, 0xe6, 0xf8,
    0x01, 0x02, 0x03, 0x01, 0x10, 0xc3, 0x03, 0x0f, 0x0e, 0x02, 0x01, 0x06,
    0x03, 0x09, 0x41, 0x48, 0x07, 0xff, 0x2d, 0x03, 0x01, 0x07, 0xfe, 0x05,
    0x0d, 0xff, 0x2d, 0x03, 0x01, 0x0d, 0xfe, 0x05, 0xa0, 0xe6, 0xf8, 0x01,
    0x02, 0x03, 0xf3, 0x76, 0x4b, 0x13, 0x00
  };
  auto len = tx.encode(Type::Adv, 1, 7, payload, n);
  assert(len == sizeof(golden) && !memcmp(tx.wire, golden, len));
  assert(deliver(rx, golden, len, frame) == Event::Complete);
  assert(frame.type == Type::Adv && frame.sequence == 7 && frame.session == 1);
  Observation out{};
  assert(unpackAdv(frame.payload, frame.length, out));
  assert(out.advLen == 15 && out.rspLen == 14 && out.rssi == -61 && out.active);
  assert(!memcmp(out.mac, in.mac, 6) && !memcmp(in.data, out.data, 29));
  assert(!unpackAdv(payload, n - 1, out));
  payload[13] = 2;
  assert(!unpackAdv(payload, n, out));
  in.advLen = 32;
  assert(!packAdv(in, payload));

  tx.wire[10] ^= 0x80;
  assert(deliver(rx, tx.wire, len, frame) != Event::Complete);
  assert(deliver(rx, golden, len, frame) == Event::Complete);
  assert(rx.feed(2, 0xfffffff0u, frame) == Event::Pending);
  assert(rx.feed(3, 210, frame) == Event::Timeout);
  rx.feed(0, 211, frame);
  for (size_t i = 0; i < MaxWire - 1; ++i)
    assert(rx.feed(1, 220, frame) == Event::Pending);
  assert(rx.feed(1, 220, frame) == Event::Overflow);
  rx.feed(0, 220, frame);
  assert(deliver(rx, golden, len, frame) == Event::Complete);

  uint8_t block[MaxPayload];
  for (int fill : {0, 255}) {
    memset(block, fill, sizeof(block));
    for (size_t size = 0; size <= sizeof(block); ++size) {
      len = tx.encode(Type::Result, 1, 0xffffffffu, block, size);
      assert(len && len <= MaxWire);
      assert(deliver(rx, tx.wire, len, frame) == Event::Complete);
      assert(frame.length == size && !memcmp(frame.payload, block, size));
    }
  }
  assert(!tx.encode(Type::Adv, 0, 0, block, 1));
  assert(!tx.encode(Type::Adv, 1, 0, block, MaxPayload + 1));
  uint8_t build[20]{}, greeting[HelloSize], reply[ReplySize];
  hello(greeting, 1, build, 0, 0);
  len = tx.encode(Type::Hello, 42, 0, greeting, sizeof(greeting));
  assert(deliver(rx, tx.wire, len, frame) == Event::Complete);
  assert(!makeReply(frame, 0, reply));
  assert(makeReply(frame, 123, reply));
  len = tx.encode(Type::HelloAck, 42, 0, reply, sizeof(reply));
  assert(deliver(rx, tx.wire, len, frame) == Event::Complete);
  assert(scannerReply(frame, 42) && !scannerReply(frame, 43));
  Health health{1,123,456,321,7,10,1234,1000,200,34,2,3,4};
  uint8_t status[StatusSize];
  health.pack(status);
  len = tx.encode(Type::Status, 42, 1, status, sizeof(status));
  assert(deliver(rx, tx.wire, len, frame) == Event::Complete);
  Health decoded{};
  assert(!unpackStatus(frame, 41, decoded) && unpackStatus(frame, 42, decoded));
  assert(decoded.uptime == 123 && decoded.peak == 10 && decoded.restarts == 4);
  return 0;
}
