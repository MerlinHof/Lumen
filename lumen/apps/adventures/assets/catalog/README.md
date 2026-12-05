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
