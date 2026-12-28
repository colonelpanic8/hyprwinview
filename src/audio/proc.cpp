#include "proc.hpp"

#include <array>
#include <cerrno>
#include <charconv>
#include <cstddef>
#include <fcntl.h>
#include <format>
#include <string_view>
#include <unistd.h>

namespace Audio {
    std::optional<Pid> parentPid(Pid pid) {
        if (pid <= 0)
            return std::nullopt;

        std::array<char, 64> path{};
        const auto END = std::format_to_n(path.data(), path.size() - 1, "/proc/{}/stat", pid);
        *END.out       = '\0';

        const int FD = open(path.data(), O_RDONLY | O_CLOEXEC);
        if (FD < 0)
            return std::nullopt;

        std::array<char, 512> buf{};
        std::size_t           total = 0;
        while (total < buf.size()) {
            const ssize_t READ = read(FD, buf.data() + total, buf.size() - total);
            if (READ < 0) {
                if (errno == EINTR)
                    continue;
                close(FD);
                return std::nullopt;
            }
            if (READ == 0)
                break;
            total += static_cast<std::size_t>(READ);
        }
        close(FD);

        const std::string_view STAT(buf.data(), total);

        // "pid (comm) state ppid ...": comm may contain spaces and parentheses.
        const auto CLOSE = STAT.rfind(')');
        if (CLOSE == std::string_view::npos || CLOSE + 4 >= STAT.size())
            return std::nullopt;
        const auto PPID_START = STAT.find(' ', CLOSE + 2);
        if (PPID_START == std::string_view::npos)
            return std::nullopt;

        Pid         parent = 0;
        const char* begin  = STAT.data() + PPID_START + 1;
        const auto  RESULT = std::from_chars(begin, STAT.data() + STAT.size(), parent);
        if (RESULT.ec != std::errc{} || parent <= 0)
            return std::nullopt;
        return parent;
    }
}
