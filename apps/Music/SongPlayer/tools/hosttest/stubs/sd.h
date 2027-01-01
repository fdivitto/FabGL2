// Included before every source: the files of /SD are in a folder of the test
#pragma once
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>
#include <filesystem>
#include <string>
inline std::string sdFolder = "sd";
inline std::string sdPath(char const * p) { std::string s = p; return s.rfind("/SD", 0) == 0 ? sdFolder + s.substr(3) : s; }
inline FILE * sd_fopen(char const * p, char const * m) { return fopen(sdPath(p).c_str(), m); }
inline DIR *  sd_opendir(char const * p)               { return opendir(sdPath(p).c_str()); }
inline int    sd_mkdir(char const * p, int m)          { return mkdir(sdPath(p).c_str(), m); }
inline int    sd_stat(char const * p, struct stat * s) { return stat(sdPath(p).c_str(), s); }
#define fopen(p, m)  sd_fopen(p, m)
#define opendir(p)   sd_opendir(p)
#define mkdir(p, m)  sd_mkdir(p, m)
#define stat(p, s)   sd_stat(p, s)
