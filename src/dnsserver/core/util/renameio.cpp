#include "util/renameio.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <format>
#include <vector>

namespace nine::renameio {

PendingFile::~PendingFile() {
  if (fd_ >= 0) (void)cleanup();
}

PendingFile::PendingFile(PendingFile&& other) noexcept
    : fd_(other.fd_), target_(std::move(other.target_)), temp_(std::move(other.temp_)) {
  other.fd_ = -1;
}

PendingFile& PendingFile::operator=(PendingFile&& other) noexcept {
  if (this != &other) {
    if (fd_ >= 0) (void)cleanup();
    fd_ = other.fd_;
    target_ = std::move(other.target_);
    temp_ = std::move(other.temp_);
    other.fd_ = -1;
  }
  return *this;
}

Result<PendingFile> PendingFile::create(const std::string& file_path, std::uint32_t mode) {
  PendingFile out;
  out.target_ = file_path;
  out.temp_ = file_path + ".tmpXXXXXX";
  std::vector<char> templ(out.temp_.begin(), out.temp_.end());
  templ.push_back('\0');
  const int fd = ::mkstemp(templ.data());
  if (fd < 0) {
    return std::unexpected(std::format("creating pending file: {}", std::strerror(errno)));
  }
  out.fd_ = fd;
  out.temp_ = templ.data();
  if (::fchmod(fd, static_cast<mode_t>(mode)) != 0) {
    const int err = errno;
    ::close(fd);
    ::unlink(out.temp_.c_str());
    out.fd_ = -1;
    return std::unexpected(std::format("setting permissions: {}", std::strerror(err)));
  }
  return out;
}

Result<> PendingFile::write(std::string_view data) {
  if (fd_ < 0) return std::unexpected("pending file is closed");
  std::size_t done = 0;
  while (done < data.size()) {
    const ssize_t n = ::write(fd_, data.data() + done, data.size() - done);
    if (n < 0) {
      if (errno == EINTR) continue;
      return std::unexpected(std::format("writing pending file: {}", std::strerror(errno)));
    }
    done += static_cast<std::size_t>(n);
  }
  return {};
}

Result<> PendingFile::cleanup() {
  if (fd_ < 0) return {};
  ::close(fd_);
  fd_ = -1;
  if (::unlink(temp_.c_str()) != 0 && errno != ENOENT) {
    return std::unexpected(std::format("removing pending file: {}", std::strerror(errno)));
  }
  return {};
}

Result<> PendingFile::close_replace() {
  if (fd_ < 0) return std::unexpected("pending file is closed");
  if (::fsync(fd_) != 0) {
    const int err = errno;
    ::close(fd_);
    fd_ = -1;
    ::unlink(temp_.c_str());
    return std::unexpected(std::format("syncing pending file: {}", std::strerror(err)));
  }
  if (::close(fd_) != 0) {
    const int err = errno;
    fd_ = -1;
    ::unlink(temp_.c_str());
    return std::unexpected(std::format("closing pending file: {}", std::strerror(err)));
  }
  fd_ = -1;
  if (::rename(temp_.c_str(), target_.c_str()) != 0) {
    const int err = errno;
    ::unlink(temp_.c_str());
    return std::unexpected(std::format("renaming pending file: {}", std::strerror(err)));
  }
  const std::filesystem::path parent = std::filesystem::path(target_).parent_path();
  const std::string dir = parent.empty() ? "." : parent.string();
  const int dfd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (dfd >= 0) {
    (void)::fsync(dfd);
    ::close(dfd);
  }
  return {};
}

Result<> with_deferred_cleanup(Result<> returned, PendingFile& file) {
  if (!returned) {
    auto cleanup_res = file.cleanup();
    if (!cleanup_res) {
      return std::unexpected(
          std::format("{} (cleanup: {})", returned.error(), cleanup_res.error()));
    }
    return returned;
  }
  return file.close_replace();
}

}
