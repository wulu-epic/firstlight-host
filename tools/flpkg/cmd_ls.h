#pragma once
namespace fl::tool {
// `flpkg pfs ls <image.dec> [path]`
// Full chain on a decrypted outer PFS image (no intermediate extraction —
// the PFSC stream is read through a volume-file source): lists the game
// tree (rooted at "uroot", narrowed by an optional tree-relative path) as
// `type size magic path` lines; magic = first 4 content bytes in hex.
int CmdLs(int argc, char** argv);
}  // namespace fl::tool
