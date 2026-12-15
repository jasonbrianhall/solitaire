#include "zipfile.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../src_klondike/stb_image.h"

std::string lowerCase(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  return s;
}

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

bool ZipFile::open(const std::string &path) {
  data_.clear();
  entries_.clear();
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (size < 22) { fclose(f); return false; }
  data_.resize(size);
  if (fread(data_.data(), 1, size, f) != (size_t)size) { fclose(f); data_.clear(); return false; }
  fclose(f);

  // End of central directory: search backwards (there may be a comment)
  long eocd = -1;
  for (long i = size - 22; i >= 0 && i >= size - 22 - 65535; --i)
    if (rd32(&data_[i]) == 0x06054b50) { eocd = i; break; }
  if (eocd < 0) { data_.clear(); return false; }
  uint16_t count = rd16(&data_[eocd + 10]);
  uint32_t cd = rd32(&data_[eocd + 16]);
  uint32_t p = cd;
  for (int i = 0; i < count; ++i) {
    if (p + 46 > (uint32_t)size || rd32(&data_[p]) != 0x02014b50) break;
    Entry e;
    e.method = rd16(&data_[p + 10]);
    e.csize = rd32(&data_[p + 20]);
    e.usize = rd32(&data_[p + 24]);
    uint16_t nlen = rd16(&data_[p + 28]), xlen = rd16(&data_[p + 30]), clen = rd16(&data_[p + 32]);
    e.local = rd32(&data_[p + 42]);
    std::string name((const char *)&data_[p + 46], nlen);
    size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos) name = name.substr(slash + 1);
    e.name = lowerCase(name);
    if (!e.name.empty()) entries_.push_back(e);
    p += 46 + nlen + xlen + clen;
  }
  return true;
}

std::vector<std::string> ZipFile::names() const {
  std::vector<std::string> v;
  for (const Entry &e : entries_) v.push_back(e.name);
  return v;
}

bool ZipFile::read(const std::string &name, std::vector<uint8_t> &out) const {
  std::string want = lowerCase(name);
  for (const Entry &e : entries_) {
    if (e.name != want) continue;
    if (e.local + 30 > data_.size()) return false;
    const uint8_t *lh = &data_[e.local];
    if (rd32(lh) != 0x04034b50) return false;
    uint32_t start = e.local + 30 + rd16(lh + 26) + rd16(lh + 28);
    if (start + e.csize > data_.size()) return false;
    const char *src = (const char *)&data_[start];
    out.resize(e.usize);
    if (e.method == 0) {
      memcpy(out.data(), src, e.usize);
      return true;
    }
    if (e.method == 8) {
      int got = stbi_zlib_decode_noheader_buffer((char *)out.data(), (int)e.usize, src, (int)e.csize);
      return got == (int)e.usize;
    }
    return false;
  }
  return false;
}
