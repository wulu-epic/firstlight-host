#pragma once
#include "crypto/rsa_private.h"

namespace fl::crypto {

// The PUBLIC homebrew "fake mount-image" keyset (generated from LibOrbisPkg's
// Util/Keys.cs — see fake_keyset_data.cpp for provenance). Used to decrypt
// the IMAGE_KEY entry of the user's own fake-pkg dump (ADR-007).
Rsa2048PrivateKey FakeMountImageKey();

// Second PUBLIC homebrew keyset: wraps derived key 3 in the ENTRY_KEYS
// entry (Pkg.cs GetEkpfs chain, docs/formats.md).
Rsa2048PrivateKey PkgDerivedKey3Key();

}  // namespace fl::crypto
