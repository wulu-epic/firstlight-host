#pragma once

namespace fl::tool {

// `flpkg pfs probe <pkg>` / `flpkg pfs decrypt <pkg> <out>` — see usage text.
int CmdPfs(int argc, char** argv);

}  // namespace fl::tool
