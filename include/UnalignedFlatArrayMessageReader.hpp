/*
 * Copyright 2026 Hewlett Packard Enterprise Development LP.
 */

#pragma once

#include <cstdint>
#include <cstring>

#include <capnp/serialize.h>

namespace zmqnet
{

// Reads a message from a byte array: word-aligned whole-word buffers are read
// in place without copying; otherwise the bytes are copied into aligned
// storage, rounded up to whole words with zero padding so no input is lost.
// Equivalent to the byte-array constructor added to capnp::FlatArrayMessageReader
// on capnproto's v2 branch (commit 1aa93fd3, unreleased as of v1.5.0). Replaces
// capnp::UnalignedFlatArrayMessageReader, which only existed in pre-0.8
// development commits and was removed upstream (commit 3f0fee61) because
// reading unaligned data in place is undefined behavior.
class UnalignedFlatArrayMessageReader: public capnp::FlatArrayMessageReader
{
public:
	UnalignedFlatArrayMessageReader(kj::ArrayPtr<kj::byte const> bytes,
			capnp::ReaderOptions options = capnp::ReaderOptions())
		: UnalignedFlatArrayMessageReader{copyIfUnaligned(bytes), bytes, options}
	{}

private:
	// Delegation target: the aligned copy (when one is needed) is made before
	// the base class parses it, then retained by moving it into m_ownedWords.
	// kj::Array moves do not relocate the heap buffer, so the base class's
	// segment pointers into the copy remain valid.
	UnalignedFlatArrayMessageReader(kj::Array<capnp::word> ownedWords,
			kj::ArrayPtr<kj::byte const> bytes, capnp::ReaderOptions options)
		: capnp::FlatArrayMessageReader{wordView(ownedWords, bytes), options}
		, m_ownedWords{kj::mv(ownedWords)}
	{}

	static kj::Array<capnp::word> copyIfUnaligned(kj::ArrayPtr<kj::byte const> bytes)
	{
		if (bytes.size() == 0 ||
			(reinterpret_cast<uintptr_t>(bytes.begin()) % alignof(capnp::word) == 0 &&
			 bytes.size() % sizeof(capnp::word) == 0)) {
			return nullptr; // Aligned whole words, read in place without copying
		}

		// Round the word count up so a trailing partial word is preserved
		// rather than truncated by integer division. heapArray does not zero
		// trivially-constructible elements, so zero the padding bytes after
		// the copied input.
		auto const wordCount = (bytes.size() + sizeof(capnp::word) - 1) / sizeof(capnp::word);
		auto words = kj::heapArray<capnp::word>(wordCount);
		words.back() = capnp::word{}; // ensure padding is zero'd out
		memcpy(words.begin(), bytes.begin(), bytes.size());
		return words;
	}

	static kj::ArrayPtr<capnp::word const> wordView(
		kj::Array<capnp::word> const& ownedWords, kj::ArrayPtr<kj::byte const> bytes)
	{
		if (ownedWords != nullptr) {
			return ownedWords;
		}
		// No copy was made, so the input is aligned whole words: exact division
		return kj::arrayPtr(reinterpret_cast<capnp::word const*>(bytes.begin()),
			bytes.size() / sizeof(capnp::word));
	}

	kj::Array<capnp::word> m_ownedWords;
};

} // namespace zmqnet
