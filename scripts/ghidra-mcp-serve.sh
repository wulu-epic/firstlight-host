#!/usr/bin/env bash
# GhidraMCP headless server (LaurieWired/GhidraMCP 2.0) for the FLPort project.
#
# Preferred use: do not run this manually. The server is registered as a stdio
# MCP server in ~/.pi/agent/mcp.json ("ghidra" entry); the agent host launches
# and owns it per session. This script is for ad-hoc interactive use, e.g. to
# poke the project with raw JSON-RPC over HTTP:
#
#   scripts/ghidra-mcp-serve.sh streamable-http 8081
#   # then POST initialize + tools/call to http://127.0.0.1:8081/mcp
#
# Requires: uv (uvx), JDK 25 (JAVA_HOME below), Ghidra 12.2 install dir.
# The GhidraMCP extension jar is version-locked to Ghidra 12.1.4 but loads
# cleanly in 12.2 (verified 2026-12-06).
set -euo pipefail

GHIDRA_INSTALL_DIR="${GHIDRA_INSTALL_DIR:-C:/Users/cente/Downloads/ghidra_12.2_PUBLIC_20261016/ghidra_12.2_PUBLIC}"
EXTENSION_JAR="${GHIDRA_EXTENSION_JAR:-$GHIDRA_INSTALL_DIR/Extensions/Ghidra/GhidraMCP/lib/GhidraMCP.jar}"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BINARY="${GHIDRA_BINARY:-$REPO_ROOT/build-clang/ghidra_eboot.elf}"
PROJECT_DIR="${GHIDRA_PROJECT_DIR:-$REPO_ROOT/build-clang/ghidra_proj}"
PROJECT_NAME="${GHIDRA_PROJECT_NAME:-FLPort}"
TRANSPORT="${1:-stdio}"
PORT="${2:-8081}"

export JAVA_HOME="${JAVA_HOME:-C:/Program Files/Eclipse Adoptium/jdk-25.0.5.10002-hotspot}"
export GHIDRA_INSTALL_DIR

exec uvx --python 3.13 \
  --from "ghidra-mcp[headless] @ git+https://github.com/LaurieWired/GhidraMCP" \
  ghidra-mcp \
  --headless \
  --binary "$BINARY" \
  --project "$PROJECT_DIR" \
  --project-name "$PROJECT_NAME" \
  --extension-jar "$EXTENSION_JAR" \
  --ready-timeout 240 \
  --transport "$TRANSPORT" \
  $( [ "$TRANSPORT" != "stdio" ] && echo --mcp-host 127.0.0.1 --mcp-port "$PORT" )
