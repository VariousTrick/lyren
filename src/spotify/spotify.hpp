#pragma once

#include "core/string_map.hpp"
#include "media/provider.hpp"
#include "spotify/client.hpp"

namespace lyren::spotify {

    // Spotify is accountless from Lyren's point of view: the local service owns the Spotify session.
    // Phase 1 exposes direct track links and playback; search and library pages are added later.
    class Spotify final : public Provider {
    public:
        Spotify(Loop &loop, net::Http &http);

        StringMap<std::string> &session() override {
            return session_;
        }
        void on_session_changed(std::move_only_function<void()> changed) override {
            on_session_ = std::move(changed);
        }
        Task<Result<void>> initialize() override;
        Task<Result<void>> import_session(std::string json) override;
        Task<SessionCheck> check_session(std::string json) override;
        bool logged_in() const override {
            return logged_in_;
        }
        Task<Result<Account>> account() override;
        Task<void> logout() override;

        Task<Result<Batch>> search(std::string query, SearchKind kind, int offset, int limit) override;
        Task<Result<Stream>> stream(Track track, Quality quality) override;
        Task<Result<std::vector<LyricLine>>> lyrics(Track track) override;
        Task<Result<std::vector<Track>>> tracks(Card card) override;
        Task<Result<Track>> track_detail(std::string id) override;
        Task<Result<AlbumInfo>> album(std::string id) override;
        Task<Result<ArtistInfo>> artist(std::string id) override;
        Task<Result<Batch>> artist_songs(std::string id, int offset) override;
        Task<Result<Batch>> artist_albums(std::string id, int offset) override;
        Task<Result<std::vector<std::pair<std::string, std::string>>>> artist_intro(std::string id) override;
        Task<Result<PlaylistInfo>> playlist(Card card) override;
        Task<Result<std::pair<Card, std::vector<Card>>>> user_playlists(std::string uid) override;
        Task<Result<std::vector<std::string>>> liked_ids(std::string uid) override;
        Task<Result<void>> like(Track track, bool on) override;

    private:
        Client client_;
        StringMap<std::string> session_;
        std::move_only_function<void()> on_session_;
        bool logged_in_ = false;
        std::string account_name_, account_avatar_;
    };

} // namespace lyren::spotify
