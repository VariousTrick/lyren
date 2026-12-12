#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "core/loop.hpp"
#include "core/result.hpp"
#include "core/task.hpp"
#include "media/lyrics.hpp"
#include "media/types.hpp"
#include "net/http.hpp"

namespace lyren::spotify {

    struct Health {
        bool logged_in = false;
        std::string name;
        std::string avatar;
    };

    struct Resolved {
        Track track;
        Stream stream;
    };

    struct SearchResult {
        std::vector<Track> tracks;
        int total = 0;
        int next_offset = -1;
    };

    // Minimal client for the local Spotify service. Lyren never talks to Spotify directly; this service
    // only returns track metadata and an audio URL/key pair that the player decrypts itself.
    class Client {
    public:
        Client(Loop &loop, net::Http &http);

        Task<Result<Health>> health(std::string_view service_url, std::string_view service_token);
        Task<Result<SearchResult>> search(std::string_view query, int offset, int limit, std::string_view service_url, std::string_view service_token);
        Task<Result<Track>> track(std::string_view id, std::string_view service_url, std::string_view service_token);
        Task<Result<std::vector<LyricLine>>> lyrics(std::string_view id, std::string_view service_url, std::string_view service_token);
        Task<Result<Resolved>> resolve(std::string_view track_uri, std::optional<int> bitrate, std::string_view service_url, std::string_view service_token);

    private:
        Loop &loop_;
        net::Http &http_;
    };

} // namespace lyren::spotify
