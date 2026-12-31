#pragma once
// Minimal unit test harness for RSBATechModules.
//
// TEST(name)               a normal test: any failed CHECK fails the run.
// KNOWN_BUG(name, reason)  a test that documents a bug that has been reported
//                          but not fixed. Its failures are listed but do not fail
//                          the run. If it starts passing, the run fails, so that
//                          the marker is changed back to TEST once the bug is fixed.
#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace test {

struct Case {
	const char* name;
	const char* knownBug; // nullptr for a normal test
	std::function<void()> fn;
};

inline std::vector<Case>& registry() {
	static std::vector<Case> cases;
	return cases;
}

inline std::vector<std::string>& failures() {
	static std::vector<std::string> f;
	return f;
}

struct Registrar {
	Registrar(const char* name, const char* knownBug, std::function<void()> fn) {
		registry().push_back(Case{name, knownBug, fn});
	}
};

inline void fail(const char* file, int line, const std::string& what) {
	std::ostringstream ss;
	ss << file << ":" << line << ": " << what;
	failures().push_back(ss.str());
}

template <typename A, typename B>
inline void checkEq(const A& a, const B& b, const char* aExpr, const char* bExpr, const char* file, int line) {
	if (!(a == b)) {
		std::ostringstream ss;
		ss << "CHECK_EQ(" << aExpr << ", " << bExpr << ") got " << a << " vs " << b;
		fail(file, line, ss.str());
	}
}

inline void checkNear(double a, double b, double eps, const char* aExpr, const char* bExpr, const char* file, int line) {
	if (!(std::fabs(a - b) <= eps)) {
		std::ostringstream ss;
		ss << "CHECK_NEAR(" << aExpr << ", " << bExpr << ") got " << a << " vs " << b << " (eps " << eps << ")";
		fail(file, line, ss.str());
	}
}

} // namespace test

#define TEST_CONCAT2(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT2(a, b)

#define TEST_REGISTER(name, knownBug)                                                                   \
	static void TEST_CONCAT(test_fn_, __LINE__)();                                                     \
	static test::Registrar TEST_CONCAT(test_reg_, __LINE__)(name, knownBug, TEST_CONCAT(test_fn_, __LINE__)); \
	static void TEST_CONCAT(test_fn_, __LINE__)()

#define TEST(name) TEST_REGISTER(name, nullptr)
#define KNOWN_BUG(name, reason) TEST_REGISTER(name, reason)

#define CHECK(expr) \
	do { if (!(expr)) test::fail(__FILE__, __LINE__, "CHECK(" #expr ")"); } while (0)
#define CHECK_EQ(a, b) test::checkEq((a), (b), #a, #b, __FILE__, __LINE__)
#define CHECK_NEAR(a, b, eps) test::checkNear((a), (b), (eps), #a, #b, __FILE__, __LINE__)
