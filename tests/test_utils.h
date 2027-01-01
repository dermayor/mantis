#pragma once

#include <arpa/inet.h>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

//! directory which is deleted at the end of the test
class temp_dir {
  public:
    temp_dir() {
        std::string name = (std::filesystem::temp_directory_path() / "mantis_test_XXXXXX").string();
        this->dir = mkdtemp(name.data());
    }
    ~temp_dir() { std::filesystem::remove_all(this->dir); }

    std::string operator/(const std::string& name) const { return (this->dir / name).string(); }

  private:
    std::filesystem::path dir;
};

inline void write_file(const std::string& path, const std::string& content) {
    std::ofstream(path, std::ios::binary) << content;
}

inline std::string read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

//! must be called before the device manager is used for the first time
inline void use_config(const temp_dir& dir, const std::string& json) {
    write_file(dir / "config.json", json);
    setenv("MANTIS_CONFIG_FILE", (dir / "config.json").c_str(), 1);
}

//! FORCE_VIRTUAL so that the tests never touch real devices
inline void use_virtual(const temp_dir& dir, const std::string& extra = "") {
    use_config(dir, R"({"ALLOW_VIRTUAL": true, "FORCE_VIRTUAL": true, "MONITOR_THREAD_SLEEP_TIME": 5,
                        "DEFAULT_VIRTUAL_HOST": "127.0.0.1", "BASE_FILENAME": ")" +
                        (dir / "base") + "\"" + extra + "}");
}

inline int get_free_port(int type = SOCK_STREAM) {
    const int fd = socket(AF_INET, type, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len = sizeof(address);
    bind(fd, reinterpret_cast<sockaddr*>(&address), len);
    getsockname(fd, reinterpret_cast<sockaddr*>(&address), &len);
    close(fd);
    return ntohs(address.sin_port);
}

//! wait up to 5 seconds. returns whether the condition was met
template <typename Condition> bool wait_until(Condition condition) {
    for (int i = 0; i < 500 && !condition(); i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return condition();
}
