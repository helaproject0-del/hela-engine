# Player character animation sources

The default player is the rigged UE4 mannequin FBX supplied by the project owner. That FBX contains a skin and 4 skinned meshes, but no animation stacks, so the runtime retargets the animation sources below onto its skeleton.

## Animation packs

- `UAL1_Standard.fbx` — 43 clips
- `UAL2_Standard.fbx` — 43 clips
- Total: 86 clips, including idle, walk, sprint, jump, spell, melee, hit, death, and interaction motions.

Both Standard packs are by Quaternius and are released under CC0 1.0. The original license text is in `LICENSE.txt`.

Sources:

- https://quaternius.itch.io/universal-animation-library
- https://quaternius.itch.io/universal-animation-library-2

The source ZIP archives were checked against these SHA-256 values before extracting the FBX files:

- UAL1 Standard ZIP: `cc73fc4e495b82958207316596317a3f40b9fa38065bde1027937452da537724`
- UAL2 Standard ZIP: `4008ea208a604773a2b2177d965f0f5d3195498b5bf838c3f5785d68e95f2a68`

The project owner's mannequin files remain subject to the license supplied with that model.