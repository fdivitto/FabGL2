// The parts of FabGL used by the engine and by the options of SongPlayer
#pragma once
#include <stdlib.h>
#include <strings.h>
#include <map>
#include <string>
#include "fabutils.h"
#include "devdrivers/soundgen.h"
namespace fabgl {

struct Preferences {
  static inline std::map<std::string, std::string> data;
  std::string space;
  bool begin(char const * name, bool = false) { space = std::string(name) + "/"; return true; }
  int  getInt(char const * k, int d)          { auto i = data.find(space + k); return i == data.end() ? d : atoi(i->second.c_str()); }
  void putInt(char const * k, int v)          { data[space + k] = std::to_string(v); }
  size_t getString(char const * k, char * d, size_t n)
  {
    auto i = data.find(space + k);
    if (i == data.end() || i->second.size() >= n) return 0;
    strcpy(d, i->second.c_str());
    return i->second.size() + 1;
  }
  size_t putString(char const * k, char const * v) { data[space + k] = v; return strlen(v) + 1; }
  size_t getBytes(char const * k, void * d, size_t n)
  {
    auto i = data.find(space + k);
    if (i == data.end()) return 0;
    if (i->second.size() < n) n = i->second.size();
    memcpy(d, i->second.data(), n);
    return n;
  }
  size_t getBytesLength(char const * k)       { auto i = data.find(space + k); return i == data.end() ? 0 : i->second.size(); }
  size_t putBytes(char const * k, void const * v, size_t n) { data[space + k] = std::string((char const *) v, n); return n; }
  bool isKey(char const * k)                  { return data.count(space + k); }
  bool remove(char const * k)                 { return data.erase(space + k); }
};

struct FileBrowser {
  static inline bool card = false, mounted = false;
  static bool mountedSDCard()                 { return mounted; }
  static bool mountSDCard(bool, char const *, int) { return mounted = card; }
  static bool hasExtension(char const * name, char const * list)
  {
    auto dot = strrchr(name, '.');
    if (!dot) return false;
    for (std::string l = std::string(list) + ";"; !l.empty(); l = l.substr(l.find(';') + 1))
      if (!strcasecmp(dot + 1, l.substr(0, l.find(';')).c_str())) return true;
    return false;
  }
};
}
