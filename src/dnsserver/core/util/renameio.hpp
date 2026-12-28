#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "core/service.hpp"

namespace nine::renameio {

class PendingFile {
 public:
  PendingFile() = default;
  ~PendingFile();

  PendingFile(const PendingFile&) = delete;
  PendingFile& operator=(const PendingFile&) = delete;
  PendingFile(PendingFile&& other) noexcept;
  PendingFile& operator=(PendingFile&& other) noexcept;

  static Result<PendingFile> create(const std::string& file_path, std::uint32_t mode = 0644);

  Result<> write(std::string_view data);
  Result<> cleanup();
  Result<> close_replace();

  [[nodiscard]] bool active() const { return fd_ >= 0; }

 private:
  void reset() noexcept;

  int fd_ = -1;
  std::string target_;
  std::string temp_;
};

Result<> with_deferred_cleanup(Result<> returned, PendingFile& file);

}
