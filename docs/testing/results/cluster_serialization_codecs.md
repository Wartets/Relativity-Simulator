# cluster_serialization_codecs

Validates lossless and near-lossless tile codecs (DirectRaw, QOI-HDR RLE, LZ4Block), SIMD vector sanitization of corrupted radiances, and binary wire serialization contracts.

| Property | Value |
| --- | --- |
| Status | PASSED |
| Checks | 312 |
| Failed checks | 0 |
| Duration | 0.1476 s |
| Generated | 2026-12-31 18:48:04 UTC |

## DirectRaw Mode Exact Identity

| Result | Check | Detail |
| --- | --- | --- |
| PASS | direct raw compression returns Ok |  |
| PASS | direct raw mode used is DirectRaw |  |
| PASS | direct raw byte length equals raw size |  |
| PASS | direct raw decompression returns Ok |  |
| PASS | direct raw payload restored with byte-exact identity |  |

## LZ4Block Mode Compression & Throughput

| Result | Check | Detail |
| --- | --- | --- |
| PASS | lz4 compression returns Ok |  |
| PASS | lz4 compression yields smaller byte footprint |  |
| PASS | lz4 decompression returns Ok |  |
| PASS | lz4 decompression restores exact bit identity |  |
| PASS | lz4 decompression throughput exceeds 100 MB/s |  |

## QOI-HDR RLE Spectral Precision

| Result | Check | Detail |
| --- | --- | --- |
| PASS | qoi hdr compression returns Ok |  |
| PASS | qoi hdr decompression returns Ok |  |
| PASS | qoi hdr preserves pixel status flags |  |
| PASS | qoi hdr preserves iteration count |  |
| PASS | fp16 quantization relative error bounded under 1e-3 | value=0.00047179 limit=0.001 |

## SIMD Vector Sanitization

| Result | Check | Detail |
| --- | --- | --- |
| PASS | first sanitization pass flags injected anomalies |  |
| PASS | three nan/inf/negative pixels neutralized |  |
| PASS | excessive radiance pixel clamped to ceiling |  |
| PASS | corrupted alpha and redshift repaired |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=0 |
| PASS | green radiance is finite post-sanitization | value=0 |
| PASS | blue radiance is finite post-sanitization | value=0 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=0 |
| PASS | green radiance is finite post-sanitization | value=0 |
| PASS | blue radiance is finite post-sanitization | value=0 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=0 |
| PASS | green radiance is finite post-sanitization | value=0 |
| PASS | blue radiance is finite post-sanitization | value=0 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=100000000 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | red radiance is finite post-sanitization | value=1 |
| PASS | green radiance is finite post-sanitization | value=1 |
| PASS | blue radiance is finite post-sanitization | value=1 |
| PASS | red radiance in safe physical bounds |  |
| PASS | second sanitization pass confirms clean state |  |

## Wire Envelope Encoding & Parsing

| Result | Check | Detail |
| --- | --- | --- |
| PASS | valid tile task header created |  |
| PASS | task payload serializes exactly expected byte size |  |
| PASS | task payload deserializes successfully |  |
| PASS | parsed tile index matches |  |
| PASS | parsed screen width matches |  |
| PASS | truncated buffer fails deserialization gracefully |  |

## Partial Edge-Tile Codecs & Long-Run QOI-HDR

| Result | Check | Detail |
| --- | --- | --- |
| PASS | partial edge-tile QOI-HDR long-run compression succeeds |  |
| PASS | uniform edge-tile compresses to compact long-run QOI-HDR stream |  |
| PASS | partial edge-tile QOI-HDR decompression succeeds |  |
| PASS | restored edge-tile preserves status flags |  |
| PASS | undersized output buffer returns OutputTooSmall |  |

## Tile Result Round-Trip & Framebuffer Window Storage

| Result | Check | Detail |
| --- | --- | --- |
| PASS | bottom-right partial tile geometry resolves |  |
| PASS | bottom-right tile origin is (32, 32) |  |
| PASS | bottom-right tile extent is 18x8 |  |
| PASS | encode_render_tile_result succeeds |  |
| PASS | decode_render_tile_result succeeds |  |
| PASS | decoded tile header preserves frame and tile index |  |
| PASS | decoded tile header preserves execution time |  |
| PASS | store_tile_pixels writes partial tile to framebuffer |  |
| PASS | extract_tile_pixels reads partial tile from framebuffer |  |
| PASS | extracted tile matches stored tile |  |
| PASS | FrameWindow::store_tile clips and stores row-window tile |  |

## BodyCatalogStore, NBodyStateStore, Policy & HalfFloat

| Result | Check | Detail |
| --- | --- | --- |
| PASS | first body catalog chunk serializes |  |
| PASS | first catalog chunk accepted as partial |  |
| PASS | second catalog chunk completes frame catalog |  |
| PASS | completed catalog matches frame key and body count |  |
| PASS | published catalog is retrievable by frame and latest |  |
| PASS | re-ingesting published frame returns Duplicate |  |
| PASS | NBodyStateStore ingests and publishes state chunk |  |
| PASS | NBodyStateStore retrieves published job state |  |
| PASS | 10G link selects DirectRaw |  |
| PASS | medium link selects QoiHdrRle |  |
| PASS | slow link selects Lz4Block |  |
| PASS | HalfFloat preserves infinity |  |
| PASS | HalfFloat preserves NaN |  |
| PASS | HalfFloat round-trips subnormals | actual=1.01327896118e-06 expected=9.99999997475e-07 abs_error=1.328e-08 tolerance=1e-07 |

## Measurements

| Section | Name | Value | Unit |
| --- | --- | --- | --- |
| LZ4Block Mode Compression & Throughput | lz4_decompress_throughput | 469.838969 | MB/s |
| QOI-HDR RLE Spectral Precision | qoi_max_relative_error | 0.000471789665 | relative |

