# Reviewed 1.7 native SSR contracts

UnityPlayer SHA-256: `8cb5c3b5714e4dd61c2d4bd10024b506e9273bcf4b15c29df3a5dea0050ec9cc`.
Addresses below are RVAs in that file, used only for offline review/generation.
Runtime uses unique masked signatures and executable-image checks.

- `24caa0` receives self, graph, pass, input, output and wetness, then dispatches
  to full (`24de20`) or low (`1851b8c`) SSR construction. Enable and wetness
  still use input bytes 0 and 3. Width/height remain +4/+8, quality +14.
- Full input/reset at `24de7c` and low input/reset at `1851bf5` call `1f0db0`
  with self, then copy the input fallback texture at +30 to output +4/+c.
- Full quality at `24df6b` branches on quality==4 to `f53fb3`, which copies
  input +4/+8 to the working/output dimensions. Low quality at `1851ced`
  performs the same full-dimension selection. Register allocation and cold
  branch placement changed; widening old masks would not validate these paths.
- ResetSsr (`1f0db0`) and ResetHistory (`1f1790`) preserve their contracts.
- Pyramid builder `40f220` still receives output, graph, pass, input. Its
  dependency setup at `40f45e` reads input source +8; dimensions remain +0/+4.
- RegisterFull `ea8ea0` and RegisterLow `ea9130` still compute pass*0x30,
  store callbacks at +8, and store copied pass data at +10.
- Full and low depth callbacks (`eac211`/`eacee1` contract sites) still read
  depth from pass data +50. Their pass structures and full-resolution controls
  retain the reviewed layout; source replacement is conditional on the existing
  input +90/+b8 guards and matching graph, epoch, pyramid and dimensions.
- AddRead is now `3d0ad0`. Arguments remain graph dependency vector, pointer
  to pass index, unused argument, pointer to mip, pointer to resource handle.
  It appends a 0x20-byte record: pass +0, resource +4, mip +c, -1 at +10,
  flags 0x1f0800 at +14 and 0x80000000 at +18. The new generated contract
  covers these stores, including flags; similar append helpers are unsuitable.
  Current SSR call sites (for example `1853d3f`) pass graph+20 to this helper.

`native_contracts.py --check` finds each of all 15 contracts exactly once.
Vulkan `09411DC1/F60E2DC5/102BAE1F` and DX11
`DA42CB07/4ED659BE/18BD6E91` game shader dumps are byte-identical to 1.6.
No shader source or payload was changed for this repair.
