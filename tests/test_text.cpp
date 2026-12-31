// Text helpers in src/RSBATechModules.hpp.
#include "test.hpp"
#include "../src/plugin.hpp" // by path: Rack also has a plugin.hpp on the include path
#include "RSBATechModules.hpp"

using RSBATechModules::utf8Prefix;

TEST("utf8Prefix keeps short text and cuts ASCII at the character count") {
	CHECK_EQ(utf8Prefix("", 3), std::string(""));
	CHECK_EQ(utf8Prefix("abc", 3), std::string("abc"));
	CHECK_EQ(utf8Prefix("abcdef", 3), std::string("abc"));
	CHECK_EQ(utf8Prefix("abc", 0), std::string(""));
}

// Regression test. The bug it caught (U4, phase 6): page labels were cut to 20 bytes, which could split a
// multi-byte character.
TEST("utf8Prefix counts characters, not bytes, and never splits one") {
	CHECK_EQ(utf8Prefix("\xc3\xa9\xc3\xa9\xc3\xa9", 2), std::string("\xc3\xa9\xc3\xa9"));             // e-acute, 2 bytes each
	CHECK_EQ(utf8Prefix("a\xe2\x82\xac" "b", 2), std::string("a\xe2\x82\xac"));                     // euro sign, 3 bytes
	CHECK_EQ(utf8Prefix("\xf0\x9f\x8e\xb9" "x", 1), std::string("\xf0\x9f\x8e\xb9"));               // emoji, 4 bytes
	std::string twentyFive;
	for (int i = 0; i < 25; i++) twentyFive += "\xc3\xa9";
	CHECK_EQ(utf8Prefix(twentyFive, 20).size(), (size_t)40);
}
