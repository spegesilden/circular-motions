// The one place in the library that opens a file.

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>

#include "cm/io.hpp"

namespace cm::io {

Written WriteFile(const std::string& path, const std::string& text, Overwrite overwrite,
                  std::string* error) {
  // "x" (C11, glibc) fails if anything is at the path, in the same call that creates it, so a
  // file that appears between a check and the write is still not replaced.
  FILE* f = std::fopen(path.c_str(), overwrite == Overwrite::kAllow ? "wb" : "wbx");
  if (!f) {
    const int e = errno;
    if (error) *error = path + ": " + std::strerror(e);
    return e == EEXIST ? Written::kExists : Written::kFailed;
  }
  const bool wrote = std::fwrite(text.data(), 1, text.size(), f) == text.size();
  const int e = errno;
  if (std::fclose(f) != 0 || !wrote) {
    if (error) *error = path + ": " + std::strerror(wrote ? errno : e);
    return Written::kFailed;
  }
  return Written::kOk;
}

}  // namespace cm::io
