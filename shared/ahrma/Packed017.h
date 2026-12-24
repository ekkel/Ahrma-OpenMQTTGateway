#pragma once
#include <stddef.h>
#include <string.h>

// Shared byte budget for variable-length JSON. Caller holds the queue mutex.
// Lengths live in the parallel slot FIFO. No allocation per publication.
namespace ahrma {
template<size_t Size> struct Packed017 {
  char data[Size];
  size_t start = 0, used = 0;
  bool fits(size_t n, size_t reserve) const {
    return n && reserve <= Size-used && n <= Size-used-reserve;
  }
  void append(const char* bytes, size_t n) {
    const size_t tail=(start+used)%Size;
    const size_t first=n<Size-tail?n:Size-tail;
    memcpy(data+tail,bytes,first);
    memcpy(data,bytes+first,n-first);
    used+=n;
  }
  void take(char* out,size_t n) {
    const size_t first=n<Size-start?n:Size-start;
    memcpy(out,data+start,first);
    memcpy(out+first,data,n-first);
    start=(start+n)%Size;
    used-=n;
  }
};
}
