// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <clocale>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "btop_tools.hpp"
#include "btop_config.hpp"

TEST(tools, string_split) {
	EXPECT_EQ(Tools::ssplit(""), std::vector<std::string> {});
	EXPECT_EQ(Tools::ssplit("foo"), std::vector<std::string> { "foo" });
	{
		auto actual = Tools::ssplit("foo       bar         baz    ");
		auto expected = std::vector<std::string> { "foo", "bar", "baz" };
		EXPECT_EQ(actual, expected);
	}

	{
		auto actual = Tools::ssplit("foobo  oho  barbo  bo  bazbo", 'o');
		auto expected = std::vector<std::string> { "f", "b", "  ", "h", "  barb", "  b", "  bazb" };
		EXPECT_EQ(actual, expected);
	}
}

struct HumanizerCase {
	bool base10_sizes;
	std::string base10_bitrate;
	uint64_t value;
	bool shorten;
	size_t start;
	bool bit;
	bool per_second;
	std::string expected;
};

class FloatingHumanizerTest : public testing::TestWithParam<HumanizerCase> {
protected:
	bool old_base10_sizes;
	std::string old_base10_bitrate;

	void SetUp() override {
		old_base10_sizes = Config::getB("base_10_sizes");
		old_base10_bitrate = Config::getS("base_10_bitrate");
	}

	void TearDown() override {
		Config::set("base_10_sizes", old_base10_sizes);
		Config::set("base_10_bitrate", old_base10_bitrate);
	}
};

TEST_P(FloatingHumanizerTest, FormatsValue) {
	const auto& test = GetParam();
	Config::set("base_10_sizes", test.base10_sizes);
	Config::set("base_10_bitrate", test.base10_bitrate);

	const auto actual = Tools::floating_humanizer(
		test.value, test.shorten, test.start, test.bit, test.per_second);
	std::cout << "floating_humanizer(value=" << test.value
				<< ", shorten=" << std::boolalpha << test.shorten
				<< ", start=" << test.start
				<< ", bit=" << test.bit
				<< ", per_second=" << test.per_second
				<< ") -> \"" << actual << '"' << std::endl;

	EXPECT_EQ(actual, test.expected);
}

INSTANTIATE_TEST_SUITE_P(
	Branches,
	FloatingHumanizerTest,
	testing::Values(
		HumanizerCase{false,  "Auto",     0, false, 0, false, false, "0.00 Byte"},
		HumanizerCase{false,  "Auto",  1024, false, 0, false, false, "1.00 KiB"},
		HumanizerCase{true ,  "Auto",  1000, false, 0, false, false, "1.00 kB"},
		HumanizerCase{false,  "Auto",     1,  true, 0, false, false, "1.0B"},
		HumanizerCase{false,  "Auto", 10240,  true, 0, false, false, "10K"},
		HumanizerCase{false,  "Auto",     0, false, 2, false, false, "0.00 MiB"},
		HumanizerCase{false,  "True",   125, false, 0,  true,  true, "1.00 kbps"},
		HumanizerCase{true , "False",   128, false, 0,  true,  true, "1.00 Kibps"},
		HumanizerCase{false,  "Auto",  1024, false, 0, false,  true, "1.00 KiB/s"})
);

struct HumanizerRoundingPoint {
	uint64_t hundredths;
	const string full;
	const string shortened;
};

const std::array humanizer_rounding_points{
	HumanizerRoundingPoint{  104,   "1.04",   "1.0"},
	HumanizerRoundingPoint{  106,   "1.06",   "1.1"},
	HumanizerRoundingPoint{  114,   "1.14",   "1.1"},
	HumanizerRoundingPoint{  116,   "1.16",   "1.2"},
	HumanizerRoundingPoint{  149,   "1.49",   "1.5"},
	HumanizerRoundingPoint{  150,   "1.50",   "1.5"},
	HumanizerRoundingPoint{  994,   "9.94",   "9.9"},
	HumanizerRoundingPoint{  996,   "9.96",  "10"  },
	HumanizerRoundingPoint{  999,   "9.99",  "10"  },
	HumanizerRoundingPoint{ 1000,  "10.0" ,  "10"  },
	HumanizerRoundingPoint{ 1004,  "10.0" ,  "10"  },
	HumanizerRoundingPoint{ 1005,  "10.1" ,  "10"  },
	HumanizerRoundingPoint{ 1010,  "10.1" ,  "10"  },
	HumanizerRoundingPoint{ 1049,  "10.5" ,  "10"  },
	HumanizerRoundingPoint{ 1051,  "10.5" ,  "11"  },
	HumanizerRoundingPoint{ 1494,  "14.9" ,  "15"  },
	HumanizerRoundingPoint{ 1496,  "15.0" ,  "15"  },
	HumanizerRoundingPoint{ 1994,  "19.9" ,  "20"  },
	HumanizerRoundingPoint{ 1996,  "20.0" ,  "20"  },
	HumanizerRoundingPoint{ 9984,  "99.8" , "100"  },
	HumanizerRoundingPoint{ 9986,  "99.9" , "100"  },
	HumanizerRoundingPoint{ 9994,  "99.9" , "100"  },
	HumanizerRoundingPoint{ 9996, "100"   , "100"  },
	HumanizerRoundingPoint{49949, "499"   , "499"  },
	HumanizerRoundingPoint{49951, "500"   , "500"  },
	HumanizerRoundingPoint{99949, "999"   , "999"  },
	HumanizerRoundingPoint{99951,   "1.00",   "1.0"},
};

std::vector<HumanizerCase> make_humanizer_rounding_cases() {
	constexpr std::array<uint64_t, 5> unit_scales{
		1, 1000, 1000000, 1000000000, 1000000000000
	};
	constexpr std::array<const char*, 6> byte_units{
		"Byte", "kB", "MB", "GB", "TB", "PB"
	};
	constexpr std::array<const char*, 6> short_byte_units{
		"B", "k", "M", "G", "T", "P"
	};

	std::vector<HumanizerCase> cases;
	for (size_t magnitude = 0; magnitude < unit_scales.size(); ++magnitude) {
		for (const auto& point : humanizer_rounding_points) {
			const uint64_t nominator = point.hundredths * unit_scales[magnitude];
			const uint64_t denominator = 100;

			if (nominator % denominator != 0) continue;

			const uint64_t value = nominator / denominator;

			const bool is_lower_unit = (magnitude > 0) and (point.hundredths < 100);
			if ((magnitude >= unit_scales.size() - 1) and (point.hundredths >= 99950)) continue;
			const bool is_higher_unit = (magnitude < unit_scales.size() - 1) and (point.hundredths >= 99950);
			const size_t actual_magnitude = is_lower_unit ? magnitude - 1 : (is_higher_unit ? magnitude + 1 : magnitude);

			for (const bool shorten : {false, true}) {
				const string expected = shorten
					? point.shortened + short_byte_units[actual_magnitude]
					: point.full + " " + byte_units[actual_magnitude];

				cases.push_back(HumanizerCase{
					true,
					"Auto",
					value,
					shorten,
					0,
					false,
					false,
					expected
				});
			}
		}
	}
	return cases;
}

const std::vector<HumanizerCase> humanizer_rounding_cases = make_humanizer_rounding_cases();

INSTANTIATE_TEST_SUITE_P(
		Rounding,
		FloatingHumanizerTest,
		testing::ValuesIn(humanizer_rounding_cases)
);

namespace {

class ScopedLocale {
	std::string saved;
public:
	explicit ScopedLocale(const char* loc) {
		if (const char* cur = std::setlocale(LC_ALL, nullptr); cur != nullptr)
			saved = cur;
		std::setlocale(LC_ALL, loc);
	}
	~ScopedLocale() {
		if (not saved.empty())
			std::setlocale(LC_ALL, saved.c_str());
	}
};

} // namespace

TEST(tools, replace_ascii_control_preserves_utf8_and_invalid_bytes) {
	// Must behave identically in both "C" locale and UTF-8 locale
	for (const char* loc : {"C", "C.UTF-8"}) {
		ScopedLocale guard(loc);
		// Valid UTF-8 with ASCII control characters
		EXPECT_EQ(Tools::replace_ascii_control("日本\t語\n", ' '), "日本 語 ");
		EXPECT_EQ(Tools::replace_ascii_control("a\x01\x1F\x20\x7E\x7F", '?'), "a??\x20\x7E\x7F");
		// Invalid UTF-8 byte 0xFF must not cause signed-char corruption of preceding UTF-8 bytes
		const std::string invalid_utf8 = "caf\xC3\xA9\xFF\x07ok";
		EXPECT_EQ(Tools::replace_ascii_control(invalid_utf8, ' '), "caf\xC3\xA9\xFF ok");
		// Embedded NUL byte is an ASCII control (< 0x20) and must not truncate the string
		const std::string with_nul("foo\0bar", 7);
		EXPECT_EQ(Tools::replace_ascii_control(with_nul, ' '), "foo bar");
		// Empty input
		EXPECT_EQ(Tools::replace_ascii_control("", ' '), "");
	}
}

TEST(tools, wide_ulen_handles_non_nul_string_view_and_utf8) {
	for (const char* loc : {"C", "C.UTF-8"}) {
		ScopedLocale guard(loc);
		// Non-NUL-terminated string_view subslice must not read past str.size()
		const std::string backing = "hello world";
		const std::string_view slice(backing.data(), 5);
		EXPECT_EQ(Tools::wide_ulen(slice), 5U);

		// Non-NUL heap buffer (ASan catches any over-read past end)
		std::vector<char> heap_buf = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};
		EXPECT_EQ(Tools::wide_ulen(std::string_view(heap_buf.data(), heap_buf.size())), 8U);

		// CJK (width 2 each), emoji (width 2), combining mark (width 0), controls/DEL (width 0)
		EXPECT_EQ(Tools::wide_ulen(""), 0U);
		EXPECT_EQ(Tools::wide_ulen("日本語"), 6U);
		EXPECT_EQ(Tools::wide_ulen("a😀b"), 4U);
		EXPECT_EQ(Tools::wide_ulen("e\xCC\x81x"), 2U);
		EXPECT_EQ(Tools::wide_ulen(std::string_view("a\0b\x1F\x7F", 5)), 2U);

		// UTF-8 boundary and malformed sequences (overlong, surrogate, >U+10FFFF, truncated)
		EXPECT_EQ(Tools::wide_ulen("\xE0\xA0\x80"), 1U);            // valid U+0800
		EXPECT_EQ(Tools::wide_ulen("\xE0\x9F\xBF"), 3U);            // overlong 3-byte -> 3 invalid bytes
		EXPECT_EQ(Tools::wide_ulen("\xED\xA0\x80"), 3U);            // UTF-16 surrogate U+D800 -> 3 invalid bytes
		EXPECT_EQ(Tools::wide_ulen("\xF0\x90\x80\x80"), 1U);        // valid U+10000
		EXPECT_EQ(Tools::wide_ulen("\xF0\x8F\xBF\xBF"), 4U);        // overlong 4-byte -> 4 invalid bytes
		EXPECT_EQ(Tools::wide_ulen("\xF4\x8F\xBF\xBF"), 0U);        // valid noncharacter U+10FFFF (width 0)
		EXPECT_EQ(Tools::wide_ulen("\xF4\x90\x80\x80"), 4U);        // >U+10FFFF -> 4 invalid bytes
		EXPECT_EQ(Tools::wide_ulen("\xC0\xAF"), 2U);                // overlong 2-byte -> 2 invalid bytes
		EXPECT_EQ(Tools::wide_ulen("\xE6\x97"), 2U);                // truncated 3-byte
		EXPECT_EQ(Tools::wide_ulen("日\xFF本"), 5U);                 // mixed valid CJK + invalid byte
	}
}

TEST(tools, uresize_wide_preserves_multibyte_utf8_and_boundaries) {
	for (const char* loc : {"C", "C.UTF-8"}) {
		ScopedLocale guard(loc);
		// Multi-byte CJK truncation and exact fit (previously truncated output and wrote trailing NULs)
		EXPECT_EQ(Tools::uresize("日本語", 4, true), "日本");
		EXPECT_EQ(Tools::uresize("日本語", 3, true), "日");
		EXPECT_EQ(Tools::uresize("日本", 4, true), "日本");
		EXPECT_EQ(Tools::uresize("a日", 3, true), "a日");
		EXPECT_EQ(Tools::uresize("a日", 2, true), "a");
		// Width-2 char resized to 1 column must return empty without crashing on empty buffer
		EXPECT_EQ(Tools::uresize("日", 1, true), "");
		EXPECT_EQ(Tools::uresize("日", 0, true), "");
		EXPECT_EQ(Tools::uresize("", 5, true), "");
		// 4-byte emoji
		EXPECT_EQ(Tools::uresize("😀😀", 2, true), "😀");
		EXPECT_EQ(Tools::uresize("😀😀", 3, true), "😀");
		EXPECT_EQ(Tools::uresize("😀😀", 4, true), "😀😀");
		// Pure ASCII must not gain trailing NUL bytes
		const std::string ascii_res = Tools::uresize("abc", 5, true);
		EXPECT_EQ(ascii_res, "abc");
		EXPECT_EQ(ascii_res.size(), 3U);
		EXPECT_EQ(Tools::uresize("abcdef", 3, true), "abc");
		// Zero-width combining mark at the exact column boundary is preserved
		EXPECT_EQ(Tools::uresize("e\xCC\x81x", 1, true), "e\xCC\x81");
		// Invalid UTF-8 recovery does not drop preceding wide widths
		EXPECT_EQ(Tools::uresize("日\xFF本", 3, true), "日\xFF");
		EXPECT_EQ(Tools::uresize("日\xFF本", 4, true), "日\xFF");
		// wide=false path unchanged
		EXPECT_EQ(Tools::uresize("日本語", 2, false), "日本");
	}
}

TEST(tools, wide_ascii_swar_boundaries) {
	// Test every lane 0..7 in an 8-byte word across control, printable, DEL, and high-bit boundaries
	const std::array<unsigned char, 7> boundary_bytes = {0x00, 0x1F, 0x20, 0x7E, 0x7F, 0x80, 0xFF};
	for (size_t lane = 0; lane < 8; ++lane) {
		for (unsigned char b : boundary_bytes) {
			std::string s(16, 'A');
			s[lane] = static_cast<char>(b);
			const size_t expected_width = 15 + ((b >= 0x20 and b <= 0x7E) ? 1 : (b >= 0x80 ? 1 : 0));
			EXPECT_EQ(Tools::wide_ulen(s), expected_width);
			EXPECT_EQ(Tools::uresize(s, expected_width, true), s);
		}
	}

	// Adjacent lane borrow/carry check (0x00 next to 0x20, 0x1F next to 0x20, 0x7E next to 0x7F)
	EXPECT_EQ(Tools::wide_ulen(std::string_view("\x00\x20\x20\x20\x20\x20\x20\x20", 8)), 7U);
	EXPECT_EQ(Tools::wide_ulen(std::string_view("\x1F\x20\x20\x20\x20\x20\x20\x20", 8)), 7U);
	EXPECT_EQ(Tools::wide_ulen(std::string_view("\x7E\x7F\x7E\x7E\x7E\x7E\x7E\x7E", 8)), 7U);
	EXPECT_EQ(Tools::wide_ulen(std::string_view("\x20\x20\x20\x20\x20\x20\x20\x7E", 8)), 8U);

	// Word-size boundaries (7, 8, 9, 15, 16, 17, 24 bytes) and ASCII runs following CJK
	for (size_t n : {size_t(7), size_t(8), size_t(9), size_t(15), size_t(16), size_t(17), size_t(24)}) {
		const std::string ascii(n, 'x');
		EXPECT_EQ(Tools::wide_ulen(ascii), n);
		EXPECT_EQ(Tools::uresize(ascii, n, true), ascii);
		EXPECT_EQ(Tools::uresize(ascii, n - 1, true), std::string(n - 1, 'x'));
	}

	// ASCII runs before and after CJK characters
	const std::string mixed = "0123456789abcdef日本0123456789abcdef";
	EXPECT_EQ(Tools::wide_ulen(mixed), 36U);
	EXPECT_EQ(Tools::uresize(mixed, 17, true), "0123456789abcdef");
	EXPECT_EQ(Tools::uresize(mixed, 18, true), "0123456789abcdef日");
	EXPECT_EQ(Tools::uresize(mixed, 28, true), "0123456789abcdef日本01234567");
	// Very large len must not overflow width + 8
	EXPECT_EQ(Tools::uresize(mixed, std::numeric_limits<size_t>::max(), true), mixed);
}
