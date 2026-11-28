// Team DAIX, 2026
// NECRONOMICON — SHA-512
//
// This header provides Necronomicon's SHA-512 implementation.
// By default it hashes the exact input bytes locally with the C++ standard
// library and returns uppercase hexadecimal for `_sha` companion files. An
// optional provider can be selected by defining MyCoolLibrary as its
// namespace and including its SHA and hex headers before this file.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace NecronomiconHash {
	struct BuiltInSha512 {};

	namespace Detail {
		inline constexpr std::array<std::uint64_t, 80> round_constants{
			0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
			0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
			0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
			0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
			0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
			0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
			0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
			0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
			0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
			0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
			0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
			0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
			0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
			0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
			0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
			0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
			0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
			0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
			0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
			0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL
		};

		inline constexpr std::uint64_t RotateRight(std::uint64_t value, unsigned int amount) noexcept {
			return (value >> amount) | (value << (64U - amount));
		}

		inline void ProcessBlock(
			std::uint8_t const* block,
			std::array<std::uint64_t, 8>& state
		) noexcept {
			std::array<std::uint64_t, 80> words{};
			for (std::size_t index = 0; index < 16; ++index) {
				std::uint64_t word = 0;
				for (std::size_t byte = 0; byte < 8; ++byte) {
					word = (word << 8U) | block[index * 8 + byte];
				}
				words[index] = word;
			}

			for (std::size_t index = 16; index < words.size(); ++index) {
				std::uint64_t const sigma0 = RotateRight(words[index - 15], 1) ^
					RotateRight(words[index - 15], 8) ^ (words[index - 15] >> 7U);
				std::uint64_t const sigma1 = RotateRight(words[index - 2], 19) ^
					RotateRight(words[index - 2], 61) ^ (words[index - 2] >> 6U);
				words[index] = words[index - 16] + sigma0 + words[index - 7] + sigma1;
			}

			std::uint64_t a = state[0];
			std::uint64_t b = state[1];
			std::uint64_t c = state[2];
			std::uint64_t d = state[3];
			std::uint64_t e = state[4];
			std::uint64_t f = state[5];
			std::uint64_t g = state[6];
			std::uint64_t h = state[7];

			for (std::size_t index = 0; index < words.size(); ++index) {
				std::uint64_t const sum1 = RotateRight(e, 14) ^ RotateRight(e, 18) ^ RotateRight(e, 41);
				std::uint64_t const choose = (e & f) ^ (~e & g);
				std::uint64_t const temp1 = h + sum1 + choose + round_constants[index] + words[index];
				std::uint64_t const sum0 = RotateRight(a, 28) ^ RotateRight(a, 34) ^ RotateRight(a, 39);
				std::uint64_t const majority = (a & b) ^ (a & c) ^ (b & c);
				std::uint64_t const temp2 = sum0 + majority;

				h = g;
				g = f;
				f = e;
				e = d + temp1;
				d = c;
				c = b;
				b = a;
				a = temp1 + temp2;
			}

			state[0] += a;
			state[1] += b;
			state[2] += c;
			state[3] += d;
			state[4] += e;
			state[5] += f;
			state[6] += g;
			state[7] += h;
		}
	}

	inline std::string Sha512(std::string_view message) {
		std::array<std::uint64_t, 8> state{
			0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL,
			0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
			0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL,
			0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL
		};

		auto const* bytes = reinterpret_cast<std::uint8_t const*>(message.data());
		std::size_t offset = 0;
		while (message.size() - offset >= 128) {
			Detail::ProcessBlock(bytes + offset, state);
			offset += 128;
		}

		std::size_t const remaining = message.size() - offset;
		std::array<std::uint8_t, 256> tail{};
		if (remaining != 0) {
			std::memcpy(tail.data(), bytes + offset, remaining);
		}
		tail[remaining] = 0x80;

		std::size_t const tail_block_count = remaining < 112 ? 1 : 2;
		std::size_t const length_offset = tail_block_count * 128 - 16;
		std::uint64_t const byte_count = static_cast<std::uint64_t>(message.size());
		std::uint64_t const bit_length_high = byte_count >> 61U;
		std::uint64_t const bit_length_low = byte_count << 3U;
		for (std::size_t byte = 0; byte < 8; ++byte) {
			unsigned int const shift = static_cast<unsigned int>(56 - byte * 8);
			tail[length_offset + byte] = static_cast<std::uint8_t>(bit_length_high >> shift);
			tail[length_offset + 8 + byte] = static_cast<std::uint8_t>(bit_length_low >> shift);
		}

		for (std::size_t block = 0; block < tail_block_count; ++block) {
			Detail::ProcessBlock(tail.data() + block * 128, state);
		}

		constexpr char hex_digits[] = "0123456789ABCDEF";
		std::string digest;
		digest.reserve(128);
		for (std::uint64_t word : state) {
			for (int shift = 60; shift >= 0; shift -= 4) {
				digest.push_back(hex_digits[(word >> shift) & 0x0fU]);
			}
		}
		return digest;
	}
}

class HashCalc final {
public:
	static std::string DoCalc(std::string_view message) {
		return CalculateHash<>(message);
	}

#if defined(MyCoolLibrary)
	template<typename Type = MyCoolLibrary::SHA512>
#else
	template<typename Type = NecronomiconHash::BuiltInSha512>
#endif
	static std::string CalcFast(std::string_view message) {
#if defined(MyCoolLibrary)
		Type hash;
		std::array<unsigned char, Type::DIGESTSIZE> digest{};
		static constexpr unsigned char empty_input = 0;
		auto const* input = message.empty()
			? &empty_input
			: reinterpret_cast<unsigned char const*>(message.data());
		hash.CalculateDigest(digest.data(), input, message.size());

		MyCoolLibrary::HexEncoder encoder;
		std::string output;
		encoder.Attach(new MyCoolLibrary::StringSink(output));
		encoder.Put(digest.data(), digest.size());
		encoder.MessageEnd();
		return output;
#else
		return NecronomiconHash::Sha512(message);
#endif
	}

#if defined(MyCoolLibrary)
	template<typename Type = MyCoolLibrary::SHA512>
#else
	template<typename Type = NecronomiconHash::BuiltInSha512>
#endif
	static std::string CalculateHash(std::string_view message) {
		return CalcFast<Type>(message);
	}
};
