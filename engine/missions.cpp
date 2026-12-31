#include "missions.h"
#include "files.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mantis/detail/utilities/exceptions.h>
#include <nlohmann/json.hpp>
#include <sys/socket.h>

namespace mantis::engine {
    namespace {
        using json = nlohmann::ordered_json; // so that the file is easy to read

        constexpr int VERSION = 1;
        constexpr int MAX_CHANNELS = 64;

        [[noreturn]] void fail(const std::string& message) { throw mantis::runtime_error(message); }

        std::string quote(const std::string& name) { return "\"" + name + "\""; }

        //! reads the fields of an object, and complains about those that no one read
        class reader {
          public:
            reader(const json& _object, std::string _what) : object(_object), what(std::move(_what)) {
                if (!this->object.is_object()) {
                    fail(this->what + " must be an object");
                }
            }

            [[nodiscard]] bool has(const std::string& key) const {
                return this->object.contains(key) && !this->object.at(key).is_null();
            }

            //! leaves value as it is if there is no such field
            template <typename T> void optional(const std::string& key, T& value) {
                this->known.insert(key);
                if (this->has(key)) {
                    value = this->convert<T>(key);
                }
            }

            template <typename T> void required(const std::string& key, T& value) {
                if (!this->has(key)) {
                    fail(this->what + " has no " + key);
                }
                this->optional(key, value);
            }

            //! nullptr if there is no such field
            const json* child(const std::string& key) {
                this->known.insert(key);
                return this->has(key) ? &this->object.at(key) : nullptr;
            }

            //! has to be called once everything was read
            void finish() const {
                for (const auto& [key, value] : this->object.items()) {
                    if (!this->known.contains(key)) {
                        fail(this->what + " has an unknown field: " + key);
                    }
                }
            }

          private:
            //! json converts between numbers and booleans on its own, which would hide mistakes
            template <typename T> T convert(const std::string& key) const {
                const auto& value = this->object.at(key);
                bool valid = true;
                if constexpr (std::is_same_v<T, bool>) {
                    valid = value.is_boolean();
                } else if constexpr (std::is_integral_v<T>) {
                    valid = value.is_number_integer() && value >= 0 && value <= MAX_INTEGER;
                } else if constexpr (std::is_same_v<T, std::vector<size_t>>) {
                    valid = value.is_array() && std::ranges::all_of(value, [](const auto& item) {
                                return item.is_number_integer() && item >= 0 && item < MAX_CHANNELS;
                            });
                } else if constexpr (std::is_floating_point_v<T>) {
                    valid = value.is_number();
                }
                if (valid) {
                    try {
                        return value.template get<T>();
                    } catch (const json::exception&) { // complain below
                    }
                }
                fail(this->what + " has an invalid " + key);
            }

            static constexpr int MAX_INTEGER = 65535; // ports are the largest

            const json& object;
            std::string what;
            std::set<std::string> known;
        };

        //! what rx and tx have in common
        template <typename Options> void read_common(reader& reader, Options& options) {
            reader.required("channels", options.channels);
            reader.required("freq", options.freq);
            reader.required("rate", options.rate);
            reader.required("gain", options.gain);
        }

        template <typename Options> json write_common(const Options& options) {
            return {
                {"channels", options.channels}, {"freq", options.freq}, {"rate", options.rate}, {"gain", options.gain}};
        }

        rx_options read_rx(const json& object, const std::string& what) {
            rx_options options;
            reader reader(object, what);
            read_common(reader, options);
            reader.required("file", options.filename);
            if (reader.has("max_size")) {
                double size = 0; // people write 10e9
                reader.optional("max_size", size);
                if (!(size >= 0 && size < 1e18)) {
                    fail(what + " has an invalid max_size");
                }
                options.max_bytes = static_cast<uint64_t>(size);
            } else {
                (void)reader.child("max_size");
            }
            reader.finish();
            return options;
        }

        tx_options read_tx(const json& object, const std::string& what) {
            tx_options options;
            reader reader(object, what);
            read_common(reader, options);
            std::string source;
            reader.required("source", source);
            if (source != "file" && source != "cw") {
                fail(what + " has an invalid source, must be file or cw");
            }
            options.cw = source == "cw";
            reader.optional("file", options.filename);
            reader.optional("repeat", options.repeat);
            reader.finish();
            return options;
        }

        virtual_sdr read_sdr(const json& object, const std::string& what) {
            virtual_sdr sdr;
            reader reader(object, what);
            reader.required("name", sdr.name);
            bool is_virtual = false;
            reader.required("virtual", is_virtual);
            if (!is_virtual) {
                fail("SDR " + quote(sdr.name) + " is a real one, which missions don't support yet");
            }
            reader.optional("type", sdr.type);
            reader.optional("tx_channels", sdr.tx_channels);
            reader.optional("rx_channels", sdr.rx_channels);
            reader.optional("filename", sdr.filename);
            reader.optional("host", sdr.host);
            reader.optional("port", sdr.port);
            reader.optional("udp", sdr.udp);
            reader.finish();
            return sdr;
        }

        mission read_mission(const json& object, const std::string& what) {
            mission mission;
            reader reader(object, what);
            reader.required("name", mission.name);
            reader.required("sdr", mission.sdr);
            const std::string name = "Mission " + quote(mission.name);
            if (const auto* rx = reader.child("rx"); rx != nullptr) {
                mission.rx = read_rx(*rx, name + ": rx");
            }
            if (const auto* tx = reader.child("tx"); tx != nullptr) {
                mission.tx = read_tx(*tx, name + ": tx");
            }
            reader.finish();
            return mission;
        }

        //! throw unless all names are unique, and can be shown
        template <typename Items> void check_names(const Items& items, const std::string& what) {
            std::set<std::string> names;
            for (const auto& item : items) {
                const auto blank = [](unsigned char c) { return c <= ' '; };
                const auto control = [](unsigned char c) { return c < ' '; };
                if (std::ranges::all_of(item.name, blank) || std::ranges::any_of(item.name, control)) {
                    fail("Every " + what + " needs a name");
                }
                if (!names.insert(item.name).second) {
                    fail("There already is a " + what + " called " + quote(item.name));
                }
            }
        }

        //! throw if one direction of a mission can't work
        template <typename Options>
        void check_options(const Options& options, int channel_count, const std::string& what) {
            if (options.channels.empty()) {
                fail(what + " needs at least one channel");
            }
            if (std::set(options.channels.begin(), options.channels.end()).size() != options.channels.size()) {
                fail(what + " uses the same channel twice");
            }
            for (const size_t channel : options.channels) {
                if (channel >= static_cast<size_t>(channel_count)) {
                    fail(what + " uses channel " + std::to_string(channel) + ", but the SDR has " +
                         std::to_string(channel_count));
                }
            }
            if (!std::isfinite(options.freq) || !std::isfinite(options.gain) || !std::isfinite(options.rate) ||
                options.freq < 0 || options.rate <= 0) {
                fail(what + " has an invalid freq, rate or gain");
            }
        }

        template <typename Items> auto find_by_name(Items& items, const std::string& name) {
            return std::ranges::find(items, name, [](const auto& item) { return item.name; });
        }

        //! put an item in the place of the one called old_name, or at the end if that is empty
        template <typename Item>
        void replace(std::vector<Item>& items, const std::string& old_name, const Item& item, const std::string& what) {
            if (old_name.empty()) {
                items.push_back(item);
                return;
            }
            const auto it = find_by_name(items, old_name);
            if (it == items.end()) {
                fail("There is no " + what + " called " + quote(old_name));
            }
            *it = item;
        }

        //! the same for every path that leads to the same file, even if it doesn't exist yet
        std::string normalize(const std::string& path) {
            std::error_code ec;
            const auto absolute = std::filesystem::absolute(path, ec);
            const auto canonical = std::filesystem::weakly_canonical(ec ? std::filesystem::path(path) : absolute, ec);
            return ec ? path : canonical.string();
        }

        device make_device(const virtual_sdr& sdr) {
            device device{.params = {}, .is_virtual = true};
            auto& params = device.params;
            params.name = sdr.name;
            params.type = sdr.type;
            params.tx_channel_count = sdr.tx_channels;
            params.rx_channel_count = sdr.rx_channels;
            if (!sdr.filename.empty()) {
                params.filename = sdr.filename;
            } else {
                params.socket_params.host = sdr.host;
                params.socket_params.port = sdr.port;
                params.socket_params.type = sdr.udp ? SOCK_DGRAM : SOCK_STREAM;
            }
            return device;
        }

        //! "RX 0" if both use it, otherwise empty
        template <typename Options>
        std::string find_shared_channel(const std::optional<Options>& a, const std::optional<Options>& b,
                                        const std::string& direction) {
            if (a && b) {
                for (const size_t channel : a->channels) {
                    if (std::ranges::find(b->channels, channel) != b->channels.end()) {
                        return direction + " " + std::to_string(channel);
                    }
                }
            }
            return "";
        }
    } // namespace

    std::string get_missions_path() {
        const auto get = [](const char* name) {
            const char* value = std::getenv(name);
            return std::filesystem::path(value != nullptr ? value : "");
        };
        if (const auto path = get("MANTIS_MISSIONS_FILE"); !path.empty()) {
            return path.string();
        }
#ifdef __APPLE__
        auto dir = get("HOME") / "Library" / "Application Support";
#else
        auto dir = get("XDG_DATA_HOME");
        if (!dir.is_absolute()) { // the specification says to ignore it
            dir = get("HOME") / ".local" / "share";
        }
#endif
        return (dir / "mantis" / "missions.json").string();
    }

    mission_data parse_missions(const std::string& content) {
        json root;
        try {
            root = json::parse(content);
        } catch (const json::exception& e) {
            fail(std::string("Not valid json: ") + e.what());
        }

        mission_data data;
        reader reader(root, "The file");
        int version = 0;
        reader.required("version", version); // first, as nothing else can be trusted if it is a different one
        if (version != VERSION) {
            fail("It has version " + std::to_string(version) + ", but this version of mantis only knows version " +
                 std::to_string(VERSION));
        }
        const auto read_all = [&](const std::string& key, auto& items, auto read) {
            const auto* array = reader.child(key);
            if (array == nullptr) {
                return;
            }
            if (!array->is_array()) {
                fail(key + " must be an array");
            }
            for (const auto& item : *array) {
                items.push_back(read(item, "Number " + std::to_string(items.size() + 1) + " of " + key));
            }
        };
        read_all("sdrs", data.sdrs, read_sdr);
        read_all("missions", data.missions, read_mission);
        reader.finish();
        validate_missions(data);
        return data;
    }

    std::string dump_missions(const mission_data& data) {
        json root = {{"version", VERSION}, {"sdrs", json::array()}, {"missions", json::array()}};
        for (const auto& sdr : data.sdrs) {
            json object = {{"name", sdr.name},
                           {"virtual", true}, // always there, so that no one has to guess
                           {"type", sdr.type},
                           {"tx_channels", sdr.tx_channels},
                           {"rx_channels", sdr.rx_channels}};
            if (!sdr.filename.empty()) {
                object["filename"] = sdr.filename;
            } else {
                object["host"] = sdr.host;
                object["port"] = sdr.port;
                object["udp"] = sdr.udp;
            }
            root["sdrs"].push_back(std::move(object));
        }
        for (const auto& mission : data.missions) {
            json object = {{"name", mission.name}, {"sdr", mission.sdr}};
            if (mission.rx) {
                auto rx = write_common(*mission.rx);
                rx["file"] = mission.rx->filename;
                rx["max_size"] = mission.rx->max_bytes ? json(*mission.rx->max_bytes) : json(nullptr);
                object["rx"] = std::move(rx);
            }
            if (mission.tx) {
                auto tx = write_common(*mission.tx);
                tx["source"] = mission.tx->cw ? "cw" : "file";
                if (!mission.tx->cw) {
                    tx["file"] = mission.tx->filename;
                    tx["repeat"] = mission.tx->repeat;
                }
                object["tx"] = std::move(tx);
            }
            root["missions"].push_back(std::move(object));
        }
        try {
            return root.dump(2) + "\n";
        } catch (const json::exception& e) { // a path which isn't valid utf-8
            fail(std::string("Can't be saved: ") + e.what());
        }
    }

    void validate_missions(const mission_data& data) {
        check_names(data.sdrs, "SDR");
        check_names(data.missions, "mission");

        for (const auto& sdr : data.sdrs) {
            const std::string what = "SDR " + quote(sdr.name);
            if (sdr.type != "virtual" && sdr.type != "b200") {
                fail(what + " has an unknown type: " + sdr.type);
            }
            if (sdr.tx_channels < 0 || sdr.rx_channels < 0 || sdr.tx_channels > MAX_CHANNELS ||
                sdr.rx_channels > MAX_CHANNELS || sdr.tx_channels + sdr.rx_channels == 0) {
                fail(what + " needs at least one channel, and at most " + std::to_string(MAX_CHANNELS) +
                     " in each direction");
            }
            if (sdr.type == "b200" && (sdr.tx_channels > 2 || sdr.rx_channels > 2)) {
                fail(what + " can't have more than 2 channels in each direction, as no B200 does");
            }
            if (sdr.filename.empty() && (sdr.host.empty() || sdr.port < 1 ||
                                         sdr.port + std::max(sdr.tx_channels, sdr.rx_channels) - 1 > 65535)) {
                fail(what + " needs either a file, or an address and a port");
            }
        }

        for (const auto& mission : data.missions) {
            const std::string what = "Mission " + quote(mission.name);
            const auto sdr = find_by_name(data.sdrs, mission.sdr);
            if (sdr == data.sdrs.end()) {
                fail(what + (mission.sdr.empty() ? " needs an SDR"
                                                 : " uses an SDR that doesn't exist: " + quote(mission.sdr)));
            }
            if (!mission.rx && !mission.tx) {
                fail(what + " has to receive or transmit something");
            }
            if (mission.rx) {
                check_options(*mission.rx, sdr->rx_channels, what + ": RX");
                if (mission.rx->filename.empty()) {
                    fail(what + ": RX needs a file to receive to");
                }
                if (mission.rx->max_bytes && *mission.rx->max_bytes < 16 * mission.rx->channels.size()) {
                    fail(what + ": RX has a size limit that is too small for a single sample");
                }
            }
            if (mission.tx) {
                check_options(*mission.tx, sdr->tx_channels, what + ": TX");
                if (!mission.tx->cw && mission.tx->filename.empty()) {
                    fail(what + ": TX needs a file to transmit");
                }
            }
        }
    }

    std::vector<std::string> get_virtual_tx_files(const virtual_sdr& sdr, const std::vector<size_t>& channels) {
        if (sdr.filename.empty()) {
            return {};
        }
        if (sdr.tx_channels == 1) {
            return {sdr.filename};
        }
        std::vector<std::string> files; // the same names as those of virtual_utils.cpp, checked by a test
        for (const size_t channel : channels) {
            std::filesystem::path file(sdr.filename);
            file.replace_filename(file.stem().string() + "_tx_channel_" + std::to_string(channel) +
                                  file.extension().string());
            files.push_back(file.string());
        }
        return files;
    }

    mission_manager::mission_manager(std::string _path) : path(std::move(_path)) {
        std::ifstream file(this->path, std::ios::binary);
        if (!file.is_open()) {
            std::error_code ec;
            if (std::filesystem::exists(this->path, ec)) { // don't treat as empty, saving would lose what's in there
                fail("Failed to open " + this->path);
            }
            return;
        }
        const std::string content{std::istreambuf_iterator<char>(file), {}};
        try {
            this->data = parse_missions(content);
        } catch (const mantis::runtime_error& e) {
            fail("Can't use " + this->path + ": " + e.what());
        }
    }

    mission_manager::~mission_manager() {
        this->stop_all(); // all at once, as the destructors of the streams wait for one after the other
    }

    const virtual_sdr* mission_manager::find_sdr(const std::string& name) const {
        const auto it = find_by_name(this->data.sdrs, name);
        return it == this->data.sdrs.end() ? nullptr : &*it;
    }

    const mission* mission_manager::find_mission(const std::string& name) const {
        const auto it = find_by_name(this->data.missions, name);
        return it == this->data.missions.end() ? nullptr : &*it;
    }

    const mission& mission_manager::get_mission(const std::string& name) const {
        const auto* mission = this->find_mission(name);
        if (mission == nullptr) {
            fail("There is no mission called " + quote(name));
        }
        return *mission;
    }

    void mission_manager::commit(mission_data new_data) {
        validate_missions(new_data);
        write_file_safely(this->path, dump_missions(new_data));
        this->data = std::move(new_data);
    }

    void mission_manager::set_sdr(const std::string& old_name, const virtual_sdr& sdr) {
        auto new_data = this->data;
        for (auto& mission : new_data.missions) {
            if (old_name.empty() || mission.sdr != old_name) {
                continue;
            }
            if (this->is_active(mission.name)) {
                fail("Stop " + quote(mission.name) + " first, as it uses this SDR");
            }
            mission.sdr = sdr.name;
        }
        replace(new_data.sdrs, old_name, sdr, "SDR");
        this->commit(std::move(new_data));
    }

    void mission_manager::remove_sdr(const std::string& name) {
        for (const auto& mission : this->data.missions) {
            if (mission.sdr == name) {
                fail("Mission " + quote(mission.name) + " uses this SDR");
            }
        }
        auto new_data = this->data;
        std::erase_if(new_data.sdrs, [&](const auto& sdr) { return sdr.name == name; });
        this->commit(std::move(new_data));
    }

    void mission_manager::set_mission(const std::string& old_name, const mission& mission) {
        if (this->is_active(old_name)) {
            fail("Stop the mission before changing it");
        }
        auto new_data = this->data;
        replace(new_data.missions, old_name, mission, "mission");
        this->commit(std::move(new_data));
        this->streams.erase(old_name); // how the previous version ended says nothing about this one
    }

    void mission_manager::remove_mission(const std::string& name) {
        if (this->is_active(name)) {
            fail("Stop the mission before deleting it");
        }
        auto new_data = this->data;
        std::erase_if(new_data.missions, [&](const auto& mission) { return mission.name == name; });
        this->commit(std::move(new_data));
        this->streams.erase(name);
    }

    std::vector<std::string> mission_manager::get_written_files(const mission& mission) const {
        std::vector<std::string> files;
        if (mission.rx) {
            files = get_rx_files(mission.rx->filename, mission.rx->channels);
        }
        if (const auto* sdr = this->find_sdr(mission.sdr); mission.tx && sdr != nullptr) {
            for (auto& file : get_virtual_tx_files(*sdr, mission.tx->channels)) {
                files.push_back(std::move(file));
            }
        }
        std::ranges::transform(files, files.begin(), normalize);
        return files;
    }

    std::string mission_manager::find_conflict(const mission& mission) const {
        const auto files = this->get_written_files(mission);
        for (const auto& other : this->data.missions) {
            if (!this->is_active(other.name)) {
                continue;
            }
            if (other.sdr == mission.sdr) {
                auto channel = find_shared_channel(mission.rx, other.rx, "RX");
                if (channel.empty()) {
                    channel = find_shared_channel(mission.tx, other.tx, "TX");
                }
                if (!channel.empty()) {
                    return channel + " of " + quote(mission.sdr) + " is used by " + quote(other.name);
                }
            }
            for (const auto& file : this->get_written_files(other)) {
                if (std::ranges::find(files, file) != files.end()) {
                    return quote(other.name) + " already writes to " + file;
                }
            }
        }
        return "";
    }

    void mission_manager::start(const std::string& name) {
        const auto& mission = this->get_mission(name);
        if (this->is_active(name)) {
            fail(quote(name) + " is already running");
        }
        if (const auto conflict = this->find_conflict(mission); !conflict.empty()) {
            fail("Can't start " + quote(name) + ": " + conflict);
        }
        auto& stream = this->streams[name];
        if (stream == nullptr) {
            stream = std::make_unique<engine::stream>();
        }
        for (auto& file : this->get_written_files(mission)) {
            this->own_files.insert(std::move(file));
        }
        stream->start({.device = make_device(*this->find_sdr(mission.sdr)), .rx = mission.rx, .tx = mission.tx});
    }

    void mission_manager::stop(const std::string& name) {
        if (const auto it = this->streams.find(name); it != this->streams.end()) {
            it->second->request_stop();
        }
    }

    void mission_manager::stop_all() {
        for (auto& [name, stream] : this->streams) {
            stream->request_stop();
        }
    }

    bool mission_manager::is_active(const std::string& name) const {
        return this->get_stats(name).current != stream_stats::state::IDLE;
    }

    bool mission_manager::is_any_active() const {
        return std::ranges::any_of(this->streams, [&](const auto& item) { return this->is_active(item.first); });
    }

    stream_stats mission_manager::get_stats(const std::string& name) const {
        const auto it = this->streams.find(name);
        return it == this->streams.end() ? stream_stats{} : it->second->get_stats();
    }

    std::vector<std::string> mission_manager::get_overwritten_files(const std::string& name) const {
        auto files = this->get_written_files(this->get_mission(name));
        std::erase_if(files, [&](const std::string& file) {
            std::error_code ec;
            return this->own_files.contains(file) || !std::filesystem::is_regular_file(file, ec);
        });
        return files;
    }
} // namespace mantis::engine
