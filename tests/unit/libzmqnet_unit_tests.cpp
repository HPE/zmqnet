/*
 * Copyright 2021 Hewlett Packard Enterprise Development LP.
 *
 * Unpublished Proprietary Information.
 * This unpublished work is protected to trade secret, copyright and other laws.
 * Except as permitted by contract or express written permission of Hewlett Packard Enterprise Development LP.,
 * no part of this work or its content may be used, reproduced or disclosed
 * in any form.
 */

#include "gtest/gtest.h"

#include "zmqnet.hpp"
#include "libzmqnet/libzmqnet.hpp"

#include <vector>

class ZmqnetUnitTest : public ::testing::Test
{
protected:
	ZmqnetUnitTest()
	{}

	~ZmqnetUnitTest() override
	{}
};

TEST_F(ZmqnetUnitTest, ByteArrayTest)
{
	// Test byte array from C string
	{ auto const c_string = "zmqnet";
		auto const c_string_len = ::strlen(c_string) + 1;

		auto const c_string_array = zmqnet::make_ByteArray(c_string, c_string_len);

		EXPECT_EQ(c_string_len, c_string_array.size());
		EXPECT_EQ(::strncmp(c_string, (char const*)c_string_array.begin(), c_string_len), 0);
	}

	// Test byte array from byte buffer
	{ unsigned char buf[] = {0x00, 0xff, 0x00};
		auto const buf_len = sizeof(buf);

		auto const buf_array = zmqnet::make_ByteArray(buf, buf_len);

		EXPECT_EQ(buf_len, buf_array.size());
		EXPECT_EQ(::memcmp(buf, buf_array.begin(), buf_len), 0);
	}
}

TEST_F(ZmqnetUnitTest, UnalignedFlatArrayMessageReaderTest)
{
	capnp::MallocMessageBuilder builder;
	auto request = builder.initRoot<TopologyRequest>();
	request.setNodeHostname("testhost");

	auto const words = capnp::messageToFlatArray(builder);
	auto const bytes = words.asBytes();

	// Buffer with room to offset the message by one byte
	auto buf = std::vector<kj::byte>(bytes.size() + alignof(capnp::word));

	// Aligned input is read in place without copying
	{ auto* const alignedStart = buf.data();
		ASSERT_TRUE(reinterpret_cast<uintptr_t>(alignedStart) % alignof(capnp::word) == 0);
		::memcpy(alignedStart, bytes.begin(), bytes.size());

		auto reader = zmqnet::UnalignedFlatArrayMessageReader{kj::arrayPtr(alignedStart, bytes.size())};
		EXPECT_TRUE(reader.getRoot<TopologyRequest>().getNodeHostname() == "testhost");

		auto* const segment = reinterpret_cast<kj::byte const*>(reader.getSegment(0).begin());
		EXPECT_TRUE((segment >= buf.data()) && (segment < buf.data() + buf.size()));
	}

	// Unaligned input is copied into aligned storage
	{ auto* const unalignedStart = buf.data() + 1;
		ASSERT_TRUE(reinterpret_cast<uintptr_t>(unalignedStart) % alignof(capnp::word) != 0);
		::memcpy(unalignedStart, bytes.begin(), bytes.size());

		auto reader = zmqnet::UnalignedFlatArrayMessageReader{kj::arrayPtr(unalignedStart, bytes.size())};
		EXPECT_TRUE(reader.getRoot<TopologyRequest>().getNodeHostname() == "testhost");

		auto* const segment = reinterpret_cast<kj::byte const*>(reader.getSegment(0).begin());
		EXPECT_TRUE(reinterpret_cast<uintptr_t>(segment) % alignof(capnp::word) == 0);
		EXPECT_TRUE((segment < buf.data()) || (segment >= buf.data() + buf.size()));
	}

	// A size that is not a whole number of words is copied and zero-padded,
	// not truncated: the message still parses with its content intact
	{ auto oddBuf = std::vector<kj::byte>(bytes.size() + 3);
		memcpy(oddBuf.data(), bytes.begin(), bytes.size());

		auto reader = zmqnet::UnalignedFlatArrayMessageReader{
			kj::arrayPtr(oddBuf.data(), oddBuf.size())};
		EXPECT_TRUE(reader.getRoot<TopologyRequest>().getNodeHostname() == "testhost");

		auto* const segment = reinterpret_cast<kj::byte const*>(reader.getSegment(0).begin());
		EXPECT_TRUE((segment < oddBuf.data()) || (segment >= oddBuf.data() + oddBuf.size())); // copied out
	}

	// ReaderStorage reads a tagged zmq message, including reader reconstruction on move
	{ auto tagged = net::builderToTaggedMessage(0x42, builder);
		auto const taggedBytes = tagged.asBytes();

		auto storage = net::ReaderStorage{zmq::message_t{taggedBytes.begin(), taggedBytes.size()}};
		auto moved = std::move(storage);

		EXPECT_EQ(moved.getTag(), 0x42);
		EXPECT_TRUE(moved.getRoot<TopologyRequest>().getNodeHostname() == "testhost");
	}
}

TEST_F(ZmqnetUnitTest, SyncBackendParamsTest)
{
	// Test no additional backend parameters
	{ char const* backend_argv[] = { "argv0", "0", "controlEndpoint", "dataEndpoint", "publicKey", "1",
		"2", "12345", "a.out", nullptr };
		auto const backend_argc = (sizeof(backend_argv) / sizeof(backend_argv[0])) - 1;

		auto const [beParams, rest_argc, rest_argv] =
			zmqnet::SyncBackend::getParams(backend_argc, backend_argv);

		EXPECT_EQ((int)beParams.authType, 0);
		EXPECT_EQ(beParams.upstreamControlEndpoint, "controlEndpoint");
		EXPECT_EQ(beParams.upstreamDataEndpoint, "dataEndpoint");
		EXPECT_EQ(beParams.upstreamPublicKey, "publicKey");
		EXPECT_EQ(beParams.node_id, 1);
		EXPECT_EQ(beParams.rank_id, 2);
		EXPECT_EQ(beParams.target_pid, 12345);

		EXPECT_EQ(rest_argc, 1);
		EXPECT_EQ(rest_argv[0], "a.out");
		EXPECT_EQ(rest_argv[1], nullptr);
	}

	// Test additional backend parameters
	{ char const* backend_argv[] = { "argv0", "0", "controlEndpoint", "dataEndpoint", "publicKey", "1",
		"2", "12345", "a.out", "argv1", "argv2", nullptr };
		auto const backend_argc = (sizeof(backend_argv) / sizeof(backend_argv[0])) - 1;

		auto const [beParams, rest_argc, rest_argv] =
			zmqnet::SyncBackend::getParams(backend_argc, backend_argv);

		EXPECT_EQ((int)beParams.authType, 0);
		EXPECT_EQ(beParams.upstreamControlEndpoint, "controlEndpoint");
		EXPECT_EQ(beParams.upstreamDataEndpoint, "dataEndpoint");
		EXPECT_EQ(beParams.upstreamPublicKey, "publicKey");
		EXPECT_EQ(beParams.node_id, 1);
		EXPECT_EQ(beParams.rank_id, 2);
		EXPECT_EQ(beParams.target_pid, 12345);

		EXPECT_EQ(rest_argc, 3);
		EXPECT_EQ(rest_argv[0], "a.out");
		EXPECT_EQ(rest_argv[1], "argv1");
		EXPECT_EQ(rest_argv[2], "argv2");
		EXPECT_EQ(rest_argv[3], nullptr);
	}
}

int main(int argc, char **argv)
{
	::testing::InitGoogleTest(&argc, argv);
	return RUN_ALL_TESTS();
}
