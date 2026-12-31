#pragma once

/**
 * @file
 * @brief missions: saved, named setups which use one SDR to receive and/or transmit. Several can run at once.
 *
 * Doesn't know about any ui, so that others than mantis-app can use the same missions.
 */
#include "stream.h"
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace mantis::engine {
    /**
     * @brief a virtual SDR that missions can use. Missions which name the same one share it
     * @param name how missions refer to it, unique
     * @param type "virtual", or "b200" for one that has the channel rules of the B200 series
     * @param filename what rx channels read, and tx channels overwrite. Takes precedence over the socket. With more
     * than one channel in a direction every channel has a file of its own, see get_virtual_tx_files
     * @param host address that tx connects to and rx listens on
     * @param port same. With more than one channel in a direction, channel_num is added to it
     * @param udp use UDP instead of TCP
     */
    struct virtual_sdr {
        std::string name;
        std::string type = "virtual";
        int tx_channels = 1;
        int rx_channels = 1;
        std::string filename;
        std::string host = "127.0.0.1";
        int port = 0;
        bool udp = false;

        bool operator==(const virtual_sdr&) const = default;
    };

    /**
     * @brief something to do with an SDR
     * @param name unique
     * @param sdr name of a virtual_sdr
     * @param rx what to receive, if anything. Together with tx this is a single pipe
     * @param tx what to transmit, if anything
     */
    struct mission {
        std::string name;
        std::string sdr;
        std::optional<rx_options> rx;
        std::optional<tx_options> tx;
    };

    //! everything in the missions file
    struct mission_data {
        std::vector<virtual_sdr> sdrs;
        std::vector<mission> missions;
    };

    /**
     * @brief where missions are saved: the MANTIS_MISSIONS_FILE env var if set, otherwise mantis/missions.json in the
     * folder for application data ($XDG_DATA_HOME or ~/.local/share, ~/Library/Application Support on macOS)
     */
    std::string get_missions_path();

    /**
     * @brief parse the content of a missions file
     * @throw mantis::runtime_error if anything is wrong with it, including fields that we don't know: they would be
     * lost the next time it is saved
     */
    mission_data parse_missions(const std::string& content);

    //! the opposite of parse_missions
    std::string dump_missions(const mission_data& data);

    //! @throw mantis::runtime_error describing the first problem, i.e. a mission whose SDR doesn't exist
    void validate_missions(const mission_data& data);

    //! files that tx channels of the SDR overwrite. Empty if it uses sockets
    std::vector<std::string> get_virtual_tx_files(const virtual_sdr& sdr, const std::vector<size_t>& channels);

    /**
     * @brief the missions of a file, and their streams. Every change is saved immediately
     * @note not thread safe. Nothing blocks for long, except for the destructor and saving
     */
    class mission_manager {
      public:
        /**
         * @brief load missions. A file that doesn't exist has none, and is created by the first change
         * @throw mantis::runtime_error if the file can't be read or is invalid. It is left as it is
         */
        explicit mission_manager(std::string path);
        //! stops all missions, and waits for them to end
        ~mission_manager();
        mission_manager(const mission_manager&) = delete;
        mission_manager& operator=(const mission_manager&) = delete;

        [[nodiscard]] const std::string& get_path() const { return this->path; }
        [[nodiscard]] const std::vector<virtual_sdr>& get_sdrs() const { return this->data.sdrs; }
        [[nodiscard]] const std::vector<mission>& get_missions() const { return this->data.missions; }
        //! nullptr if there is none
        [[nodiscard]] const virtual_sdr* find_sdr(const std::string& name) const;
        [[nodiscard]] const mission* find_mission(const std::string& name) const;

        /**
         * @brief add or change an SDR. Missions follow if it is renamed
         * @param old_name the one to change, empty to add a new one
         * @throw mantis::runtime_error if it is invalid, used by a running mission, or can't be saved. Nothing changes
         */
        void set_sdr(const std::string& old_name, const virtual_sdr& sdr);
        //! @throw mantis::runtime_error if a mission uses it, or if it can't be saved
        void remove_sdr(const std::string& name);

        /**
         * @brief add or change a mission
         * @param old_name the one to change, empty to add a new one
         * @throw mantis::runtime_error if it is invalid, running, or can't be saved. Nothing changes
         */
        void set_mission(const std::string& old_name, const mission& mission);
        //! @throw mantis::runtime_error if it is running, or if it can't be saved
        void remove_mission(const std::string& name);

        /**
         * @brief start a mission. The rest happens in the background: whether it worked is up to get_stats
         * @throw mantis::runtime_error if it doesn't exist or already runs, or if it needs a channel or writes to a
         * file that a running mission uses. Running missions are never affected
         */
        void start(const std::string& name);
        //! doesn't wait for it to end. Does nothing if it isn't running
        void stop(const std::string& name);
        void stop_all();

        [[nodiscard]] bool is_active(const std::string& name) const;
        [[nodiscard]] bool is_any_active() const;
        //! state of a mission, or how it ended. All defaults if it never ran
        [[nodiscard]] stream_stats get_stats(const std::string& name) const;

        /**
         * @brief existing files that starting a mission would overwrite, except for those written by missions since the
         * manager was created
         */
        [[nodiscard]] std::vector<std::string> get_overwritten_files(const std::string& name) const;

      private:
        //! validate and save new_data, and only then use it. throws like both
        void commit(mission_data new_data);
        //! @throw mantis::runtime_error if there is no such mission
        [[nodiscard]] const mission& get_mission(const std::string& name) const;
        //! why the mission can't run along with those that are running, empty if it can
        [[nodiscard]] std::string find_conflict(const mission& mission) const;
        //! all files that a mission writes to
        [[nodiscard]] std::vector<std::string> get_written_files(const mission& mission) const;

        std::string path;
        mission_data data;
        std::map<std::string, std::unique_ptr<stream>> streams; // by mission name, only of those that ever ran
        std::set<std::string> own_files;                        // written since we were created
    };
} // namespace mantis::engine
