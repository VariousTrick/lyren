#include "spotify/client.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>
#include <limits>
#include <string_view>
#include <vector>

#include <glaze/glaze.hpp>

#include "core/json.hpp"
#include "net/fetch.hpp"

namespace lyren::spotify {

    namespace {
        using Json = json::Value;

        std::string normalized_url(std::string_view url) {
            std::string out(url);
            while (!out.empty() && out.back() == '/') {
                out.pop_back();
            }
            return out;
        }

        std::vector<std::string> auth_headers(std::string_view token) {
            std::vector<std::string> headers;
            if (!token.empty()) {
                headers.push_back("Authorization: Bearer " + std::string(token));
            }
            return headers;
        }

        std::optional<crypto::Aes128Key> parse_key(std::string_view hex) {
            if (hex.size() != 32) {
                return std::nullopt;
            }
            crypto::Aes128Key key{};
            for (size_t i = 0; i < key.size(); ++i) {
                unsigned value = 0;
                const auto [end, error] = std::from_chars(hex.data() + i * 2, hex.data() + i * 2 + 2, value, 16);
                if (error != std::errc{} || end != hex.data() + i * 2 + 2) {
                    return std::nullopt;
                }
                key[i] = static_cast<unsigned char>(value);
            }
            return key;
        }

        std::string service_error(const Json &value, long status) {
            const auto &error = json::field(value, "error");
            const std::string message = json::text(error, "message");
            if (!message.empty()) {
                return message;
            }
            return std::format("Spotify service returned HTTP {}", status);
        }

        Result<Track> parse_track(const Json &value) {
            Track track{.source = Source::spotify};
            track.id = json::text(value, "id");
            track.title = json::text(value, "title");
            track.artist = json::text(value, "artist");
            if (track.id.empty() || track.title.empty()) {
                return std::unexpected("Spotify service returned incomplete track details");
            }
            const auto &album = json::field(value, "album");
            track.album = json::text(album, "name");
            track.album_id = json::text(album, "id");
            track.cover = json::text(value, "cover");
            const auto duration = json::number(json::field(value, "duration_ms"));
            track.duration = static_cast<uint32_t>(std::clamp(duration / 1000.0, 0.0, double(std::numeric_limits<uint32_t>::max())));
            for (const auto &artist : json::array(json::field(value, "artists"))) {
                track.artists.push_back({json::text(artist, "id"), json::text(artist, "name")});
            }
            if (track.artist_id.empty() && !track.artists.empty()) {
                track.artist_id = track.artists.front().id;
            }
            if (track.artist.empty()) {
                for (const auto &artist : track.artists) {
                    if (!track.artist.empty()) {
                        track.artist += " / ";
                    }
                    track.artist += artist.name;
                }
            }
            return track;
        }

        Result<Health> parse_health(const Json &value) {
            Health health{.logged_in = json::boolean(json::field(value, "logged_in"))};
            const auto &account = json::field(value, "account");
            health.name = json::text(account, "name");
            health.avatar = json::text(account, "avatar");
            return health;
        }

        Result<Stream> parse_stream(const Json &value) {
            Stream stream;
            stream.url = json::text(value, "url");
            stream.level = json::text(value, "format");
            const auto key = parse_key(json::text(value, "key_hex"));
            if (stream.url.empty() || stream.level.empty() || !key) {
                return std::unexpected("Spotify service returned an incomplete audio stream");
            }
            stream.decrypt_key = *key;
            stream.cipher = Cipher::spotify_ogg;
            stream.skip = static_cast<uint32_t>(std::max(0, json::count(json::field(value, "skip"))));
            return stream;
        }
    } // namespace

    Client::Client(Loop &loop, net::Http &http)
    : loop_(loop),
      http_(http) {}

    Task<Result<Health>> Client::health(std::string_view service_url, std::string_view service_token) {
        auto headers = auth_headers(service_token);
        auto response = co_await net::fetch_retry(loop_, http_, {.url = normalized_url(service_url) + "/health", .headers = std::move(headers)}, net::Retry::network);
        if (!response.error.empty()) {
            co_return std::unexpected("Spotify service is not running; start it and try again");
        }
        Json value;
        if (glz::read_json(value, response.body) || !value.is_object()) {
            co_return std::unexpected("Spotify service returned invalid JSON");
        }
        if (!json::boolean(json::field(value, "ok"))) {
            co_return std::unexpected(service_error(value, response.status));
        }
        if (response.status < 200 || response.status >= 300) {
            co_return std::unexpected(service_error(value, response.status));
        }
        co_return parse_health(json::field(value, "data"));
    }

    Task<Result<Resolved>> Client::resolve(std::string_view track_uri, std::optional<int> bitrate, std::string_view service_url, std::string_view service_token) {
        const std::string body = std::format(R"({{"track":"{}","bitrate":{}}})", track_uri, bitrate.value_or(320));
        auto headers = auth_headers(service_token);
        headers.push_back("Content-Type: application/json");
        auto response =
            co_await net::fetch_retry(loop_, http_, {.url = normalized_url(service_url) + "/resolve", .body = body, .headers = std::move(headers)}, net::Retry::network);
        if (!response.error.empty()) {
            co_return std::unexpected("Spotify service is not running; start it and try again");
        }
        Json value;
        if (glz::read_json(value, response.body) || !value.is_object()) {
            co_return std::unexpected("Spotify service returned invalid JSON");
        }
        if (!json::boolean(json::field(value, "ok"))) {
            co_return std::unexpected(service_error(value, response.status));
        }
        if (response.status < 200 || response.status >= 300) {
            co_return std::unexpected(service_error(value, response.status));
        }
        const auto &data = json::field(value, "data");
        auto track = parse_track(json::field(data, "track"));
        if (!track) {
            co_return std::unexpected(track.error());
        }
        auto stream = parse_stream(json::field(data, "stream"));
        if (!stream) {
            co_return std::unexpected(stream.error());
        }
        co_return Resolved{.track = std::move(*track), .stream = std::move(*stream)};
    }

} // namespace lyren::spotify
