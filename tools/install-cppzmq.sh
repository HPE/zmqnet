#!/bin/sh
# Install the header-only cppzmq headers from the bundled subproject.
# Invoked by meson.add_install_script with:
#   $1 = cppzmq subproject source directory
#   $2 = configured includedir (relative to prefix)
set -e

src="$1"
includedir="$2"

dest="${MESON_INSTALL_DESTDIR_PREFIX}/${includedir}"

mkdir -p "${dest}"
cp "${src}/zmq.hpp" "${src}/zmq_addon.hpp" "${dest}/"
