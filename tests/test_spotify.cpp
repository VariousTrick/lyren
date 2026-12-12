#include <doctest/doctest.h>

#include <format>
#include <string>

#include "async.hpp"
#include "http_server.hpp"
#include "spotify/client.hpp"
#include "temp_dir.hpp"

using namespace lyren;

namespace {
    using test::run;

    constexpr std::string_view track_id = "4uLU6hMCjMI75M1A2tKUQC";
    constexpr std::string_view key_hex = "d05ce1c0fb396e603be0e7c15934941f";

    std::string resolve_body() {
        return std::string(R"({"ok":true,"data":{"track":{)") +
               R"("id":")" + std::string(track_id) + R"(","uri":"spotify:track:)" + std::string(track_id) +
               R"(","title":"Never Gonna Give You Up","artist":"Rick Astley","artists":[{"id":"artist","name":"Rick Astley"}],"album":{"id":"album","name":"Whenever You Need Somebody"},"cover":"https://i.scdn.co/image/x","duration_ms":213560,"explicit":false,"playable":true},)" +
               R"("stream":{"url":"https://audio.example/x","key_hex":")" + std::string(key_hex) +
               R"(","format":"OGG_VORBIS_320","skip":167}}})";
    }
} // namespace

TEST_CASE("Spotify client maps the local service resolve response") {
    test::ScopedEnv token("LYREN_SPOTIFY_SERVICE_TOKEN", "test-token");
    test::Server server([](std::string_view request) {
        CHECK(request.starts_with("POST /resolve HTTP/1.1"));
        CHECK(request.contains("Authorization: Bearer test-token"));
        return test::ok(resolve_body());
    });
    test::ScopedEnv actual_url("LYREN_SPOTIFY_SERVICE_URL", server.url().c_str());

    Loop loop;
    net::Http http;
    spotify::Client client{loop, http};
    auto result = run(loop, client.resolve("spotify:track:4uLU6hMCjMI75M1A2tKUQC", 320));
    REQUIRE(result);
    CHECK(result->track.source == Source::spotify);
    CHECK(result->track.id == track_id);
    CHECK(result->track.title == "Never Gonna Give You Up");
    CHECK(result->track.artist == "Rick Astley");
    CHECK(result->track.album == "Whenever You Need Somebody");
    CHECK(result->track.duration == 213);
    CHECK(result->stream.url == "https://audio.example/x");
    CHECK(result->stream.level == "OGG_VORBIS_320");
    CHECK(result->stream.cipher == Cipher::spotify_ogg);
    CHECK(result->stream.skip == 167);
    REQUIRE(result->stream.decrypt_key);
    CHECK(std::format("{:02x}", (*result->stream.decrypt_key)[0]) == "d0");
}

TEST_CASE("Spotify client reports a service error") {
    test::ScopedEnv token("LYREN_SPOTIFY_SERVICE_TOKEN", "");
    test::Server server([](std::string_view) {
        return test::ok(R"({"ok":false,"error":{"code":"auth_required","message":"Spotify session expired"}})");
    });
    test::ScopedEnv url("LYREN_SPOTIFY_SERVICE_URL", server.url().c_str());

    Loop loop;
    net::Http http;
    spotify::Client client{loop, http};
    auto result = run(loop, client.resolve("spotify:track:4uLU6hMCjMI75M1A2tKUQC", 320));
    REQUIRE_FALSE(result);
    CHECK(result.error() == "Spotify session expired");
}
