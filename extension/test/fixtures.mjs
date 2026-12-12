// Respuestas InnerTube sintéticas con la forma de las de YouTube Music (playlist + sugerencias + continuación).
const runs = (...t) => ({ runs: t.map((text) => ({ text })) });
export const ytItem = (videoId, title, artist, album, dur, extra = {}) => ({
  musicResponsiveListItemRenderer: {
    playlistItemData: { videoId, playlistSetVideoId: "x" + videoId },
    flexColumns: [
      { musicResponsiveListItemFlexColumnRenderer: { text: runs(title) } },
      { musicResponsiveListItemFlexColumnRenderer: { text: runs(...artist) } },
      { musicResponsiveListItemFlexColumnRenderer: { text: runs(album) } },
    ],
    fixedColumns: [{ musicResponsiveListItemFixedColumnRenderer: { text: runs(dur) } }],
    ...extra,
  },
});
const cont = (token) => ({ continuationItemRenderer: { continuationEndpoint: { continuationCommand: { token } } } });

export const ytFirst = {
  contents: {
    twoColumnBrowseResultsRenderer: {
      tabs: [{ tabRenderer: { content: { sectionListRenderer: { contents: [{ musicResponsiveHeaderRenderer: { title: runs("Carreras UG2") } }] } } } }],
      secondaryContents: {
        sectionListRenderer: {
          contents: [
            {
              musicPlaylistShelfRenderer: {
                contents: [
                  ytItem("aaaaaaaaaa1", "Riders on the Storm", ["Snoop Dogg", " & ", "The Doors"], "Riders", "3:49"),
                  ytItem("aaaaaaaaaa2", "No disponible", ["X"], "Y", "1:00", { musicItemRendererDisplayPolicy: "MUSIC_ITEM_RENDERER_DISPLAY_POLICY_GREY_OUT" }),
                  ytItem("aaaaaaaaaa3", "Lose Control", ["Felix"], "UG2", "1:02:03"),
                  cont("TOKEN1"),
                ],
              },
            },
            // Sugerencias de YouTube Music: NO son de la playlist.
            { musicShelfRenderer: { title: runs("Sugerencias"), contents: [ytItem("zzzzzzzzzz1", "Sugerida", ["Otro"], "Z", "2:00")] } },
          ],
        },
      },
    },
  },
};
export const ytSecond = {
  onResponseReceivedActions: [
    { appendContinuationItemsAction: { continuationItems: [ytItem("aaaaaaaaaa4", "Get Low", ["Lil Jon"], "Kings", "5:34")] } },
  ],
};
