#include "../shared/ahrma/Packed017.h"
#include "../main/AhrmaQueuePolicy.h"
#include <cassert>
#include <deque>
#include <string>

int main() {
  using namespace AhrmaQueue;
  ahrma::Packed017<10240> ring{};
  assert(!ring.fits(0,0));
  assert(ring.fits(8704,1536));
  assert(!ring.fits(8705,1536));
  std::deque<std::string> fifo;
  unsigned ble=0, wraps=0, blocked=0;
  auto pop=[&] {
    assert(!fifo.empty());
    const auto& text=fifo.front();
    char out[2049];
    const auto old=ring.start;
    ring.take(out,text.size()+1);
    if (ring.start<old) ++wraps;
    assert(!memcmp(out,text.c_str(),text.size()+1));
    if (text.front()=='b') --ble;
    fifo.pop_front();
  };
  for (unsigned i=0;i<10000;++i) {
    const bool status=i%13==0;
    const auto kind=status?Kind::Status:Kind::Ble;
    std::string text(1+(i*137)%1024,status?'s':'b');
    if (!allows(kind,fifo.size(),ble,18,32,true) ||
        !ring.fits(text.size()+1,status?0:1536)) {
      ++blocked;
      pop();
      continue;
    }
    fifo.push_back(text);
    ring.append(text.c_str(),text.size()+1);
    if (!status) ++ble;
    assert(ring.used<=10240 && fifo.size()<=32);
  }
  while (!fifo.empty()) pop();
  assert(blocked && wraps && !ble && !ring.used);
  assert(ring.fits(10240,0));
}
