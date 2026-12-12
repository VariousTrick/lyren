#include "spotify/spotify.hpp"

#include <format>

namespace lyren::spotify {

    namespace {
        std::string track_uri(std::string_view id) {
            return id.starts_with("spotify:") ? std::string(id) : std::format("spotify:track:{}", id);
        }

        int bitrate_for(Quality quality) {
            switch (quality) {
                case Quality::standard:
                    return 96;
                case Quality::higher:
                    return 160;
                case Quality::exhigh:
                case Quality::lossless:
                case Quality::hires:
                    return 320;
            }
            return 320;
        }
    } // namespace

    Spotify::Spotify(Loop &loop, net::Http &http)
    : client_(loop, http) {
        capabilities.search = {false, false, false, false, false};
        capabilities.accounts = false;
    }

    Task<Result<void>> Spotify::initialize() {
        co_return Result<void>{};
    }

    Task<Result<Batch>> Spotify::search(std::string, SearchKind, int, int) {
        co_return std::unexpected("Spotify search is not available yet");
    }

    Task<Result<Stream>> Spotify::stream(Track track, Quality quality) {
        auto resolved = co_await client_.resolve(track_uri(track.id), bitrate_for(quality));
        if (!resolved) {
            co_return std::unexpected(resolved.error());
        }
        co_return std::move(resolved->stream);
    }

    Task<Result<std::vector<LyricLine>>> Spotify::lyrics(Track) {
        co_return std::vector<LyricLine>{};
    }

    Task<Result<std::vector<Track>>> Spotify::tracks(Card) {
        co_return std::unexpected("Spotify browsing is not available yet");
    }

    Task<Result<Track>> Spotify::track_detail(std::string id) {
        auto resolved = co_await client_.resolve(track_uri(id), 320);
        if (!resolved) {
            co_return std::unexpected(resolved.error());
        }
        co_return std::move(resolved->track);
    }

} // namespace lyren::spotify
