#include "files.h"
#include <filesystem>
#include <fstream>
#include <mantis/detail/utilities/exceptions.h>

namespace mantis::engine {
    void write_file_safely(const std::string& path, const std::string& content) {
        std::error_code ec;
        auto target = std::filesystem::weakly_canonical(path, ec);
        if (ec) {
            target = path;
        }
        std::filesystem::create_directories(target.parent_path(), ec);
        const std::string temp = target.string() + ".tmp";
        {
            std::ofstream file(temp, std::ios::trunc);
            file << content;
            file.close();
            if (!file) {
                std::filesystem::remove(temp, ec);
                throw mantis::runtime_error("Failed to write " + temp);
            }
        }
        std::filesystem::rename(temp, target, ec);
        if (ec) {
            throw mantis::runtime_error("Failed to write " + path + ": " + ec.message());
        }
    }
} // namespace mantis::engine
