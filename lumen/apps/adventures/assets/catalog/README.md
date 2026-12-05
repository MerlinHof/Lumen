# Verified Ink Adventures catalog

These are author-published, MIT-licensed works, not LUMEN-written demos.
The source is pinned; the bundled compilations run offline in inkjs 2.4.0
(Ink format 21). Keep each adjacent copyright and license in the package.

- **The Intercept**, inkle Ltd. (2016): [source and license](https://github.com/inkle/the-intercept/tree/2a816b56e61ce4bf02bec1c638074645bdd871e3).
  Compile `Assets/Ink/TheIntercept.ink` (SHA-256 `1d7b5653b689a9da6801bbfaaa3fbd20b0cc47113b28bb1b1774f6cd11e9eea4`).
  The cover adapts the project's `Assets/Textures/Build/icon.png`
  (SHA-256 `27a56a7edb0e6aea899ccfffff908cce6e4a1a1d030f4446588ce0157b21ed4b`):
  composite over white, convert to grayscale, and resize to 320 × 320 with Lanczos.
- **Dark Aisle: A Retail Roguelike**, Nick Bush (2018): [source and license](https://github.com/nbush/ink_roguelike/tree/6f30765d9298a289d205b258d9eed7112e1f682a).
  Compile `ink_roguelike.ink` (SHA-256 `957a43c8e5a4a4668cf540689c2ac4080a9761ef00833cb6dd4672dd5f11d1a9`).

In a development sandbox, unpack `package/dist/ink-full.js` from the official
`inkjs-2.4.0.tgz` (SHA-512 SRI
`sha512-EoPCYESIbMtfI8SqEDZCJwn+A5is0QozMLw250iic1ReJCgZpRKIezWj0VqgRUzAx0f3MmEbsUjY/ILe2815JQ==`).
Pass each UTF-8 source to `new Compiler(source).Compile().ToJson()`, save the
UTF-8 result unchanged, and run `python3 tools/tests/test_adventures.py`.
Only admit works with clear distribution permission and verify an actual
opening, branching choice, and saved resume through the packaged app.

More author-published stories (MIT; only the narrative and explicitly listed art are vendored):

- **It Is An Innkeeper**: [IFcoltransG/innkeeper@4faa001bc6](https://github.com/IFcoltransG/innkeeper/tree/4faa001bc656f52787740ceaa06243fe2f28035e), `story.ink`; MIT `LICENSE.md`; compile-time includes (not separately bundled): characters.ink, relations.ink, generic.ink; vendored SHA-256 `7d060b14b56c262ebbcfcb4b232743c02768162c35a816d3f808e4161ed1c853`.

- **Dream On**: [bobon4uto/dream_on@1dca195c4d](https://github.com/bobon4uto/dream_on/tree/1dca195c4d041fc255228ca8c43a6e609ab454d5), `story.ink`; MIT `LICENSE`; vendored SHA-256 `bc74abfe2e93637f8f0a46041fd5172082294e2b9194237bfc9a55f28f662cfc`.

- **Contra la letra veintidós**: [JumpyLetro/antiu@da7496119f](https://github.com/JumpyLetro/antiu/tree/da7496119fd5dd02c7c050535981b7b7ce67ba5f), `antiu.ink`; MIT `LICENSE`; vendored SHA-256 `27ffae75885f5dbc892ebe9a45badbac32684d7f49e7df80ba08baecbd9dcff6`.

- **Последний кислород**: [ttopnikovroma-rgb/station-7-scenario@734300174f](https://github.com/ttopnikovroma-rgb/station-7-scenario/tree/734300174f4631d0ac43e56a33fd6866c708979d), `main.ink`; MIT `LICENSE`; vendored SHA-256 `7e26802f13c15be30858e72e27b95a06c44f545c6b3085588603f2839de2f11a`.

- **Cold Case**: [olafmoriarty/nokia-jam-6@14a4bd3cfa](https://github.com/olafmoriarty/nokia-jam-6/tree/14a4bd3cfaa42c9f4379d9bdbd9f18043d98c4b7), `src/ink/cold-case-json.json`; MIT `LICENSE`; vendored SHA-256 `ad81636967d22b9cce781554ffe924e933682c89f050a1cf2596618167ba54e5`.

Cold Case uses the author’s title/end assets from the pinned source. Its two custom web image tags were mapped to native image tags. The remaining added stories are text editions (no webpage code, music or additional assets).

For the Innkeeper build, strip any source UTF-8 BOMs and resolve the three
relative includes with the compiler’s `JsonFileHandler`.
