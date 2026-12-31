#include "relativistic/core/pcg64.hpp"
#include "relativistic/distributed/cluster_config.hpp"
#include "relativistic/distributed/crypto_channel.hpp"
#include "relativistic/distributed/discovery_service.hpp"
#include "relativistic/distributed/packet_protocol.hpp"
#include "support/test_harness.hpp"
#include "support/engine_scenario.hpp"
#include <array>
#include <chrono>
#include <cstring>
#include <span>
#include <vector>

using namespace Relativistic;
using namespace Relativistic::Distributed;
using namespace Relativistic::Testing;

int main() {
	TestSuite suite("cluster_crypto_protocol", "Validates binary packet layout, X25519 key exchange, ChaCha20-Poly1305 AEAD sealing, and anti-replay constraints.");

	suite.section("Packet Binary Envelopes & CRC32");
	{
		const std::array<uint8_t, 5> sample{'R', 'E', 'L', 'D', 42};
		const uint32_t crc = compute_crc32(sample);
		suite.check(verify_crc32(sample, crc), "CRC32 verification succeeds for matching payload");
		suite.check(!verify_crc32(sample, crc ^ 1U), "CRC32 verification rejects single-bit alteration");

		const PacketEnvelope env = make_envelope(PacketType::HeartbeatPing, 0x12345678, 42, 10, sample);
		suite.check(sizeof(PacketEnvelope) == 48, "PacketEnvelope size is exactly 48 bytes (aligned 16 bytes)");
		suite.check(env.is_valid_magic(), "Magic identifier is 0x52454C44 (RELD)");
		suite.check(env.protocol_version == 1, "Protocol version initialized to 1");
		suite.check(env.payload_bytes == sample.size(), "Envelope payload_bytes matches payload length");
		suite.check(env.payload_crc32 == crc, "Envelope payload_crc32 matches computed CRC32");
		suite.check(validate_envelope_structure(env, 48 + sample.size()), "Envelope structure validation succeeds on exact size");
		suite.check(!validate_envelope_structure(env, 48 + sample.size() - 1), "Envelope structure validation fails on truncated buffer");

		PacketEnvelope bad_magic = env;
		bad_magic.magic_identifier = 0xDEADBEEFU;
		suite.check(!validate_envelope_structure(bad_magic, 48 + sample.size()), "Envelope structure rejects invalid magic identifier");

		PacketEnvelope bad_ver = env;
		bad_ver.protocol_version = 99;
		suite.check(!validate_envelope_structure(bad_ver, 48 + sample.size()), "Envelope structure rejects unsupported protocol version");
	}

	suite.section("X25519 Diffie-Hellman Key Exchange");
	{
		const CryptoKeyPair alice = CryptoChannel::generate_node_identity_keys(0x1122334455667788ULL);
		const CryptoKeyPair bob = CryptoChannel::generate_node_identity_keys(0x99AABBCCDDEEFF00ULL);
		const std::array<uint8_t, 32> shared_token = {0x01, 0x02, 0x03, 0x04};

		CryptoChannel channel_a;
		suite.check(channel_a.perform_handshake_server(bob.public_key, alice.private_key, shared_token), "Alice (Server) computes handshake");

		CryptoChannel channel_b;
		suite.check(channel_b.perform_handshake_client(alice.public_key, bob.private_key, shared_token), "Bob (Client) computes handshake");

		suite.check(channel_a.is_established(), "Alice channel marked as established");
		suite.check(channel_b.is_established(), "Bob channel marked as established");
	}

	suite.section("ChaCha20-Poly1305 AEAD Encrypt & Decrypt");
	{
		CryptoKeyPair alice = CryptoChannel::generate_node_identity_keys(0x1020304050607080ULL);
		CryptoKeyPair bob = CryptoChannel::generate_node_identity_keys(0x0807060504030201ULL);
		std::array<uint8_t, 32> shared_token = {0xAA, 0xBB, 0xCC, 0xDD};

		CryptoChannel channel_tx;
		suite.check(channel_tx.perform_handshake_server(bob.public_key, alice.private_key, shared_token), "Transmitter channel handshake succeeds");

		CryptoChannel channel_rx;
		suite.check(channel_rx.perform_handshake_client(alice.public_key, bob.private_key, shared_token), "Receiver channel handshake succeeds");

		PacketEnvelope header = make_envelope(PacketType::TaskAssignment, 1, 0, 0, std::span<const uint8_t>{});
		std::vector<uint8_t> plaintext(65536);
		Relativistic::Core::PCG64Engine rng(0xDEADBEEF42ULL, 0);
		for (auto& b : plaintext) b = static_cast<uint8_t>(rng() & 0xFF);

		std::vector<uint8_t> ciphertext(plaintext.size());
		std::array<uint8_t, 16> tag{};
		suite.check(channel_tx.encrypt_and_authenticate_packet(header.authenticated_header(), plaintext, ciphertext, tag), "Encryption succeeds on 64KB payload");

		std::vector<uint8_t> decrypted(plaintext.size());
		suite.check(channel_rx.verify_and_decrypt_packet(header.authenticated_header(), 0, ciphertext, tag, decrypted), "Decryption and tag verification succeeds");

		bool match = true;
		for (size_t i = 0; i < plaintext.size(); ++i) {
			if (plaintext[i] != decrypted[i]) {
				match = false;
				break;
			}
		}
		suite.check(match, "Decrypted payload exactly matches original plaintext");

		std::vector<uint8_t> corrupted_cipher = ciphertext;
		corrupted_cipher[1024] ^= 0x01;
		suite.check(!channel_rx.verify_and_decrypt_packet(header.authenticated_header(), 0, corrupted_cipher, tag, decrypted), "Poly1305 rejects corrupted ciphertext");

		PacketEnvelope corrupted_header = header;
		corrupted_header.type = PacketType::NodeDisconnect;
		suite.check(!channel_rx.verify_and_decrypt_packet(corrupted_header.authenticated_header(), 0, ciphertext, tag, decrypted), "Poly1305 rejects AAD modification (header manipulation)");

		suite.check(!channel_rx.verify_and_decrypt_packet(header.authenticated_header(), 0, ciphertext, tag, decrypted), "Anti-replay window rejects duplicate sequence number");

		std::array<uint8_t, 16> empty_tag{};
		const PacketEnvelope empty_header = make_envelope(PacketType::HeartbeatPing, 1, 1, 0, std::span<const uint8_t>{});
		suite.check(channel_tx.encrypt_and_authenticate_packet(empty_header.authenticated_header(), {}, {}, empty_tag), "Empty payload encryption succeeds");
		suite.check(channel_rx.verify_and_decrypt_packet(empty_header.authenticated_header(), 1, {}, empty_tag, {}), "Empty payload decryption and authentication succeeds");

		channel_rx.reset();
		suite.check(!channel_rx.is_established(), "Reset clears established channel state");
		suite.check(!channel_rx.verify_and_decrypt_packet(empty_header.authenticated_header(), 1, {}, empty_tag, {}), "Reset channel rejects subsequent decryption");
	}

	suite.section("Token Mismatch, Channel Isolation & 256-Packet Replay Window");
	{
		const CryptoKeyPair alice = CryptoChannel::generate_node_identity_keys(0x1111222233334444ULL);
		const CryptoKeyPair bob = CryptoChannel::generate_node_identity_keys(0x5555666677778888ULL);
		const std::array<uint8_t, 32> token_a = {0x01, 0x02, 0x03};
		const std::array<uint8_t, 32> token_b = {0x01, 0x02, 0x04};

		CryptoChannel tx_mismatch;
		CryptoChannel rx_mismatch;
		suite.check(tx_mismatch.perform_handshake_server(bob.public_key, alice.private_key, token_a), "Server handshake with token A succeeds");
		suite.check(rx_mismatch.perform_handshake_client(alice.public_key, bob.private_key, token_b), "Client handshake with token B succeeds");

		const PacketEnvelope hdr = make_envelope(PacketType::HeartbeatPong, 7, 0, 0, std::span<const uint8_t>{});
		std::array<uint8_t, 16> payload_in{1, 2, 3, 4, 5, 6, 7, 8};
		std::array<uint8_t, 16> payload_cipher{};
		std::array<uint8_t, 16> payload_plain{};
		std::array<uint8_t, 16> tag{};
		suite.check(tx_mismatch.encrypt_and_authenticate_packet(hdr.authenticated_header(), payload_in, payload_cipher, tag, 0U), "Encrypt on token A succeeds");
		suite.check(!rx_mismatch.verify_and_decrypt_packet(hdr.authenticated_header(), 0U, payload_cipher, tag, payload_plain, 0U), "Mismatched pre-shared token fails AEAD verification");

		CryptoChannel tx_ch;
		CryptoChannel rx_ch;
		suite.check(tx_ch.perform_handshake_server(bob.public_key, alice.private_key, token_a), "Channel isolation TX handshake succeeds");
		suite.check(rx_ch.perform_handshake_client(alice.public_key, bob.private_key, token_a), "Channel isolation RX handshake succeeds");

		suite.check(tx_ch.encrypt_and_authenticate_packet(hdr.authenticated_header(), payload_in, payload_cipher, tag, 0U), "Encrypt on channel 0 seq 0 succeeds");
		suite.check(!rx_ch.verify_and_decrypt_packet(hdr.authenticated_header(), 0U, payload_cipher, tag, payload_plain, 1U), "Cross-channel decryption on channel 1 is rejected");
		suite.check(rx_ch.verify_and_decrypt_packet(hdr.authenticated_header(), 0U, payload_cipher, tag, payload_plain, 0U), "Decryption on matching channel 0 succeeds");

		std::array<uint8_t, 16> tile_cipher{};
		std::array<uint8_t, 16> tile_tag{};
		suite.check(tx_ch.encrypt_and_authenticate_packet(hdr.authenticated_header(), payload_in, tile_cipher, tile_tag, 1U), "Encrypt on channel 1 seq 0 succeeds independently");
		suite.check(rx_ch.verify_and_decrypt_packet(hdr.authenticated_header(), 0U, tile_cipher, tile_tag, payload_plain, 1U), "Decrypt on channel 1 seq 0 succeeds independently");

		for (uint64_t seq = 1; seq <= 300; ++seq) {
			std::array<uint8_t, 16> c_buf{};
			std::array<uint8_t, 16> t_buf{};
			suite.check(tx_ch.encrypt_and_authenticate_packet(hdr.authenticated_header(), payload_in, c_buf, t_buf, 0U), "Sequential encrypt succeeds");
			if (seq == 300 || seq < 45) {
				suite.check(rx_ch.verify_and_decrypt_packet(hdr.authenticated_header(), seq, c_buf, t_buf, payload_plain, 0U), "In-order packet accepted");
			} else if (seq == 45) {
				suite.check(rx_ch.verify_and_decrypt_packet(hdr.authenticated_header(), 300, c_buf, t_buf, payload_plain, 0U) == false, "Seq 45 tag does not match seq 300");
			}
		}

		CryptoChannel tx_win;
		CryptoChannel rx_win;
		suite.check(tx_win.perform_handshake_server(bob.public_key, alice.private_key, token_a), "Window boundary TX handshake succeeds");
		suite.check(rx_win.perform_handshake_client(alice.public_key, bob.private_key, token_a), "Window boundary RX handshake succeeds");

		std::vector<std::array<uint8_t, 16>> ciphers(302);
		std::vector<std::array<uint8_t, 16>> tags(302);
		for (size_t s = 0; s <= 300; ++s) {
			static_cast<void>(tx_win.encrypt_and_authenticate_packet(hdr.authenticated_header(), payload_in, ciphers[s], tags[s], 0U));
		}
		suite.check(rx_win.verify_and_decrypt_packet(hdr.authenticated_header(), 300, ciphers[300], tags[300], payload_plain, 0U), "Window advances to sequence 300");
		suite.check(rx_win.verify_and_decrypt_packet(hdr.authenticated_header(), 45, ciphers[45], tags[45], payload_plain, 0U), "Out-of-order sequence 45 within 256-packet window is accepted");
		suite.check(!rx_win.verify_and_decrypt_packet(hdr.authenticated_header(), 45, ciphers[45], tags[45], payload_plain, 0U), "Duplicate out-of-order sequence 45 is rejected");
		suite.check(!rx_win.verify_and_decrypt_packet(hdr.authenticated_header(), 44, ciphers[44], tags[44], payload_plain, 0U), "Expired sequence 44 outside 256-packet window is rejected");
	}

	suite.section("Discovery Beacon & Token Hex Validation");
	{
		ClusterSecurityConfig sec{};
		suite.check(!sec.apply_token_hex("abcd"), "Short hex token is rejected");
		suite.check(!sec.apply_token_hex(std::string(64, 'z')), "Non-hex token characters are rejected");
		suite.check(sec.apply_token_hex("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"), "Valid 64-char hex token is accepted");

		const auto tag1 = derive_discovery_cluster_tag("MeshAlpha", sec.cluster_shared_token);
		const auto tag2 = derive_discovery_cluster_tag("MeshBeta", sec.cluster_shared_token);
		suite.check(tag1 != tag2, "Discovery cluster tags differ across mesh names");

		DiscoveryConfiguration dcfg{};
		dcfg.role = ClusterNodeRole::Worker;
		dcfg.service_port = 42426;
		dcfg.node_name = "node-test";
		dcfg.cluster_name = "MeshAlpha";
		dcfg.abi_signature = 0x12345678U;
		dcfg.performance_weight = 2.5f;
		dcfg.engine_version = "0.5.4.028";

		const DiscoveryBeacon beacon = make_discovery_beacon(dcfg, 0xCAFEBABE12345678ULL, DiscoveryMessageKind::Announce, tag1);
		suite.check(sizeof(DiscoveryBeacon) == 88, "DiscoveryBeacon wire size is 88 bytes");

		std::array<uint8_t, sizeof(DiscoveryBeacon)> wire{};
		std::memcpy(wire.data(), &beacon, sizeof(beacon));
		const auto parsed = parse_discovery_beacon(wire);
		suite.check(parsed.has_value(), "Valid DiscoveryBeacon parses cleanly");
		if (parsed.has_value()) {
			suite.check(parsed->instance_identifier == 0xCAFEBABE12345678ULL, "Parsed instance identifier matches");
			suite.check(parsed->service_port == 42426U, "Parsed service port matches");
			suite.check(std::string(parsed->node_name.data()) == "node-test", "Parsed node name matches");
		}
		wire[12] ^= 0xFFU;
		suite.check(!parse_discovery_beacon(wire).has_value(), "Corrupted DiscoveryBeacon fails CRC32 check");
	}

	suite.section("Throughput Performance Measurement");
	{
		CryptoKeyPair alice = CryptoChannel::generate_node_identity_keys(0xAABBCCDDEEFF0011ULL);
		CryptoKeyPair bob = CryptoChannel::generate_node_identity_keys(0x1100FFEEDDCCBBAAULL);
		std::array<uint8_t, 32> shared_token = {0x11, 0x22, 0x33, 0x44};

		CryptoChannel channel;
		suite.check(channel.perform_handshake_server(bob.public_key, alice.private_key, shared_token), "Benchmark channel server handshake succeeds");

		PacketEnvelope header = make_envelope(PacketType::TileResultData, 42, 0, 0, std::span<const uint8_t>{});
		std::vector<uint8_t> data(32768, 0x42);
		std::vector<uint8_t> out(data.size());
		std::array<uint8_t, 16> tag{};

		const auto start = std::chrono::high_resolution_clock::now();
		const size_t iterations = 20000;
		for (size_t i = 0; i < iterations; ++i) {
			static_cast<void>(channel.encrypt_and_authenticate_packet(header.authenticated_header(), data, out, tag));
		}
		const auto end = std::chrono::high_resolution_clock::now();
		const double seconds = std::chrono::duration<double>(end - start).count();
		const double mb_processed = static_cast<double>(iterations * data.size()) / (1024.0 * 1024.0);
		const double mb_per_sec = mb_processed / seconds;

		suite.measure("chacha20_throughput", mb_per_sec, "MB/s");
		suite.check(mb_per_sec > 5.0, "ChaCha20-Poly1305 throughput is sufficient for real-time operations");
	}

	return suite.finish();
}
