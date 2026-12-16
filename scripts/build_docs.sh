#!/usr/bin/env bash
# Builds the documentation site into docs/_site. Pass --serve to view it afterwards.
set -euo pipefail

cd "$(dirname "$0")/.."

for tool in dotnet docfx doxygen; do
  command -v "$tool" > /dev/null || { echo "$tool not found (docfx: dotnet tool install -g docfx --version 2.81.0)" >&2; exit 1; }
done

rm -rf docs/_site docs/_api

dotnet restore dotnet/Sbx.Core/Sbx.Core.csproj

# DocFX goes first, Doxygen writes into the site folder it creates.
docfx docs/docfx.json
doxygen docs/Doxyfile

# The C++ main page is the README, which links to the images and the license.
cp -r images docs/_site/cpp/images
cp LICENSE docs/_site/cpp/LICENSE

if [[ "${1:-}" == "--serve" ]]; then
  docfx serve docs/_site
else
  echo "Site written to docs/_site"
fi
