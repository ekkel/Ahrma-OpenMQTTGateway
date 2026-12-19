#include "../main/AhrmaRecovery.h"
#include "../shared/ahrma/Boards.h"
#include <cassert>

int main() {
  using namespace AhrmaRecovery;
  State s;
  assert(!s.update(false, false) && s.wifi.due(0));
  s.wifi.defer(0, 5000);
  assert(!s.update(false, false) && !s.wifi.due(4999) && s.wifi.due(5000));
  assert(!s.update(true, true) && s.path == Path::Ethernet);
  s.connected(6000);
  assert(s.firstConnect == 6000 && s.report);
  s.report = false;
  assert(!s.update(true, false));
  assert(s.update(false, true) && s.path == Path::Wifi);
  assert(s.update(false, false) && s.path == Path::Down && s.wifi.due(6001));
  assert(!s.update(false, true));
  uint32_t now = 0xffffff80u;
  const uint32_t delays[] = {1000, 2000, 4000, 8000, 16000, 30000, 30000};
  for (auto delay : delays) {
    s.broker.defer(now, 1000);
    assert(!s.broker.due(now + delay - 1) && s.broker.due(now + delay));
    now += delay;
  }
  s.connected(now);
  assert(s.report && s.firstConnect == 6000 && s.connectedAt == now && !s.broker.interval);
  s.broker.defer(now, 1000);
  assert(s.update(true, true) && s.broker.due(now) && s.changes == 3);
  const ahrma::Board boards[] = {
      {{2,1,2,3,4,5}, {2,1,2,3,4,6}},
      {{2,1,2,3,4,7}, {2,1,2,3,4,8}}};
  for (const auto& board : boards) {
    assert(ahrma::approvedRole(boards, board.u5, false));
    assert(ahrma::approvedRole(boards, board.u6, true));
    assert(!ahrma::approvedRole(boards, board.u6, false));
    assert(!ahrma::approvedRole(boards, board.u5, true));
  }
  const uint8_t unknown[6] = {2,1,2,3,4,9};
  assert(!ahrma::approvedRole(boards, unknown, false));
  const ahrma::Board duplicate[] = {boards[0], boards[0]};
  assert(!ahrma::approvedRole(duplicate, boards[0].u5, false));
}
