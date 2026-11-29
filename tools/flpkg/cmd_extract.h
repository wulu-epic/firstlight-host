#pragma once
namespace fl::tool {
// `flpkg pfs extract <image.dec> <outDir> [--file <path>]`
// Full chain on a decrypted outer PFS image: extracts pfs_image.dat (PFSC),
// opens the inner PFS, and extracts the game tree (rooted at "uroot").
// --file extracts a single tree-relative path instead of everything.
int CmdExtract(int argc, char** argv);
}  // namespace fl::tool
