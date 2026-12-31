# cluster_crypto_protocol

Validates binary packet layout, X25519 key exchange, ChaCha20-Poly1305 AEAD sealing, and anti-replay constraints.

| Property | Value |
| --- | --- |
| Status | PASSED |
| Checks | 402 |
| Failed checks | 0 |
| Duration | 12.03 s |
| Generated | 2026-12-31 18:48:03 UTC |

## Packet Binary Envelopes & CRC32

| Result | Check | Detail |
| --- | --- | --- |
| PASS | CRC32 verification succeeds for matching payload |  |
| PASS | CRC32 verification rejects single-bit alteration |  |
| PASS | PacketEnvelope size is exactly 48 bytes (aligned 16 bytes) |  |
| PASS | Magic identifier is 0x52454C44 (RELD) |  |
| PASS | Protocol version initialized to 1 |  |
| PASS | Envelope payload_bytes matches payload length |  |
| PASS | Envelope payload_crc32 matches computed CRC32 |  |
| PASS | Envelope structure validation succeeds on exact size |  |
| PASS | Envelope structure validation fails on truncated buffer |  |
| PASS | Envelope structure rejects invalid magic identifier |  |
| PASS | Envelope structure rejects unsupported protocol version |  |

## X25519 Diffie-Hellman Key Exchange

| Result | Check | Detail |
| --- | --- | --- |
| PASS | Alice (Server) computes handshake |  |
| PASS | Bob (Client) computes handshake |  |
| PASS | Alice channel marked as established |  |
| PASS | Bob channel marked as established |  |

## ChaCha20-Poly1305 AEAD Encrypt & Decrypt

| Result | Check | Detail |
| --- | --- | --- |
| PASS | Transmitter channel handshake succeeds |  |
| PASS | Receiver channel handshake succeeds |  |
| PASS | Encryption succeeds on 64KB payload |  |
| PASS | Decryption and tag verification succeeds |  |
| PASS | Decrypted payload exactly matches original plaintext |  |
| PASS | Poly1305 rejects corrupted ciphertext |  |
| PASS | Poly1305 rejects AAD modification (header manipulation) |  |
| PASS | Anti-replay window rejects duplicate sequence number |  |
| PASS | Empty payload encryption succeeds |  |
| PASS | Empty payload decryption and authentication succeeds |  |
| PASS | Reset clears established channel state |  |
| PASS | Reset channel rejects subsequent decryption |  |

## Token Mismatch, Channel Isolation & 256-Packet Replay Window

| Result | Check | Detail |
| --- | --- | --- |
| PASS | Server handshake with token A succeeds |  |
| PASS | Client handshake with token B succeeds |  |
| PASS | Encrypt on token A succeeds |  |
| PASS | Mismatched pre-shared token fails AEAD verification |  |
| PASS | Channel isolation TX handshake succeeds |  |
| PASS | Channel isolation RX handshake succeeds |  |
| PASS | Encrypt on channel 0 seq 0 succeeds |  |
| PASS | Cross-channel decryption on channel 1 is rejected |  |
| PASS | Decryption on matching channel 0 succeeds |  |
| PASS | Encrypt on channel 1 seq 0 succeeds independently |  |
| PASS | Decrypt on channel 1 seq 0 succeeds independently |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Seq 45 tag does not match seq 300 |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | Sequential encrypt succeeds |  |
| PASS | In-order packet accepted |  |
| PASS | Window boundary TX handshake succeeds |  |
| PASS | Window boundary RX handshake succeeds |  |
| PASS | Window advances to sequence 300 |  |
| PASS | Out-of-order sequence 45 within 256-packet window is accepted |  |
| PASS | Duplicate out-of-order sequence 45 is rejected |  |
| PASS | Expired sequence 44 outside 256-packet window is rejected |  |

## Discovery Beacon & Token Hex Validation

| Result | Check | Detail |
| --- | --- | --- |
| PASS | Short hex token is rejected |  |
| PASS | Non-hex token characters are rejected |  |
| PASS | Valid 64-char hex token is accepted |  |
| PASS | Discovery cluster tags differ across mesh names |  |
| PASS | DiscoveryBeacon wire size is 88 bytes |  |
| PASS | Valid DiscoveryBeacon parses cleanly |  |
| PASS | Parsed instance identifier matches |  |
| PASS | Parsed service port matches |  |
| PASS | Parsed node name matches |  |
| PASS | Corrupted DiscoveryBeacon fails CRC32 check |  |

## Throughput Performance Measurement

| Result | Check | Detail |
| --- | --- | --- |
| PASS | Benchmark channel server handshake succeeds |  |
| PASS | ChaCha20-Poly1305 throughput is sufficient for real-time operations |  |

## Measurements

| Section | Name | Value | Unit |
| --- | --- | --- | --- |
| Throughput Performance Measurement | chacha20_throughput | 52.2775186 | MB/s |

