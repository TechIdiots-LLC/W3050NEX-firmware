# Vendored third-party sources

## stb_image.h
- **Source:** https://github.com/nothings/stb — `stb_image.h` (public domain / MIT).
- **Why:** PNG tile decode (`stbi_load_from_memory`) **and** raw-DEFLATE inflate of the
  gzip'd PMTiles directory (`stbi_zlib_decode_noheader_buffer`) — one dependency covers both,
  so the on-device binaries stay fully static with no zlib/libpng needed.
- Unmodified. Compiled into the on-device tools; the single implementing TU defines
  `STB_IMAGE_IMPLEMENTATION`.
