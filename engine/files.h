#pragma once

#include <string>

namespace mantis::engine {
    /**
     * @brief replace a file in one step, so that it is never left half written. Directories are created as needed, and
     * if path is a symlink the file it points to is replaced
     * @throw mantis::runtime_error if it can't be written. The old file is still there in that case
     */
    void write_file_safely(const std::string& path, const std::string& content);
} // namespace mantis::engine
