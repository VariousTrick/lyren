#pragma once

#include "media/provider.hpp"
#include "spotify/client.hpp"

namespace lyren::spotify {

    // Spotify is accountless from Lyren's point of view: the local service owns the Spotify session.
    // Phase 1 exposes direct track links and playback; search and library pages are added later.
    class Spotify final : public Provider {
    public:
        Spotify(Loop &loop, net::Http &http);

        Task<Result<void>> initialize() override;
        Task<Result<Batch>> search(std::string query, SearchKind kind, int offset, int limit) override;
        Task<Result<Stream>> stream(Track track, Quality quality) override;
        Task<Result<std::vector<LyricLine>>> lyrics(Track track) override;
        Task<Result<std::vector<Track>>> tracks(Card card) override;
        Task<Result<Track>> track_detail(std::string id) override;

    private:
        Client client_;
    };

} // namespace lyren::spotify
