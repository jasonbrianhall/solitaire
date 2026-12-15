/*
 * Minimal ZIP reader (stored and deflated entries) for cards.zip and
 * sound.zip; inflate comes from stb_image. No libzip on DOS.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

class ZipFile {
public:
  bool open(const std::string &path);   // reads the whole file
  bool isOpen() const { return !data_.empty(); }
  std::vector<std::string> names() const;
  // Name compared without case and without any folder part
  bool read(const std::string &name, std::vector<uint8_t> &out) const;

private:
  struct Entry {
    std::string name;   // lower case, without folders
    uint32_t local, csize, usize;
    uint16_t method;
  };
  std::vector<uint8_t> data_;
  std::vector<Entry> entries_;
};

std::string lowerCase(std::string s);
