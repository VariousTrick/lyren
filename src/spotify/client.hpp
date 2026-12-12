#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "core/loop.hpp"
#include "core/result.hpp"
#include "core/task.hpp"
#include "media/types.hpp"
#include "net/http.hpp"

namespace lyren::spotify {

    struct Resolved {
        Track track;
        Stream stream;
    };

    // Minimal client for the local Spotify service. Lyren never talks to Spotify directly; this service
    // only returns track metadata and an audio URL/key pair that the player decrypts itself.
    class Client {
    public:
        Client(Loop &loop, net::Http &http);

        Task<Result<Resolved>> resolve(std::string_view track_uri, std::optional<int> bitrate);

    private:
        Loop &loop_;
        net::Http &http_;
    };

} // namespace lyren::spotify
