#pragma once
// LZX decoder for the title's XMemCompress data (archive members of compression type 9), written
// from the published LZX format description (Microsoft's LZX DELTA specification, [MS-PATCH],
// and the CAB LZX format it extends). No code from other decoders.
//
// What the title does (Condemned 2's own code):
//   - sub_82214A00 opens a type-9 member: XMemCreateDecompressionContext(XMEMCODEC_DEFAULT, NULL
//     parameters, 0) (sub_82650C70). With NULL parameters sub_82654308 sets WindowSize 0x20000
//     (`lis r11,2`) and CompressionPartitionSize 0x80000 (`lis r11,8`): a 128 KB window.
//   - sub_82214CD8 reads the member as chunks of at most 64 KB output: a big-endian u32 word,
//     then its bytes, padded with 'X' to a multiple of 4. A word up to 0x10000 is the compressed
//     size of one XMemDecompress call (sub_82650BF8, output buffer 0x10000); a word with the top
//     nibble 0xF is a stored chunk of (word & 0x0FFFFFFF) bytes, copied as is. One context
//     serves the member, but each call decodes a stream of its own: the LZX state starts over
//     at every chunk (checked on the title's archives).
//   - The compressed bytes of one call are LZX frames: 0xFF, big-endian u16 output size, big-
//     endian u16 compressed size; or, without the 0xFF, the u16 compressed size alone for a full
//     32 KB frame. Each frame's bit stream starts on its own bytes.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Lzx
{
    class Decoder
    {
    public:
        // window_bits: 15..21 (17 for the title's 128 KB window).
        explicit Decoder(int window_bits = 17);
        ~Decoder();
        Decoder(const Decoder&) = delete;
        Decoder& operator=(const Decoder&) = delete;

        // Start a new stream: forget the window, the repeated offsets, the tree lengths and the
        // E8 header.
        void Reset();
        // Decode one frame's bit stream into exactly `out_size` bytes (at most 32768) appended to
        // `out`. False with a message in `error` on bad data.
        bool DecodeFrame(const uint8_t* in, size_t in_size, size_t out_size, std::vector<uint8_t>& out,
                         std::string& error);

    private:
        struct State;
        std::unique_ptr<State> m;
    };

    // One XMemDecompress call: the frames of `in` (see above), appended to `out`.
    bool DecompressCall(Decoder& decoder, const uint8_t* in, size_t in_size, std::vector<uint8_t>& out,
                        std::string& error);

    // A whole type-9 archive member (the chunk words above) of `size` output bytes, with a
    // 128 KB window. `out` is replaced.
    bool DecompressMember(const uint8_t* in, size_t in_size, uint64_t size, std::vector<uint8_t>& out,
                          std::string& error);
}
