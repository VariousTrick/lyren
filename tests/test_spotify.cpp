#include <doctest/doctest.h>

#include <format>
#include <string>

#include "async.hpp"
#include "http_server.hpp"
#include "spotify/client.hpp"
#include "spotify/spotify.hpp"

using namespace lyren;

namespace {
    using test::run;

    constexpr std::string_view track_id = "4uLU6hMCjMI75M1A2tKUQC";
    constexpr std::string_view key_hex = "d05ce1c0fb396e603be0e7c15934941f";

    std::string resolve_body() {
        return std::string(R"({"ok":true,"data":{"track":{)") + R"("id":")" + std::string(track_id) + R"(","uri":"spotify:track:)" + std::string(track_id) +
               R"(","title":"Never Gonna Give You Up","artist":"Rick Astley","artists":[{"id":"artist","name":"Rick Astley"}],"album":{"id":"album","name":"Whenever You Need Somebody"},"cover":"https://i.scdn.co/image/x","duration_ms":213560,"explicit":false,"playable":true},)" +
               R"("stream":{"url":"https://audio.example/x","key_hex":")" + std::string(key_hex) + R"(","format":"OGG_VORBIS_320","skip":167}}})";
    }
} // namespace

TEST_CASE("Spotify client maps the local service resolve response") {
    test::Server server([](std::string_view request) {
        CHECK(request.starts_with("POST /resolve HTTP/1.1"));
        CHECK(request.contains("Authorization: Bearer test-token"));
        return test::ok(resolve_body());
    });
    Loop loop;
    net::Http http;
    spotify::Client client{loop, http};
    auto result = run(loop, client.resolve("spotify:track:4uLU6hMCjMI75M1A2tKUQC", 320, server.url(), "test-token"));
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
    test::Server server([](std::string_view) {
        return test::ok(R"({"ok":false,"error":{"code":"auth_required","message":"Spotify session expired"}})");
    });
    Loop loop;
    net::Http http;
    spotify::Client client{loop, http};
    auto result = run(loop, client.resolve("spotify:track:4uLU6hMCjMI75M1A2tKUQC", 320, server.url(), ""));
    REQUIRE_FALSE(result);
    CHECK(result.error() == "Spotify session expired");
}

TEST_CASE("Spotify provider saves service settings and validates the account") {
    test::Server server([](std::string_view request) {
        CHECK(request.starts_with("GET /health HTTP/1.1"));
        if (request.contains("Authorization: Bearer saved-token")) {
            return test::ok(
                R"({"ok":true,"data":{"service":"spotify-local","version":"0.1.0","logged_in":true,"account":{"id":"u","name":"Listener","avatar":"https://i.scdn.co/image/x"},"device_name":"spotify-local"}})");
        }
        return test::ok(R"({"ok":true,"data":{"service":"spotify-local","version":"0.1.0","logged_in":false,"device_name":"spotify-local"}})");
    });

    Loop loop;
    net::Http http;
    spotify::Spotify provider{loop, http};
    const std::string settings = std::format(R"({{"service_url":"{}","service_token":"saved-token"}})", server.url());
    REQUIRE(run(loop, provider.import_session(settings)));
    CHECK(provider.logged_in());
    CHECK(provider.session().at("service_url") == server.url());
    CHECK(provider.session().at("service_token") == "saved-token");
    auto account = run(loop, provider.account());
    REQUIRE(account);
    CHECK(account->name == "Listener");

    auto check = run(loop, provider.check_session(settings));
    CHECK(check.signer.state == SessionCheck::State::ok);
    CHECK(check.account.state == SessionCheck::State::ok);

    auto logout = [&]() -> Task<Result<void>> {
        co_await provider.logout();
        co_return Result<void>{};
    };
    REQUIRE(run(loop, logout()));
    CHECK_FALSE(provider.logged_in());
    CHECK(provider.session().empty());
}

TEST_CASE("Spotify client parses search, track and lyrics responses") {
    test::Server server([](std::string_view request) {
        if (request.starts_with("GET /search?")) {
            return test::ok(
                R"({"ok":true,"data":{"items":[{"id":"4uLU6hMCjMI75M1A2tKUQC","uri":"spotify:track:4uLU6hMCjMI75M1A2tKUQC","title":"Never Gonna Give You Up","artist":"Rick Astley","artists":[],"album":{"id":"a","name":"Whenever You Need Somebody"},"cover":"","duration_ms":213560,"explicit":false,"playable":true}],"next":1,"total":1}})");
        }
        if (request.starts_with("GET /tracks/")) {
            return test::ok(
                R"({"ok":true,"data":{"id":"4uLU6hMCjMI75M1A2tKUQC","uri":"spotify:track:4uLU6hMCjMI75M1A2tKUQC","title":"Never Gonna Give You Up","artist":"Rick Astley","artists":[],"album":{"id":"a","name":"Whenever You Need Somebody"},"cover":"","duration_ms":213560,"explicit":false,"playable":true}})");
        }
        if (request.starts_with("GET /lyrics/")) {
            return test::ok(
                R"({"ok":true,"data":{"synced":true,"lines":[{"time_ms":19863,"text":"We're no strangers to love"},{"time_ms":23822,"text":"You know the rules and so do I"}]}})");
        }
        return test::ok(R"({"ok":false,"error":{"code":"not_found","message":"not found"}})");
    });

    Loop loop;
    net::Http http;
    spotify::Client client{loop, http};
    auto search = run(loop, client.search("Never Gonna Give You Up", 0, 1, server.url(), ""));
    REQUIRE(search);
    REQUIRE(search->tracks.size() == 1);
    CHECK(search->tracks[0].title == "Never Gonna Give You Up");
    CHECK(search->total == 1);
    CHECK(search->next_offset == 1);

    auto track = run(loop, client.track("4uLU6hMCjMI75M1A2tKUQC", server.url(), ""));
    REQUIRE(track);
    CHECK(track->album == "Whenever You Need Somebody");

    auto lyrics = run(loop, client.lyrics("4uLU6hMCjMI75M1A2tKUQC", server.url(), ""));
    REQUIRE(lyrics);
    REQUIRE(lyrics->size() == 2);
    CHECK(lyrics->front().time == doctest::Approx(19.863));
    CHECK(lyrics->front().text == "We're no strangers to love");
}
